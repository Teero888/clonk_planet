#include "NetProtocol.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

// Platform differences of the BSD socket API (winsock on Windows)
namespace {
#ifdef _WIN32
struct WinsockStartup {
    WinsockStartup() {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    }
} winsock_startup;
using socklen_type = int;
int socketError() { return WSAGetLastError(); }
bool isRetry(int e) { return e == WSAEWOULDBLOCK || e == WSAEINTR; }
bool isConnectPending(int e) { return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
bool isInterrupted(int e) { return e == WSAEINTR; }
int pollSocket(pollfd *p, int timeout_ms) { return WSAPoll(p, 1, timeout_ms); }
void setNonBlocking(intptr_t fd) {
    u_long on = 1;
    ioctlsocket(static_cast<SOCKET>(fd), FIONBIO, &on);
}
void closeSocket(intptr_t fd) { closesocket(static_cast<SOCKET>(fd)); }
constexpr int kSendFlags = 0;
#else
using socklen_type = socklen_t;
int socketError() { return errno; }
bool isRetry(int e) { return e == EAGAIN || e == EINTR; }
bool isConnectPending(int e) { return e == EINPROGRESS; }
bool isInterrupted(int e) { return e == EINTR; }
int pollSocket(pollfd *p, int timeout_ms) { return ::poll(p, 1, timeout_ms); }
void setNonBlocking(intptr_t fd) { ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
void closeSocket(intptr_t fd) { ::close(fd); }
constexpr int kSendFlags = MSG_NOSIGNAL;
#endif
} // namespace

// ---------------------------------------------------------------------------------------------
// NetSocket

namespace {
constexpr int kSlice = 200; // ms per wait slice (abort flag check)
}

bool NetSocket::waitFor(short events, int timeout_ms) {
    int waited = 0;
    while (true) {
        if (aborted()) {
            error_ = Aborted;
            return false;
        }
        pollfd p{};
        p.fd = fd_;
        p.events = events;
        int r = pollSocket(&p, kSlice);
        if (r > 0)
            return true;
        if (r < 0 && !isInterrupted(socketError())) {
            error_ = IOError;
            return false;
        }
        waited += kSlice;
        if (timeout_ms >= 0 && waited >= timeout_ms) {
            error_ = IOError;
            return false;
        }
    }
}

namespace {
std::string trimmed(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool startsWithNoCase(const std::string &s, const char *prefix) {
    for (size_t i = 0; prefix[i]; i++)
        if (i >= s.size() || tolower((unsigned char)s[i]) != tolower((unsigned char)prefix[i]))
            return false;
    return true;
}

bool writeFile(const std::string &path, const std::string &data) {
    std::error_code ec;
    std::filesystem::remove(path, ec); // overwrite any old duplicate
    std::ofstream f(path, std::ios::binary);
    return f && f.write(data.data(), (std::streamsize)data.size()) && f.flush();
}

std::string fileNameOf(const std::string &path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
} // namespace

bool NetSocket::connectTo(const std::string &host, int port, int timeout_ms) {
    close();
    error_ = Ok;
    // resolve (skstream: inet_addr, else gethostbyname -> error 3)
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    const std::string h = trimmed(host);
    if (h.empty() || ::getaddrinfo(h.c_str(), nullptr, &hints, &res) != 0 || !res) {
        error_ = HostNotFound;
        return false;
    }
    sockaddr_in addr{};
    std::memcpy(&addr, res->ai_addr, sizeof(addr));
    ::freeaddrinfo(res);
    addr.sin_port = htons(static_cast<uint16_t>(port));

    fd_ = static_cast<intptr_t>(::socket(AF_INET, SOCK_STREAM, 0));
    if (fd_ < 0) {
        fd_ = -1;
        error_ = NoSocket;
        return false;
    }
    setNonBlocking(fd_);
    int r = ::connect(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
    if (r != 0 && !isConnectPending(socketError())) {
        close();
        error_ = ConnectFailed;
        return false;
    }
    if (r != 0) {
        if (!waitFor(POLLOUT, timeout_ms)) {
            int e = error_;
            close();
            error_ = e == Aborted ? Aborted : ConnectFailed;
            return false;
        }
        int so_error = 0;
        socklen_type len = sizeof(so_error);
        ::getsockopt(fd_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&so_error), &len);
        if (so_error != 0) {
            close();
            error_ = ConnectFailed;
            return false;
        }
    }
    int one = 1;
    ::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&one), sizeof(one));
    return true;
}

void NetSocket::close() {
    if (fd_ >= 0)
        closeSocket(fd_);
    fd_ = -1;
}

bool NetSocket::sendAll(const void *data, size_t size) {
    const char *p = static_cast<const char *>(data);
    while (size > 0) {
        if (fd_ < 0 || !waitFor(POLLOUT, timeout_ms_))
            return false;
        const int n = ::send(fd_, p, static_cast<int>(size), kSendFlags);
        if (n < 0) {
            if (isRetry(socketError()))
                continue;
            error_ = IOError;
            return false;
        }
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

int NetSocket::recvSome(void *data, size_t size) {
    while (true) {
        if (fd_ < 0 || !waitFor(POLLIN, timeout_ms_))
            return -1;
        const int n = ::recv(fd_, static_cast<char *>(data), static_cast<int>(size), 0);
        if (n < 0) {
            if (isRetry(socketError()))
                continue;
            error_ = IOError;
            return -1;
        }
        return static_cast<int>(n);
    }
}

bool NetSocket::recvAll(void *data, size_t size) {
    char *p = static_cast<char *>(data);
    while (size > 0) {
        int n = recvSome(p, size);
        if (n <= 0) {
            if (n == 0)
                error_ = IOError;
            return false;
        }
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

bool NetSocket::recvLine(std::string &line, size_t max_len) {
    line.clear();
    char c;
    while (true) {
        if (recvSome(&c, 1) != 1)
            return false;
        if (c == '\n') {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            return true;
        }
        if (line.size() >= max_len)
            return false;
        line.push_back(c);
    }
}

static std::string sockAddrString(intptr_t fd, bool peer) {
    if (fd < 0)
        return {};
    sockaddr_in a{};
    socklen_type len = sizeof(a);
    int r = peer ? ::getpeername(fd, reinterpret_cast<sockaddr *>(&a), &len)
                 : ::getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len);
    if (r != 0)
        return {};
    char buf[INET_ADDRSTRLEN] = {};
    ::inet_ntop(AF_INET, &a.sin_addr, buf, sizeof(buf));
    return buf;
}

std::string NetSocket::peerAddress() const { return sockAddrString(fd_, true); }

// ---------------------------------------------------------------------------------------------
// NetStream (C4Stream, client role)

namespace {
// C4PacketHeader, #pragma pack(1): char Head[5] = "C4PK", int Type, int Size, int Number
constexpr int kHeaderSize = 17;

void putInt(char *p, int32_t v) {
    uint32_t u = static_cast<uint32_t>(v);
    p[0] = static_cast<char>(u & 0xff);
    p[1] = static_cast<char>((u >> 8) & 0xff);
    p[2] = static_cast<char>((u >> 16) & 0xff);
    p[3] = static_cast<char>((u >> 24) & 0xff);
}
int32_t getInt(const char *p) {
    const auto *u = reinterpret_cast<const unsigned char *>(p);
    return static_cast<int32_t>(u[0] | (u[1] << 8) | (u[2] << 16) | (static_cast<uint32_t>(u[3]) << 24));
}
} // namespace

int NetStream::connectClient(const std::string &local_name, const std::string &address, int port) {
    packet_send_ = packet_receive_ = 0;
    if (!sock_.connectTo(address, port))
        return NoOpen;
    // Send name
    if (putPacket(C4PK_MyName, local_name) != Ok)
        return SendError;
    // Tell host his own address
    if (putPacket(C4PK_YourAddress, sock_.peerAddress()) != Ok)
        return SendError;
    // Receive the host's name
    std::string name;
    if (receivePacket(C4PK_MyName, name) != Ok)
        return ReceiveError;
    peer_name_ = name.c_str();
    return Ok;
}

int NetStream::putPacket(int type, const std::string &data) {
    char head[kHeaderSize] = {'C', '4', 'P', 'K', 0};
    putInt(head + 5, type);
    putInt(head + 9, (int32_t)data.size());
    putInt(head + 13, packet_send_++);
    if (!sock_.isOpen())
        return NoGood;
    if (!sock_.sendAll(head, sizeof(head)))
        return NoGood;
    if (!data.empty() && !sock_.sendAll(data))
        return NoGood;
    return Ok;
}

int NetStream::getPacket(int &type, std::string &data) {
    data.clear();
    char head[kHeaderSize];
    if (!sock_.isOpen() || !sock_.recvAll(head, sizeof(head)))
        return NoGood;
    // (the engine's CrapRecovery resynchronisation is not needed for our short sessions)
    if (std::memcmp(head, "C4PK", 5) != 0)
        return NoPacket;
    type = getInt(head + 5);
    int32_t size = getInt(head + 9);
    int32_t number = getInt(head + 13);
    if (size < 0 || size > 64 * 1024 * 1024)
        return DataError;
    if (size > 0) {
        data.resize(static_cast<size_t>(size));
        if (!sock_.recvAll(data.data(), static_cast<size_t>(size)))
            return DataError;
    }
    if (number != packet_receive_++)
        return OutOfOrder;
    return Ok;
}

int NetStream::receivePacket(int type, std::string &data) {
    int got = 0;
    int r = getPacket(got, data);
    if (r != Ok)
        return r;
    if (got != type)
        return WrongPacket;
    return Ok;
}

int NetStream::receiveFile(const std::string &dir, int type, std::string &path) {
    std::string name;
    int r = receivePacket(C4PK_Filename, name);
    if (r != Ok)
        return r;
    // only the file name part (the host sends GetFilename(ScenarioFilename))
    const std::string file = fileNameOf(name.c_str());
    if (file.empty() || file == "." || file == "..")
        return NoFile;
    path = (std::filesystem::path(dir) / file).string();
    std::string data;
    r = receivePacket(type, data);
    if (r != Ok)
        return r;
    if (!writeFile(path, data))
        return NoFile;
    return Ok;
}

std::string NetStream::resultText(int result) {
    switch (result) {
    case Ok: return "No error";
    case NoGood: return "No good";
    case NoPacket: return "No packet";
    case NoData: return "No data";
    case NoMemory: return "No memory";
    case DataError: return "Data error";
    case SendError: return "Send error";
    case ReceiveError: return "Receive error";
    case OutOfOrder: return "Packet out of order";
    case NoOpen: return "Stream not open";
    case Break: return "Break";
    case WrongPacket: return "Incorrect packet type received";
    case NoFile: return "File error";
    }
    return "Undefined result";
}

// ---------------------------------------------------------------------------------------------
// NetHttp (CStdHttp of the launcher)

void NetHttp::init(const std::string &agent, const std::string &post_target, const std::string &request_type,
                   const std::string &version) {
    agent_ = agent;
    post_target_ = post_target;
    request_type_ = request_type;
    version_ = version;
}

bool NetHttp::connectTo(const std::string &host_in) {
    disconnect();
    std::string host = trimmed(host_in);
    int port = 80; // htons(0x50) in the original; host:port is an extension for local servers
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos && colon > 0 && colon + 1 < host.size() &&
        host.find_first_not_of("0123456789", colon + 1) == std::string::npos) {
        port = atoi(host.c_str() + colon + 1);
        host.resize(colon);
    }
    sock_ = std::make_unique<NetSocket>(abort_);
    if (!sock_->connectTo(host, port)) {
        sock_.reset();
        return false;
    }
    host_name_ = trimmed(host_in);
    return true;
}

void NetHttp::disconnect() {
    sock_.reset();
    host_name_ = "Not connected";
}

bool NetHttp::post(const std::string &text, const std::string &binary) {
    if (!sock_)
        return false;
    // Original header (0x47d5dc) uses bare \n line ends; \r\n is sent instead, which every HTTP
    // server (and the repo's masterserver, which only splits at \r\n) accepts.
    const std::string head = "POST " + post_target_ + " HTTP/1.0\r\nHost: " + host_name_ + "\r\nUser-Agent: " + agent_ +
                             "\r\nContent-Type: " + request_type_ + "\r\nContent-Length: " +
                             std::to_string(text.size() + binary.size()) + "\r\n\r\n";
    if (!sock_->sendAll(head) || !sock_->sendAll(text))
        return false;
    if (!binary.empty() && !sock_->sendAll(binary))
        return false;
    return true;
}

bool NetHttp::receive(NetHttpMessage &msg) {
    msg = NetHttpMessage();
    if (!sock_)
        return false;
    std::string line;
    if (!sock_->recvLine(line, 1024))
        return false;
    msg.status = line;
    // "HTTP/1.0 200 OK": success if the code starts with 2
    const size_t sp = line.find(' ');
    msg.success = sp != std::string::npos && sp + 1 < line.size() && line[sp + 1] == '2';
    long content_length = -1;
    do {
        if (!sock_->recvLine(line, 1024))
            return false;
        if (startsWithNoCase(line, "Content-Length:"))
            content_length = atol(trimmed(line.substr(15)).c_str());
        if (startsWithNoCase(line, "Content-Type:"))
            msg.content_type = trimmed(line.substr(13));
    } while (!line.empty());
    msg.text = msg.content_type.compare(0, 4, "text") == 0;
    if (content_length > 0) {
        if (content_length > 64L * 1024 * 1024)
            return false;
        msg.data.resize(static_cast<size_t>(content_length));
        if (!sock_->recvAll(msg.data.data(), static_cast<size_t>(content_length)))
            return false;
    } else if (content_length < 0) {
        // no length: read until the server closes the connection
        char buf[4096];
        int n;
        while ((n = sock_->recvSome(buf, sizeof(buf))) > 0) {
            msg.data.append(buf, static_cast<size_t>(n));
            if (msg.data.size() > 64 * 1024 * 1024)
                return false;
        }
    }
    return true;
}

bool NetHttp::getPath(const std::string &path, NetHttpMessage &msg) {
    if (!sock_)
        return false;
    // GET format of the original (0x47d564)
    const std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host_name_ + "\r\nUser-Agent: " + agent_ + "\r\n\r\n\r\n";
    if (!sock_->sendAll(req))
        return false;
    return receive(msg);
}

bool NetHttp::getFile(const std::string &host, const std::string &filename, const std::string &target_dir, std::string *saved) {
    // 0x438030: Connect + Get + Disconnect
    if (filename.empty() || target_dir.empty())
        return false;
    if (!connectTo(host))
        return false;
    NetHttpMessage msg;
    const std::string path = filename[0] == '/' ? filename : data_path_ + "/" + filename;
    bool ok = getPath(path, msg) && msg.success;
    disconnect();
    if (!ok)
        return false;
    const std::string target = (std::filesystem::path(target_dir) / fileNameOf(filename)).string();
    if (!writeFile(target, msg.data))
        return false;
    if (saved)
        *saved = target;
    return true;
}

bool NetHttp::obtainStatus(const std::string &host) {
    // 0x438070
    if (!connectTo(host))
        return false;
    // "\r\n" like the engine's master server client (the repo's masterserver needs a line end)
    const std::string text = "version=" + version_ + "&action=status\r\n";
    NetHttpMessage msg;
    bool ok = post(text) && receive(msg) && msg.success && msg.text;
    disconnect();
    if (!ok)
        return false;
    motd_ = netNamedSegment(msg.data, "motd");
    data_path_ = netNamedSegment(msg.data, "dataurl");
    return true;
}

std::string netNamedSegment(const std::string &text, const std::string &name) {
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('&', start);
        if (end == std::string::npos)
            end = text.size();
        const std::string seg = text.substr(start, end - start);
        const size_t eq = seg.find('=');
        if (eq != std::string::npos && eq > 0 && trimmed(seg.substr(0, eq)) == name)
            return trimmed(seg.substr(eq + 1));
        start = end + 1;
    }
    return {};
}

std::string netEnclosedAddress(const std::string &entry, bool angle_brackets) {
    auto enclosed = [&](char open, char close) -> std::string {
        const size_t a = entry.find(open);
        if (a == std::string::npos)
            return {};
        const size_t b = entry.find(close, a + 1);
        if (b == std::string::npos)
            return {};
        return entry.substr(a + 1, b - a - 1);
    };
    std::string r;
    if (angle_brackets)
        r = enclosed('<', '>');
    if (r.empty())
        r = enclosed('(', ')');
    if (r.empty())
        r = entry;
    return trimmed(r);
}
