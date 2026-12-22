#include "Network.h"

#include "GroupFile.h"
#include "Launcher.h"
#include "NetProtocol.h"
#include "Res.h"
#include "TextDoc.h"
#include "Window.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <thread>

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

// Engine version the launcher reports to the master server (C4XVer 4.6.5.0)
const char *kClientVersion = "4.65.0";                    // "%i.%i%i.%i"
const char *kUserAgent = "Clonk Planet/4.65 (Frontend)"; // "Clonk Planet/%i.%i%i (Frontend)"
const char *kRequestType = "application/x-cpmaster-request";
const int kHostPort = 11111;       // 0x2b67, C4PORT_Control
const int kMaxHosts = 50;          // 0x32 time stamps
const int kHostPeriod = 60;        // s between two requests to the same host
const int kMasterCycles = 30;      // master server every 30th cycle
const int kReferenceLifetime = 70; // s until a reference is removed from Network.c4f

void removeDir(const std::string &dir) {
  std::error_code ec;
  fs::remove_all(dir, ec);
}

std::string parentDir(const std::string &file) { return fs::path(file).parent_path().string(); }

bool isReferenceName(const std::string &n) { return endsWithNoCase(n, ".c4s") || endsWithNoCase(n, ".c4f"); }

} // namespace

// ---------------------------------------------------------------------------------------------
// NetWatchState: the C4NetWatch thread (0x41e580 / 0x41e670) and its request logic. Shared with
// the thread, which may outlive the Network object (a host name lookup cannot be interrupted).

struct NetWatchState {
  // posts to the main thread; runs only while the Network lives
  Network *network;
  std::weak_ptr<int> alive;
  void post(std::function<void(Network *)> fn) {
    if (terminate)
      return;
    ui::App::post([n = network, a = alive, fn = std::move(fn)] {
      if (a.lock())
        fn(n);
    });
  }

  std::atomic<bool> terminate{false}, paused{false}, finished{false};
  std::mutex mutex;
  std::condition_variable cv;
  NetWatchSettings pending;
  bool reinit = false;
  bool reset_status = true;

  // thread side
  NetWatchSettings settings;
  bool error = false;           // 0x8e6: a transfer failed in this cycle
  bool status_obtained = false; // 0x2b02
  std::string data_path;        // dataurl of the master server status
  int master_countdown = 0;     // 0x2b04
  int host_index = 0;           // DAT_0048fc94
  time_t host_time[kMaxHosts] = {};

  // NetWatch::Init (0x41e330)
  void configure(const NetWatchSettings &s) {
    std::lock_guard<std::mutex> lock(mutex);
    const bool master_changed = s.master_address != pending.master_address || s.master_directory != pending.master_directory;
    pending = s;
    reinit = true;
    reset_status = reset_status || master_changed;
  }

  // 0x41f0a0: AVI, 6001 while inactive
  void avi(int id) {
    const int clip = settings.active ? id : Network::AviInactive;
    post([clip](Network *n) { n->setAvi(n->active_ ? clip : Network::AviInactive); });
  }
  void status(int id, const std::string &arg = {}) {
    post([id, arg](Network *n) { n->status(id, arg); });
  }
  // 0x41e5e0: logs "Network error: %s" for a failed stream call
  int check(int result) {
    if (result != NetStream::Ok)
      status(51220, NetStream::resultText(result));
    return result;
  }

  std::string newTempDir() {
    static std::atomic<int> counter{0};
    const std::string dir = (fs::path(settings.temp_dir) / std::to_string(++counter)).string();
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
  }

  void referenceReceived(const std::string &file) {
    post([file](Network *n) { n->referenceReceived(file); });
  }

  // 0x41e820: requests the game reference of a host
  bool queryHost(const std::string &entry) {
    const std::string address = netEnclosedAddress(entry, true);
    status(51216, entry); // "Searching %s"
    avi(Network::AviSearching);
    NetStream strm(&terminate);
    if (strm.connectClient(settings.local_name, address, kHostPort) != NetStream::Ok) {
      const int e = strm.socketError();
      status(e == NetSocket::HostNotFound ? 51219 : e == NetSocket::ConnectFailed ? 51218 : 51204, entry);
      return false;
    }
    status(51200, strm.peerAddress()); // "Connect to %s."
    const std::string peer = strm.peerName();
    status(51214, peer); // "Requesting game information..."
    check(strm.putPacket(C4PK_RequestNetworkReference));
    status(51211); // "Receiving game information..."
    avi(Network::AviReceiving);
    std::string path;
    const int received = check(strm.receiveFile(newTempDir(), C4PK_NetworkReference, path));
    check(strm.putPacket(C4PK_GoodBye));
    strm.close();
    if (received != NetStream::Ok) {
      error = true;
      if (!path.empty())
        removeDir(parentDir(path));
      return false;
    }
    status(51212, peer); // "Game information received."
    // the file time becomes the entry time in Network.c4f (reference age)
    std::error_code ec;
    fs::last_write_time(path, fs::file_time_type::clock::now(), ec);
    referenceReceived(path);
    return true;
  }

  // 0x41ef60: downloads one reference from the master server
  bool retrieveReference(NetHttp &http, const std::string &name, const std::string &path_on_server = {}) {
    status(51201, name); // "Retrieving reference %s..."
    avi(Network::AviReceiving);
    const std::string dir = newTempDir();
    std::string saved;
    if (!http.getFile(settings.master_address, path_on_server.empty() ? name : path_on_server, dir, &saved)) {
      removeDir(dir);
      error = true;
      return false;
    }
    referenceReceived(saved);
    return true;
  }

  // 0x41f000: every line with "filename=<name>&..." of the list reply
  int retrieveList(NetHttp &http, const std::string &data) {
    int count = 0;
    for (const std::string &line : splitString(data, '\n')) {
      const size_t pos = line.find("filename=");
      if (pos == std::string::npos)
        continue;
      std::string name = line.substr(pos + 9);
      const size_t amp = name.find('&');
      if (amp != std::string::npos)
        name.resize(amp);
      name = trimmed(name.substr(0, 256));
      if (name.empty())
        continue;
      if (retrieveReference(http, name))
        count++;
    }
    return count;
  }

  // Compatibility with older versions of the repo's masterserver/masterserver.cpp without
  // action=status / action=list: their game list is an HTML page at the script path with links
  // /file/<ip>/<filename>. Returns -1 if that page is not available.
  int retrieveHtmlList(NetHttp &http) {
    NetHttpMessage page;
    if (!http.connectTo(settings.master_address))
      return -1;
    const bool ok = http.getPath(settings.master_directory, page) && page.success;
    http.disconnect();
    if (!ok)
      return -1;
    int count = 0;
    static const std::regex link("href=\"(/file/[^\"]+)\"");
    for (std::sregex_iterator it(page.data.begin(), page.data.end(), link), end; it != end; ++it) {
      const std::string path = (*it)[1].str();
      if (retrieveReference(http, path.substr(path.rfind('/') + 1), path))
        count++;
    }
    return count;
  }

  // 0x41ed90: game list of the master server
  void queryMaster() {
    const std::string address = settings.master_address;
    avi(Network::AviSearching);
    status(51202, address); // "Retrieving information from server %s..."
    NetHttp http(&terminate);
    http.init(kUserAgent, settings.master_directory, kRequestType, kClientVersion);
    if (!status_obtained) {
      status_obtained = http.obtainStatus(address);
      if (status_obtained)
        data_path = http.dataPath();
    }
    http.setDataPath(data_path);
    if (!http.connectTo(address)) {
      status(51207); // "Cannot connect to master server."
      return;
    }
    // "version=%i.%i%i.%i&action=list&filename=*.c4s" (+ line end like the engine's client)
    const std::string request = std::string("version=") + kClientVersion + "&action=list&filename=*.c4s\r\n";
    NetHttpMessage msg;
    if (!http.post(request) || !http.receive(msg)) {
      status(51210); // "Data transfer failure."
      error = true;
      return;
    }
    http.disconnect();
    int count = -1;
    if (msg.success && msg.text)
      count = retrieveList(http, msg.data);
    else if (msg.success && msg.data.empty())
      count = retrieveHtmlList(http);
    if (count >= 0) {
      if (count == 0)
        status(51205); // "No game references found on master server."
      else
        status(51213, std::to_string(count)); // "%s game references found..."
      return;
    }
    // "Master server request failure (%s).": server error text (first line) or status line
    std::string what = msg.status;
    if (msg.text)
      what = msg.data.substr(0, msg.data.find('\r'));
    status(51209, what);
    error = true;
  }

  void run() {
    while (cycle()) {
    }
    finished = true;
  }

  // one pass of 0x41e670; false ends the thread
  bool cycle() {
    error = false;
    if (terminate)
      return false;
    {
      std::unique_lock<std::mutex> lock(mutex);
      cv.wait_for(lock, std::chrono::milliseconds(2000), [this] { return terminate.load(); });
      if (terminate)
        return false;
      if (reinit) {
        settings = pending;
        reinit = false;
        master_countdown = 0;
        for (time_t &t : host_time)
          t = 0;
        if (reset_status) {
          status_obtained = false;
          data_path.clear();
          reset_status = false;
        }
      }
    }
    if (paused)
      return true;
    if (!settings.active) {
      avi(Network::AviInactive);
      return true;
    }
    // next host of the list (SCopySegment ';', trimmed); wraps to the first one
    const std::vector<std::string> hosts = splitString(settings.host_list, ';');
    if (host_index < 0 || host_index >= (int)hosts.size())
      host_index = 0;
    const std::string host = host_index < (int)hosts.size() ? trimmed(hosts[host_index]) : std::string();
    if (host.empty()) {
      status(51206); // "No network host specified."
    } else if (host_index < kMaxHosts) {
      const time_t now = time(nullptr);
      time_t &last = host_time[host_index];
      if ((last == 0 || now - last > kHostPeriod) && queryHost(host))
        last = time(nullptr);
    }
    host_index++;
    if (terminate)
      return false;
    if (settings.active && --master_countdown < 1) {
      master_countdown = kMasterCycles;
      if (!settings.master_address.empty())
        queryMaster();
    }
    // 0x41eb30: remove old references (done by the main thread, it owns Network.c4f)
    post([](Network *n) { n->purge(); });
    avi(error ? Network::AviError : Network::AviActive);
    return true;
  }
};

// ---------------------------------------------------------------------------------------------
// Network

Network::Network() : alive_(std::make_shared<int>(0)) {
  temp_dir_ = (fs::temp_directory_path() / ("clonk_netwatch_" + std::to_string(getpid()))).string();
}

Network::~Network() {
  stopThread();
  removeDir(temp_dir_);
}

std::string Network::networkFolder() const {
  return (fs::path(launcher::dataDir()) / "Network.c4f").string(); // "%s%s", ExePath, "Network.c4f"
}

NetWatchSettings Network::readSettings() const {
  NetWatchSettings s;
  s.active = launcher::cfgInt("Network\\Active", 0) != 0;
  s.local_name = launcher::cfg("Network\\LocalName", "Unknown");
  // engine key is HostList; older launcher builds wrote Hosts
  s.host_list = launcher::cfg("Network\\HostList", launcher::cfg("Network\\Hosts", ""));
  std::string address = trimmed(launcher::cfg("Network\\MasterServerAddress", "www.clonk.de"));
  std::string directory = launcher::cfg("Network\\MasterServerDirectory", "/cgi-bin/cpmaster.pl");
  // NetWatch::Init: an address with a '/' carries the script directory
  const size_t slash = address.find('/');
  if (slash != std::string::npos) {
    directory = address.substr(slash);
    address.resize(slash);
  }
  s.master_address = address;
  s.master_directory = directory;
  s.temp_dir = temp_dir_;
  return s;
}

void Network::init() {
  // ExplorerDlg::NetworkInit (0x414fe0)
  const NetWatchSettings s = readSettings();
  active_ = s.active;
  if (active_)
    ensureFolder();
  else
    removeFolder();
  // NetWatch::Init (0x41e330)
  setAvi(active_ ? AviActive : AviInactive);
  std::error_code ec;
  fs::create_directories(temp_dir_, ec);
  if (active_ && !watch_)
    startThread();
  if (watch_)
    watch_->configure(s);
}

void Network::activate() {
  launcher::setCfg("Network\\Active", "1");
  init();
}

void Network::deactivate() {
  launcher::setCfg("Network\\Active", "0");
  init();
}

void Network::toggle() {
  // 0x415a00
  if (active_)
    deactivate();
  else
    activate();
}

void Network::reset() {
  // ExplorerDlg::OnUserMsg7
  if (launcher::cfgInt("Network\\Active", 0) != 0) {
    init();
    status(51215); // "Network reset."
  }
}

void Network::pause() {
  if (watch_)
    watch_->paused = true;
}

void Network::resume() {
  if (watch_)
    watch_->paused = false;
}

void Network::shutdown() {
  // ExplorerDlg::OnClose: 0x415900(0); the NetWatch destructor stops the thread
  removeFolder();
  stopThread();
}

void Network::startThread() {
  watch_ = std::make_shared<NetWatchState>();
  watch_->network = this;
  watch_->alive = alive_;
  std::thread([w = watch_] { w->run(); }).detach();
}

void Network::stopThread() {
  if (!watch_)
    return;
  watch_->terminate = true;
  watch_->cv.notify_all();
  // the original waits 5 s and then terminates the thread; the socket waits check the flag, a
  // host name lookup does not: then the thread ends on its own later (it holds its state)
  for (int i = 0; i < 500 && !watch_->finished; i++)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  watch_.reset();
}

bool Network::ensureFolder() {
  // 0x415820 / 0x415900(1): create Network.c4f from the BINARY template 5004
  const std::string folder = networkFolder();
  std::error_code ec;
  if (!fs::exists(folder, ec)) {
    const std::vector<uint8_t> tmpl = res::binary(5004);
    bool ok = !tmpl.empty();
    if (ok) {
      std::ofstream f(folder, std::ios::binary);
      ok = f && f.write(reinterpret_cast<const char *>(tmpl.data()), (std::streamsize)tmpl.size()) && f.flush();
    }
    if (!ok) {
      fs::remove(folder, ec);
      return false;
    }
    if (onFolderChanged)
      onFolderChanged();
  }
  C4Group grp;
  return GroupEdit::open(ItemPath(folder), grp);
}

void Network::removeFolder() {
  // 0x415900(0): EraseItem(Network.c4f)
  const std::string folder = networkFolder();
  std::error_code ec;
  if (!fs::exists(folder, ec))
    return;
  if (GroupEdit::remove(ItemPath(folder)) && onFolderChanged)
    onFolderChanged();
}

void Network::setAvi(int id) {
  // ExplorerDlg::OnUserMsg2: the clip is only reopened when it changes
  if (id == avi_)
    return;
  avi_ = id;
  if (onAnimation)
    onAnimation(id);
}

void Network::status(int id, const std::string &arg) {
  // ExplorerDlg::OnUserMsg2: Format(LoadResStr(id), arg)
  std::string text = res::str(id);
  for (size_t p = text.find("%s"); p != std::string::npos; p = text.find("%s", p + arg.size()))
    text.replace(p, 2, arg);
  if (onStatus)
    onStatus(text);
}

void Network::referenceReceived(const std::string &file) {
  // ExplorerDlg::OnUserMsg16: move the received file into Network.c4f
  const std::string tmp_dir = parentDir(file);
  auto cleanup = [&] {
    std::error_code ec;
    fs::remove(file, ec);
    if (tmp_dir.rfind(temp_dir_, 0) == 0)
      removeDir(tmp_dir);
  };
  // a reply that arrives after the network was deactivated must not recreate the folder
  if (!active_) {
    cleanup();
    return;
  }
  // only scenario groups (the master server may answer with an error page)
  C4Group ref;
  const std::string name = fs::path(file).filename().string();
  if (!ref.loadFromFile(file) || !ref.hasEntry("Scenario.txt") || !ensureFolder()) {
    cleanup();
    return;
  }
  // C4Group::Move of the original. The engine writes the reference with the plain gzip magic
  // (1f 8b), which GroupEdit::copy does not unpack; groups inside groups must be stored unpacked.
  bool ok;
  const std::string folder = networkFolder();
  std::error_code ec;
  if (fs::is_directory(folder, ec)) {
    C4GroupWriter w;
    w.setHeaderFrom(ref);
    w.addFromGroup(ref);
    ok = w.writeToFile((fs::path(folder) / name).string(), true);
  } else {
    ok = GroupEdit::writeFile(ItemPath(folder), name, ref.getRawData());
  }
  cleanup();
  if (ok && onFolderChanged)
    onFolderChanged();
}

void Network::purge() {
  // 0x41eb30 + OnUserMsg17: remove *.c4s / *.c4f references older than 70 s
  const std::string folder = networkFolder();
  std::error_code ec;
  if (!active_ || !fs::exists(folder, ec))
    return;
  std::vector<std::string> old;
  if (fs::is_directory(folder, ec)) {
    const auto now = fs::file_time_type::clock::now();
    for (const auto &e : fs::directory_iterator(folder, ec)) {
      const std::string n = e.path().filename().string();
      const auto age = std::chrono::duration_cast<std::chrono::seconds>(now - e.last_write_time(ec)).count();
      if (isReferenceName(n) && age > kReferenceLifetime)
        old.push_back(n);
    }
  } else {
    C4Group grp;
    if (!GroupEdit::open(ItemPath(folder), grp))
      return;
    const time_t now = time(nullptr);
    for (const C4GroupEntry &e : grp.getEntries())
      if (isReferenceName(e.name) && now - (time_t)e.time > kReferenceLifetime)
        old.push_back(e.name);
  }
  bool changed = false;
  for (const std::string &n : old)
    changed |= GroupEdit::remove(ItemPath(folder, {n}));
  if (changed && onFolderChanged)
    onFolderChanged();
}

bool Network::readReference(const ItemPath &scenario, NetReference &out) {
  out = NetReference();
  const std::vector<uint8_t> data = GroupEdit::readFile(scenario, "Scenario.txt");
  if (data.empty())
    return false;
  const TextDoc doc(data);
  out.reference = doc.getInt("Head", "NetworkReference") != 0;
  out.lobby = doc.getInt("Head", "NetworkLobby") != 0;
  out.developer_mode = doc.getInt("Head", "NetworkDeveloperMode") != 0;
  out.no_runtime_join = doc.getInt("Head", "NetworkNoRuntimeJoin") != 0;
  out.title = doc.get("Head", "Title");
  out.host_name = doc.get("Head", "NetworkHostName");
  out.host_address = doc.get("Head", "NetworkHostAddress");
  out.filename = doc.get("Head", "NetworkFilename");
  for (std::string *s : {&out.title, &out.host_name, &out.host_address, &out.filename})
    if (s->size() >= 2 && s->front() == '"' && s->back() == '"')
      *s = s->substr(1, s->size() - 2);
  std::replace(out.filename.begin(), out.filename.end(), '\\', '/'); // Windows path in references
  return true;
}

int Network::joinCheck(const NetReference &ref, bool developer_mode) {
  // ExplorerDlg 0x4152c0 (item flag 0x16 = NetworkReference)
  if (!ref.reference)
    return 0;
  if (ref.developer_mode && !developer_mode)
    return 51134; // "This scenario can only be started in developer mode."
  if (!ref.developer_mode && developer_mode)
    return 51135; // "This scenario can only be started in player mode."
  if (ref.no_runtime_join && !ref.lobby)
    return 51119; // "Runtime join for this game denied."
  return 0;
}

std::vector<std::string> Network::engineArgs() {
  // ExplorerDlg::OnStartClicked: " /Lobby" if Network.Active && Network.Lobby
  std::vector<std::string> args;
  if (launcher::cfgInt("Network\\Active", 0) != 0 && launcher::cfgInt("Network\\Lobby", 0) != 0)
    args.push_back("--lobby");
  return args;
}

void Network::sendMessage(const NetReference &ref, const std::string &text) {
  setAvi(AviSearching);
  status(51217, ref.host_name); // "Sending message to %s..."
  std::thread([this, alive = std::weak_ptr<int>(alive_), name = launcher::cfg("Network\\LocalName", "Unknown"),
               address = ref.host_address, message = toAnsi(text).substr(0, 120)] {
    // C4PK_Message, at most 120 characters
    NetStream strm;
    bool ok = strm.connectClient(name, address, kHostPort) == NetStream::Ok;
    if (ok) {
      ok = strm.putPacket(C4PK_Message, message) == NetStream::Ok;
      if (ok)
        strm.putPacket(C4PK_GoodBye);
      strm.close();
    }
    ui::App::post([this, alive, ok] {
      if (alive.lock())
        setAvi(!ok ? AviError : active_ ? AviActive : AviInactive);
    });
  }).detach();
}
