/* Blocking TCP client sockets for StdHTTP, see StdNet.h. Does not include Compat.h. */

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#endif

// A closed connection must give an error, not the signal SIGPIPE which would end the program
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#include <StdNet.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
static bool NetStartup() {
  static bool started = false;
  if (!started) {
    WSADATA data;
    started = WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }
  return started;
}
#define CloseSocket closesocket
#else
static bool NetStartup() { return true; }
#define CloseSocket close
#endif

StdNetSocket StdNetConnect(const char *szHost, int iPort) {
  if (!NetStartup()) return StdNetInvalid;
  char szPort[16];
  snprintf(szPort, sizeof(szPort), "%d", iPort);
  addrinfo hints, *pResult = NULL;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(szHost, szPort, &hints, &pResult) != 0 || !pResult) return StdNetInvalid;
  StdNetSocket hSocket = StdNetInvalid;
  for (addrinfo *pAddr = pResult; pAddr; pAddr = pAddr->ai_next) {
    auto s = socket(pAddr->ai_family, pAddr->ai_socktype, pAddr->ai_protocol);
#ifdef _WIN32
    if (s == INVALID_SOCKET) continue;
#else
    if (s < 0) continue;
#endif
    if (connect(s, pAddr->ai_addr, (int)pAddr->ai_addrlen) == 0) {
      hSocket = (StdNetSocket)s;
      break;
    }
    CloseSocket(s);
  }
  freeaddrinfo(pResult);
  return hSocket;
}

void StdNetClose(StdNetSocket hSocket) {
  if (hSocket != StdNetInvalid) CloseSocket(hSocket);
}

int StdNetSend(StdNetSocket hSocket, const void *pData, int iSize) {
  int iSent = 0;
  while (iSent < iSize) {
    int iResult = send(hSocket, (const char *)pData + iSent, iSize - iSent, MSG_NOSIGNAL);
#ifndef _WIN32
    if (iResult < 0 && errno == EINTR) continue;
#endif
    if (iResult <= 0) return -1;
    iSent += iResult;
  }
  return iSent;
}

int StdNetRecv(StdNetSocket hSocket, void *pData, int iSize) {
  int iResult;
  do
    iResult = recv(hSocket, (char *)pData, iSize, 0);
#ifdef _WIN32
  while (false);
#else
  while (iResult < 0 && errno == EINTR);
#endif
  return iResult;
}

bool StdNetLocalAddress(StdNetSocket hSocket, char *szBuffer, int iBufferSize) {
  sockaddr_in localAddr;
  socklen_t iSize = sizeof(localAddr);
  if (getsockname(hSocket, (sockaddr *)&localAddr, &iSize) != 0) return false;
  return inet_ntop(AF_INET, &localAddr.sin_addr, szBuffer, iBufferSize) != NULL;
}

bool StdNetIsLoopback(const char *szAddress) { return strncmp(szAddress, "127.", 4) == 0; }

bool StdNetLanAddress(char *szBuffer, int iBufferSize) {
  if (!NetStartup()) return false;
  auto s = socket(AF_INET, SOCK_DGRAM, 0);
#ifdef _WIN32
  if (s == INVALID_SOCKET) return false;
#else
  if (s < 0) return false;
#endif
  // Connecting a UDP socket sends nothing, it only selects the network interface: here the one
  // of the default route (192.0.2.1 is reserved for documentation)
  sockaddr_in target;
  memset(&target, 0, sizeof(target));
  target.sin_family = AF_INET;
  target.sin_port = htons(9);
  target.sin_addr.s_addr = htonl(0xC0000201);
  const bool fOK = connect(s, (sockaddr *)&target, sizeof(target)) == 0 && StdNetLocalAddress((StdNetSocket)s, szBuffer, iBufferSize);
  CloseSocket(s);
  return fOK;
}
