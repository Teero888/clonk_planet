// Master server for Clonk Planet: the list of open network games.
//
// Speaks the protocol of the original server (POST to /cgi-bin/cpmaster.pl), so the original engine
// and launcher work with it as well as the ones in this repository. Requests:
//
//   version=4.65.0&action=upload&filename=<name>\r\n<file>   game reference of a host
//   version=4.65.0&action=keep&filename=<name>\r\n           the game is still open
//   version=4.65.0&action=delete&filename=<name>\r\n         the game is over
//   version=4.65.0&action=status                             answer: status=..&motd=..&dataurl=..
//   version=4.65.0&action=list&filename=*.c4s                answer: a line filename=<name>& per game
//   GET <dataurl>/<name>                                     downloads a game reference
//
// GET / and GET /cgi-bin/cpmaster.pl show the list in a browser.
//
// Usage: masterserver [port] [message of the day]
//
// Behind a reverse proxy on the same computer the hosts are told apart by X-Forwarded-For.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Socket;
#define SHUT_WR SD_SEND
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Socket;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

using namespace std;

namespace {

const int kDefaultPort = 80; // the original game always uses port 80
const char *const kScript = "/cgi-bin/cpmaster.pl";
const char *const kDataUrl = "/games";
const size_t kMaxHeader = 16 * 1024;
const size_t kMaxBody = 2 * 1024 * 1024; // references are about 20 KB
const size_t kMaxGames = 1000;
const size_t kMaxGamesPerAddress = 20;
const int kMaxConnections = 100;
const int kSocketTimeout = 15; // s without any data
const int kRequestTimeout = 60; // s for the whole request
const int kGameTimeout = 150;  // s without upload or keep: the host is gone

typedef chrono::steady_clock Clock;

struct Game {
  string address;  // of the host
  string filename; // as sent by the host
  string name;     // unique name in the list
  string data;
  Clock::time_point last_seen;
};

mutex g_mutex; // games and log
map<string, Game> g_games; // key: address/filename
atomic<int> g_connections{0};
string g_motd = "Welcome to the Clonk Planet master server.";

void logLine(const string &text) {
  time_t now = time(nullptr);
  char stamp[32];
  lock_guard<mutex> lock(g_mutex);
  strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S ", localtime(&now));
  cout << stamp << text << endl;
}

string lower(string s) {
  for (char &c : s)
    c = (char)tolower((unsigned char)c);
  return s;
}

bool endsWith(const string &s, const string &end) { return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0; }

// Value of a "name=value&name=value" text
string formValue(const string &text, const string &name) {
  istringstream in(text);
  string part;
  while (getline(in, part, '&'))
    if (part.compare(0, name.size() + 1, name + "=") == 0)
      return part.substr(name.size() + 1);
  return "";
}

// The file name is used in the list, in links and as a file on the players' computers
string safeFilename(const string &name) {
  string s = name.substr(name.find_last_of("/\\") + 1); // npos + 1 is 0
  for (char &c : s) {
    const unsigned char u = (unsigned char)c;
    if (!(isalnum(u) || u >= 0xa0 || strchr("._-", c)))
      c = '_';
  }
  if (s.size() > 100)
    s = s.substr(0, 90) + s.substr(s.size() - 4);
  const string l = lower(s);
  return s.size() > 4 && s[0] != '.' && (endsWith(l, ".c4s") || endsWith(l, ".c4f")) ? s : "";
}

// Goldmine.c4s of 10.0.0.1 -> Goldmine_10-0-0-1.c4s: several hosts can play the same scenario
string uniqueName(const string &filename, string address) {
  replace(address.begin(), address.end(), '.', '-');
  return filename.substr(0, filename.size() - 4) + "_" + address + filename.substr(filename.size() - 4);
}

string escapeHtml(const string &s) {
  string r;
  for (char c : s)
    switch (c) {
    case '&': r += "&amp;"; break;
    case '<': r += "&lt;"; break;
    case '>': r += "&gt;"; break;
    case '"': r += "&quot;"; break;
    default: r += c;
    }
  return r;
}

string escapeUrl(const string &s) {
  static const char hex[] = "0123456789ABCDEF";
  string r;
  for (char c : s) {
    const unsigned char u = (unsigned char)c;
    if (u < 0x80 && (isalnum(u) || strchr("/._-", c)))
      r += c;
    else
      r += {'%', hex[u >> 4], hex[u & 15]};
  }
  return r;
}

string unescapeUrl(const string &s) {
  string r;
  for (size_t i = 0; i < s.size(); i++)
    if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
      r += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else
      r += s[i];
  return r;
}

void removeOldGames() { // locked by the caller
  const Clock::time_point now = Clock::now();
  for (auto it = g_games.begin(); it != g_games.end();)
    if (now - it->second.last_seen > chrono::seconds(kGameTimeout))
      it = g_games.erase(it);
    else
      ++it;
}

// ---------------------------------------------------------------------------------------------

struct Request {
  string method, path, body;
  string forwarded_for; // address of the client, from a reverse proxy
};

struct Response {
  string status = "200 OK";
  string type = "text/plain";
  string body;
  string header; // more header lines
};

Response error(const string &status) {
  Response r;
  r.status = status;
  r.body = status + "\r\n"; // the engine shows the first line to the player
  return r;
}

bool sendAll(Socket sock, const string &data) {
  for (size_t sent = 0; sent < data.size();) {
    const int n = send(sock, data.data() + sent, (int)min<size_t>(data.size() - sent, 1 << 20), MSG_NOSIGNAL);
    if (n <= 0)
      return false;
    sent += (size_t)n;
  }
  return true;
}

// Returns an HTTP error, or an empty string. The original programs end the header lines with "\n"
// only, everything else uses "\r\n".
string readRequest(Socket sock, Request &req) {
  const Clock::time_point end = Clock::now() + chrono::seconds(kRequestTimeout);
  string data;
  char chunk[8192];
  auto more = [&] {
    const int n = Clock::now() < end ? recv(sock, chunk, sizeof(chunk), 0) : 0;
    if (n > 0)
      data.append(chunk, (size_t)n);
    return n > 0;
  };
  // Header: up to the first empty line
  size_t header_end = string::npos;
  while (true) {
    for (size_t p = data.find('\n'); p != string::npos && header_end == string::npos; p = data.find('\n', p + 1))
      if (data.compare(p + 1, 1, "\n") == 0)
        header_end = p + 2;
      else if (data.compare(p + 1, 2, "\r\n") == 0)
        header_end = p + 3;
    if (header_end != string::npos)
      break;
    if (data.size() > kMaxHeader)
      return "431 Request Header Fields Too Large";
    if (!more())
      return "408 Request Timeout";
  }
  istringstream header(data.substr(0, header_end));
  string line;
  getline(header, line);
  istringstream first(line);
  first >> req.method >> req.path;
  size_t length = 0;
  while (getline(header, line)) {
    const size_t colon = line.find(':');
    if (colon == string::npos)
      continue;
    const string name = lower(line.substr(0, colon));
    if (name == "x-forwarded-for") {
      // the last address is the one that the proxy itself has seen
      const size_t comma = line.rfind(',');
      const size_t start = line.find_first_not_of(" \t", (comma == string::npos ? colon : comma) + 1);
      const size_t stop = line.find_last_not_of(" \t\r");
      req.forwarded_for = start == string::npos || stop < start ? "" : line.substr(start, stop - start + 1);
    }
    if (name != "content-length")
      continue;
    const string value = line.substr(colon + 1);
    char *stop = nullptr;
    const long long n = strtoll(value.c_str(), &stop, 10);
    if (stop == value.c_str() || n < 0)
      return "400 Bad Request";
    if ((unsigned long long)n > kMaxBody)
      return "413 Payload Too Large";
    length = (size_t)n;
  }
  while (data.size() < header_end + length)
    if (!more())
      return "408 Request Timeout";
  req.body = data.substr(header_end, length);
  return "";
}

Response gameList() {
  Response r;
  lock_guard<mutex> lock(g_mutex);
  removeOldGames();
  for (const auto &entry : g_games)
    r.body += "filename=" + entry.second.name + "&size=" + to_string(entry.second.data.size()) + "\r\n";
  if (r.body.empty())
    r.body = "\r\n"; // an empty answer means "length unknown" to the original programs
  return r;
}

Response gamePage() {
  Response r;
  r.type = "text/html; charset=iso-8859-1"; // encoding of the file names
  ostringstream html;
  html << "<!DOCTYPE html>\n<html><head><title>Clonk Planet Master Server</title></head><body>\n"
       << "<h1>Clonk Planet Master Server</h1>\n<h2>Active Games</h2>\n<ul>\n";
  lock_guard<mutex> lock(g_mutex);
  removeOldGames();
  // (the launchers up to 2026 read these links)
  for (const auto &entry : g_games)
    html << "<li><a href=\"/file/" << escapeUrl(entry.first) << "\">" << escapeHtml(entry.second.address + " - " + entry.second.filename) << "</a></li>\n";
  if (g_games.empty())
    html << "<li>No open games</li>\n";
  html << "</ul>\n</body></html>\n";
  r.body = html.str();
  return r;
}

Response gameFile(const string &path) {
  Response r;
  lock_guard<mutex> lock(g_mutex);
  removeOldGames();
  for (const auto &entry : g_games)
    if (path == "/file/" + entry.first || path == string(kDataUrl) + "/" + entry.second.name) {
      r.type = "application/octet-stream";
      r.header = "Content-Disposition: attachment; filename=\"" + entry.second.filename + "\"\r\n";
      r.body = entry.second.data;
      return r;
    }
  return error("404 Not Found");
}

Response handlePost(const Request &req, const string &address) {
  // The first line is the request, a file can follow
  const size_t line_end = min(req.body.find('\n'), req.body.size());
  string text = req.body.substr(0, line_end);
  while (!text.empty() && (text.back() == '\r' || text.back() == ' '))
    text.pop_back();
  const string action = formValue(text, "action");
  Response ok;
  ok.body = "OK\r\n";
  if (action == "status") {
    ok.body = "status=Online&motd=" + g_motd + "&dataurl=" + kDataUrl;
    return ok;
  }
  if (action == "list")
    return gameList();
  if (action != "upload" && action != "keep" && action != "delete")
    return error("400 Bad Request");

  const string filename = safeFilename(formValue(text, "filename"));
  if (filename.empty())
    return error("400 Bad Request");
  const string key = address + "/" + filename;
  bool logged = true;
  {
    lock_guard<mutex> lock(g_mutex);
    removeOldGames();
    auto it = g_games.find(key);
    if (action == "upload") {
      string data = line_end < req.body.size() ? req.body.substr(line_end + 1) : "";
      if (data.empty())
        return error("400 Bad Request");
      logged = it == g_games.end();
      if (logged) {
        const auto same = count_if(g_games.begin(), g_games.end(), [&](const pair<const string, Game> &g) { return g.second.address == address; });
        if (g_games.size() >= kMaxGames || (size_t)same >= kMaxGamesPerAddress)
          return error("503 Too many games");
      }
      g_games[key] = {address, filename, uniqueName(filename, address), move(data), Clock::now()};
    } else if (action == "keep") {
      // An unknown game (after a restart of the server) comes back with the next upload
      logged = false;
      if (it != g_games.end())
        it->second.last_seen = Clock::now();
    } else {
      logged = it != g_games.end();
      if (logged)
        g_games.erase(it);
    }
  }
  if (logged)
    logLine((action == "upload" ? "New game " : "Game over ") + key);
  return ok;
}

Response handle(const Request &req, const string &address) {
  if (req.method == "POST")
    return handlePost(req, address);
  if (req.method != "GET" && req.method != "HEAD")
    return error("405 Method Not Allowed");
  const string path = unescapeUrl(req.path.substr(0, req.path.find('?')));
  if (path == "/" || path == kScript)
    return gamePage();
  return gameFile(path);
}

// Address of the player: only a reverse proxy on this computer may name another one than its own
string clientAddress(const Request &req, const string &peer) {
  in_addr ip;
  return peer == "127.0.0.1" && inet_pton(AF_INET, req.forwarded_for.c_str(), &ip) == 1 ? req.forwarded_for : peer;
}

void handleClient(Socket sock, const string &peer) {
  try {
#ifdef _WIN32
    const DWORD timeout = kSocketTimeout * 1000;
#else
    const timeval timeout = {kSocketTimeout, 0};
#endif
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout));
    Request req;
    const string problem = readRequest(sock, req);
    const Response r = problem.empty() ? handle(req, clientAddress(req, peer)) : error(problem);
    const string header = "HTTP/1.0 " + r.status + "\r\nContent-Type: " + r.type + "\r\nContent-Length: " + to_string(r.body.size()) + "\r\n" + r.header + "Connection: close\r\n\r\n";
    if (sendAll(sock, req.method == "HEAD" ? header : header + r.body)) {
      // Wait for the client to close: closing with unread data could cut off the answer
      shutdown(sock, SHUT_WR);
      char rest[4096];
      for (int i = 0; i < 1000 && recv(sock, rest, sizeof(rest), 0) > 0; i++) {
      }
    }
  } catch (const exception &e) { // out of memory
    logLine(string("Error: ") + e.what());
  }
  closesocket(sock);
  g_connections--;
}

} // namespace

int main(int argc, char **argv) {
  int port = kDefaultPort;
  if (argc > 1) {
    port = atoi(argv[1]);
    if (port < 1 || port > 65535) {
      cerr << "Usage: " << argv[0] << " [port] [message of the day]" << endl;
      return 1;
    }
  }
  if (argc > 2) {
    g_motd = argv[2];
    replace(g_motd.begin(), g_motd.end(), '&', '+'); // separates the values of the answer
  }
#ifdef _WIN32
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  const Socket server = socket(AF_INET, SOCK_STREAM, 0);
#ifndef _WIN32 // (on Windows this would allow a second server on the same port)
  const int opt = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));
#endif
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = INADDR_ANY;
  addr.sin_port = htons((unsigned short)port);
  if (server == INVALID_SOCKET || ::bind(server, (sockaddr *)&addr, sizeof(addr)) != 0 || listen(server, 50) != 0) {
    cerr << "Cannot listen on port " << port << ": it is in use or needs administrator rights (Linux: ports below 1024)" << endl;
    return 1;
  }
  logLine("Master server listening on port " + to_string(port));

  while (true) {
    sockaddr_in client{};
    socklen_t size = sizeof(client);
    const Socket sock = accept(server, (sockaddr *)&client, &size);
    if (sock == INVALID_SOCKET) {
      this_thread::sleep_for(chrono::milliseconds(50)); // e.g. too many open files
      continue;
    }
    if (g_connections >= kMaxConnections) {
      closesocket(sock);
      continue;
    }
    char ip[INET_ADDRSTRLEN] = "";
    inet_ntop(AF_INET, &client.sin_addr, ip, sizeof(ip));
    g_connections++;
    try {
      thread(handleClient, sock, string(ip)).detach();
    } catch (const exception &) { // no more threads
      closesocket(sock);
      g_connections--;
    }
  }
}
