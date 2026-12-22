#pragma once

// Network protocol clients of the original launcher (Planet.exe), on plain POSIX sockets so the
// launcher does not need a network library. All calls block; they are used from the NetworkBrowser
// worker thread. Every wait is sliced and checks an optional abort flag, so a stopping thread
// never hangs in a socket call.
//
//   NetSocket - TCP connection (the skstream of the original, error codes as skstream: 3 = host
//               not found, 4 = connect failed)
//   NetStream - client side of the engine's C4Stream packet protocol (engine/src/C4Stream.cpp,
//               C4Packet.h): used to request a game reference from a host (port 11111) and to
//               send a message to a host
//   NetHttp   - the launcher's copy of CStdHttp (0x4376e0-0x438070, standard/src/StdHTTP.cpp):
//               master server status / list requests and reference downloads

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

class NetSocket {
public:
    // skstream::getlasterror values used by the launcher (0x436df0)
    enum Error { Ok = 0, NoSocket = 1, HostNotFound = 3, ConnectFailed = 4, IOError = 8, Aborted = 9 };

    explicit NetSocket(const std::atomic<bool> *abort = nullptr) : abort_(abort) {}
    ~NetSocket() { close(); }
    NetSocket(const NetSocket &) = delete;
    NetSocket &operator=(const NetSocket &) = delete;

    bool connectTo(const std::string &host, int port, int timeout_ms = 10000);
    bool isOpen() const { return fd_ >= 0; }
    void close();
    int lastError() const { return error_; }

    bool sendAll(const void *data, size_t size);
    bool sendAll(const std::string &data) { return sendAll(data.data(), data.size()); }
    // exactly size bytes
    bool recvAll(void *data, size_t size);
    // up to size bytes, 0 on orderly close, -1 on error
    int recvSome(void *data, size_t size);
    // one line without the line end (\n or \r\n)
    bool recvLine(std::string &line, size_t max_len = 4096);

    std::string peerAddress() const;  // numeric address of the remote side


private:
    // waits until readable (POLLIN) / writeable (POLLOUT); false on timeout, abort or error
    bool waitFor(short events, int timeout_ms);
    bool aborted() const { return abort_ && abort_->load(); }

    intptr_t fd_ = -1; // socket handle (SOCKET on Windows)
    int error_ = Ok;
    int timeout_ms_ = 15000;
    const std::atomic<bool> *abort_;
};

// C4Packet types (engine/inc/C4Packet.h)
enum NetPacketType {
    C4PK_MyName = 2,
    C4PK_GoodBye = 3,
    C4PK_Filename = 4,
    C4PK_RequestNetworkReference = 8,
    C4PK_NetworkReference = 11,
    C4PK_Message = 21,
    C4PK_YourAddress = 27,
};

class NetStream {
public:
    // C4Stream result codes (engine/inc/C4Stream.h)
    enum Result {
        Ok = 0, NoGood = 1, NoPacket = 2, NoData = 3, NoMemory = 4, DataError = 5, SendError = 6,
        ReceiveError = 7, OutOfOrder = 8, NoOpen = 9, Break = 10, WrongPacket = 11, NoFile = 12,
    };

    explicit NetStream(const std::atomic<bool> *abort = nullptr) : sock_(abort) {}

    // C4Stream::Connect(szName, C4STRM_Client, szAddress, NULL, iPort)
    int connectClient(const std::string &local_name, const std::string &address, int port = 11111);
    int putPacket(int type, const std::string &data = {});
    int getPacket(int &type, std::string &data);
    int receivePacket(int type, std::string &data);
    // C4Stream::ReceiveFile: filename packet, then the data packet; stores it in dir.
    // path receives the full path of the written file.
    int receiveFile(const std::string &dir, int type, std::string &path);
    void close() { sock_.close(); }

    // skstream error of the connection (NetSocket::Error)
    int socketError() const { return sock_.lastError(); }
    std::string peerName() const { return peer_name_; }
    std::string peerAddress() const { return sock_.peerAddress(); }

    // C4Stream::ResultText
    static std::string resultText(int result);

private:
    NetSocket sock_;
    std::string peer_name_;
    int packet_send_ = 0;
    int packet_receive_ = 0;
};

struct NetHttpMessage {
    bool success = false;
    std::string status = "000 No message";
    std::string content_type = "Unknown";
    std::string data;
    bool text = false;
};

class NetHttp {
public:
    explicit NetHttp(const std::atomic<bool> *abort = nullptr) : abort_(abort) {}

    // CStdHttp::Init(agent, post target, request type, client version)
    void init(const std::string &agent, const std::string &post_target, const std::string &request_type,
              const std::string &version);
    // host[:port] (port 80 by default like the original; a port is accepted for local servers)
    bool connectTo(const std::string &host);
    void disconnect();
    bool post(const std::string &text, const std::string &binary = {});
    bool receive(NetHttpMessage &msg);
    // GET <path> (absolute path on the server)
    bool getPath(const std::string &path, NetHttpMessage &msg);
    // CStdHttp::GetFile: GET <DataPath>/<filename>, saved to target_dir/<filename>
    bool getFile(const std::string &host, const std::string &filename, const std::string &target_dir, std::string *saved = nullptr);
    // CStdHttp::ObtainStatus: POST version=..&action=status, reads status, motd and dataurl
    bool obtainStatus(const std::string &host);

    std::string dataPath() const { return data_path_; }
    void setDataPath(const std::string &p) { data_path_ = p; }
    std::string motd() const { return motd_; }

private:
    const std::atomic<bool> *abort_;
    std::unique_ptr<NetSocket> sock_;
    std::string agent_ = "StdHttp Agent";
    std::string host_name_ = "Not connected";
    std::string post_target_;
    std::string request_type_ = "text/plain";
    std::string version_ = "1.00.0";
    std::string motd_ = "Not obtained";
    std::string data_path_;
};

// Value of a named segment in "a=1&b=2" (SCopyNamedSegment with '&' and '=')
std::string netNamedSegment(const std::string &text, const std::string &name);
// Address inside <..> or (..) or the whole text (SCopyEnclosed as used for host list entries)
std::string netEnclosedAddress(const std::string &entry, bool angle_brackets = true);
