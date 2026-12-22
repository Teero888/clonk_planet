// The launcher's network watch (launcher/app/Network) against a local fake host that speaks the
// engine's C4Stream protocol on port 11111 and hands out a game reference: the Network folder
// is created from its template, the reference ends up in it, the status texts and the planet
// symbol's clips are reported, an unreachable master server is reported, and deactivating
// removes the folder again. Also the helpers of the protocol module.
#include "GroupEdit.h"
#include "GroupFile.h"
#include "Launcher.h"
#include "NetProtocol.h"
#include "Network.h"
#include "Res.h"
#include "Window.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                            \
            ++failures;                                                                            \
        }                                                                                          \
    } while (0)

namespace {

// C4Stream packets on a plain socket, independent of the client code under test
bool sendPacket(int fd, int type, const std::string &data, int number) {
    char head[17] = {'C', '4', 'P', 'K', 0};
    int32_t v[3] = {type, (int32_t)data.size(), number};
    std::memcpy(head + 5, v, sizeof v); // little endian hosts
    return send(fd, head, sizeof head, 0) == (ssize_t)sizeof head &&
           (data.empty() || send(fd, data.data(), data.size(), 0) == (ssize_t)data.size());
}

bool recvAll(int fd, char *p, size_t n) {
    while (n) {
        const ssize_t r = recv(fd, p, n, 0);
        if (r <= 0)
            return false;
        p += r, n -= (size_t)r;
    }
    return true;
}

bool recvPacket(int fd, int &type, std::string &data) {
    char head[17];
    if (!recvAll(fd, head, sizeof head) || std::memcmp(head, "C4PK", 5))
        return false;
    int32_t v[3];
    std::memcpy(v, head + 5, sizeof v);
    type = v[0];
    data.assign((size_t)v[1], 0);
    return v[1] == 0 || recvAll(fd, data.data(), data.size());
}

// The fake host: one connection, as C4Stream's server side of a reference request
struct FakeHost {
    int listen_fd = -1;
    std::thread thread;
    std::atomic<bool> served{false};
    std::string client_name, told_address;
    std::vector<int> requests;

    bool start(const std::string &reference) {
        listen_fd = socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(11111);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(listen_fd, (sockaddr *)&a, sizeof a) || listen(listen_fd, 1)) {
            close(listen_fd);
            listen_fd = -1;
            return false;
        }
        thread = std::thread([this, reference] {
            const int fd = accept(listen_fd, nullptr, nullptr);
            if (fd < 0)
                return;
            int type = 0, out = 0;
            std::string data;
            if (recvPacket(fd, type, data) && type == 2) // C4PK_MyName
                client_name = data;
            if (recvPacket(fd, type, data) && type == 27) // C4PK_YourAddress
                told_address = data;
            sendPacket(fd, 2, "FakeHost", out++);
            while (recvPacket(fd, type, data)) {
                requests.push_back(type);
                if (type == 8) { // C4PK_RequestNetworkReference
                    sendPacket(fd, 4, "C:\\Games\\Fake.c4s", out++);
                    sendPacket(fd, 11, reference, out++);
                }
                if (type == 3) // C4PK_GoodBye
                    break;
            }
            close(fd);
            served = true;
        });
        return true;
    }
    ~FakeHost() {
        if (listen_fd >= 0) {
            shutdown(listen_fd, SHUT_RDWR);
            close(listen_fd);
        }
        if (thread.joinable())
            thread.join();
    }
};

std::string readFile(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

template <class T> bool contains(const std::vector<T> &v, const T &x) { return std::find(v.begin(), v.end(), x) != v.end(); }

std::string format(int id, const std::string &arg) {
    std::string t = res::str(id);
    const size_t p = t.find("%s");
    if (p != std::string::npos)
        t.replace(p, 2, arg);
    return t;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::printf("usage: test_network <launcher data directory>\n");
        return 2;
    }
    // protocol helpers
    CHECK(netNamedSegment("motd=Hello&dataurl= /refs &x=1", "dataurl") == "/refs");
    CHECK(netNamedSegment("a=1&b=2", "c").empty());
    CHECK(netEnclosedAddress("Joe <1.2.3.4>") == "1.2.3.4");
    CHECK(netEnclosedAddress("Joe (host.example)") == "host.example");
    CHECK(netEnclosedAddress(" 10.0.0.1 ") == "10.0.0.1");

    const fs::path tmp = fs::temp_directory_path() / ("clonk_test_network_" + std::to_string(getpid()));
    fs::remove_all(tmp);
    fs::create_directories(tmp / "data");
    setenv("CLONK_CONFIG", (tmp / "clonk.ini").c_str(), 1);
    ui::App::init(true);
    CHECK(res::load(argv[1], argv[1]));
    CHECK(launcher::init(tmp.string()));
    launcher::setConfigReadOnly(true);
    launcher::setDataDir((tmp / "data").string());
    launcher::setCfg("Network\\Active", "1");
    launcher::setCfg("Network\\LocalName", "Tester");
    launcher::setCfg("Network\\HostList", "Fake (127.0.0.1)");
    launcher::setCfg("Network\\MasterServerAddress", "127.0.0.1:1"); // refused at once

    // the reference the host hands out: a packed scenario group
    C4GroupWriter w;
    const std::string scenario = "[Head]\nTitle=\"Fake Game\"\nNetworkReference=1\nNetworkHostName=\"Fake\"\n"
                                 "NetworkHostAddress=\"127.0.0.1\"\n";
    w.addFile("Scenario.txt", std::vector<uint8_t>(scenario.begin(), scenario.end()));
    const std::string ref_file = (tmp / "ref.c4s").string();
    CHECK(w.writeToFile(ref_file, true));
    FakeHost host;
    const bool hosting = host.start(readFile(ref_file));
    if (!hosting)
        std::printf("note: port 11111 is in use, the host part is left out\n");

    std::vector<std::string> statuses;
    std::vector<int> clips;
    int folder_changes = 0;
    {
        Network net;
        net.onStatus = [&](const std::string &t) { statuses.push_back(t); };
        net.onAnimation = [&](int avi) { clips.push_back(avi); };
        net.onFolderChanged = [&] { folder_changes++; };
        net.init();
        const std::string folder = net.networkFolder();
        CHECK(net.isActive());
        CHECK(fs::exists(folder));
        CHECK(folder_changes == 1);
        CHECK(!clips.empty() && clips.back() == Network::AviActive);

        // one cycle: the host, then the master server
        const std::string master_failed = res::str(51207);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!contains(statuses, master_failed) && std::chrono::steady_clock::now() < until) {
            ui::App::processEvents(0);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        ui::App::processEvents(0);
        CHECK(contains(statuses, master_failed));
        CHECK(contains(statuses, format(51216, "Fake (127.0.0.1)"))); // "Searching ..."
        CHECK(contains(clips, (int)Network::AviSearching));
        if (hosting) {
            CHECK(host.served);
            CHECK(host.client_name == "Tester");
            CHECK(host.told_address == "127.0.0.1");
            CHECK((host.requests == std::vector<int>{8, 3}));
            CHECK(contains(statuses, format(51212, "FakeHost"))); // "Game information received."
            CHECK(contains(clips, (int)Network::AviReceiving));
            // the reference is in the Network folder, a scenario with its [Head]
            C4Group grp;
            CHECK(GroupEdit::open(ItemPath(folder), grp));
            CHECK(grp.hasEntry("Fake.c4s"));
            NetReference ref;
            CHECK(Network::readReference(ItemPath(folder, {"Fake.c4s"}), ref));
            CHECK(ref.reference && ref.title == "Fake Game" && ref.host_name == "Fake");
            CHECK(Network::joinCheck(ref, false) == 0);
            CHECK(Network::joinCheck(ref, true) == 51135);
            CHECK(folder_changes >= 2);
        }

        // deactivated: the folder goes, the symbol shows the inactive clip
        net.toggle();
        CHECK(!net.isActive());
        CHECK(!fs::exists(folder));
        CHECK(clips.back() == Network::AviInactive);
        CHECK(launcher::cfg("Network\\Active") == "0");
        const auto t0 = std::chrono::steady_clock::now();
        net.shutdown();
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(3));
    }
    // calls the thread posted after the end go nowhere
    ui::App::processEvents(0);

    fs::remove_all(tmp);
    ui::App::shutdown();
    if (failures)
        std::printf("%d check(s) failed\n", failures);
    else
        std::printf("all network checks passed\n");
    return failures ? 1 : 0;
}
