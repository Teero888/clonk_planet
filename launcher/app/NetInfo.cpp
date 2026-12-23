#include "NetInfo.h"

#include "Canvas.h"
#include "Res.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace ui;

std::string hostName() {
  char name[256] = {};
  if (gethostname(name, sizeof(name) - 1) != 0)
    return "localhost";
  return name;
}

namespace {

std::string addressText(const sockaddr *sa) {
  char text[INET_ADDRSTRLEN] = "";
  if (sa && sa->sa_family == AF_INET)
    inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in *>(sa)->sin_addr, text, sizeof(text));
  return text;
}

#ifndef _WIN32
// The default route with the lowest metric (Linux only, the file does not exist elsewhere)
void defaultRoute(std::string &adapter, std::string &gateway) {
  std::ifstream routes("/proc/net/route");
  std::string line;
  std::getline(routes, line); // the titles
  long best = -1;
  while (std::getline(routes, line)) {
    std::istringstream fields(line);
    std::string iface, destination, gate, flags, refs, use, mask;
    long metric = 0;
    if (!(fields >> iface >> destination >> gate >> flags >> refs >> use >> metric >> mask))
      continue;
    if (destination != "00000000" || mask != "00000000" || (best >= 0 && metric >= best))
      continue;
    best = metric;
    adapter = iface;
    // the bytes of the address as they are in memory
    in_addr a{};
    a.s_addr = (in_addr_t)strtoul(gate.c_str(), nullptr, 16);
    char text[INET_ADDRSTRLEN] = "";
    gateway = a.s_addr && inet_ntop(AF_INET, &a, text, sizeof(text)) ? text : "";
  }
}
#endif

} // namespace

NetInfo readNetInfo() {
  NetInfo info;
  info.host_name = hostName();
  std::string main_adapter;
#ifdef _WIN32
  const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
  ULONG size = 16 * 1024, result = ERROR_BUFFER_OVERFLOW;
  std::vector<uint64_t> buffer; // aligned for the structures
  IP_ADAPTER_ADDRESSES *first = nullptr;
  for (int i = 0; i < 3 && result == ERROR_BUFFER_OVERFLOW; i++) {
    buffer.resize(size / sizeof(uint64_t) + 1);
    first = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
    result = GetAdaptersAddresses(AF_INET, flags, nullptr, first, &size);
  }
  ULONG best = ~0ul;
  for (IP_ADAPTER_ADDRESSES *a = result == NO_ERROR ? first : nullptr; a; a = a->Next) {
    if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
      continue;
    char name[256] = "";
    WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, name, sizeof(name) - 1, nullptr, nullptr);
    for (auto *u = a->FirstUnicastAddress; u; u = u->Next)
      info.addresses.push_back({addressText(u->Address.lpSockaddr), name});
    if (a->FirstGatewayAddress && a->Ipv4Metric < best) {
      best = a->Ipv4Metric;
      main_adapter = name;
      info.gateway = addressText(a->FirstGatewayAddress->Address.lpSockaddr);
    }
  }
#else
  defaultRoute(main_adapter, info.gateway);
  ifaddrs *list = nullptr;
  if (getifaddrs(&list) == 0) {
    for (const ifaddrs *a = list; a; a = a->ifa_next)
      if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && (a->ifa_flags & IFF_UP) && !(a->ifa_flags & IFF_LOOPBACK))
        info.addresses.push_back({addressText(a->ifa_addr), a->ifa_name});
    freeifaddrs(list);
  }
#endif
  std::stable_partition(info.addresses.begin(), info.addresses.end(), [&](const NetInfo::Address &a) { return a.adapter == main_adapter; });
  return info;
}

namespace {

const Json &dialogTemplate() {
  // the controls get their places from the size of the texts; 0x50000080: SS_LEFT | SS_NOPREFIX
  static const Json t = Json::parse(R"({"w": 0, "h": 0, "title": "", "controls": [
    {"id": 100, "cls": "Static", "key": "", "x": 0, "y": 0, "w": 1, "h": 1, "style": 1342177408, "exstyle": 0},
    {"id": 101, "cls": "Static", "key": "", "x": 0, "y": 0, "w": 1, "h": 1, "style": 1342177408, "exstyle": 0},
    {"id": 102, "cls": "Static", "key": "", "x": 0, "y": 0, "w": 1, "h": 1, "style": 1342177408, "exstyle": 0},
    {"id": 1, "cls": "Button", "key": "OK", "x": 0, "y": 0, "w": 64, "h": 14, "style": 1342242817, "exstyle": 0}]})");
  return t;
}

Size textSize(const Control &c, int width, unsigned format) {
  Image none(1, 1);
  Canvas canvas(none);
  Rect r(0, 0, width, 0);
  canvas.drawText(c.font(), c.text(), r, format | DT_NOPREFIX | DT_CALCRECT, 0);
  return r.size();
}

} // namespace

NetInfoDialog::NetInfoDialog(Window *owner, const NetInfo &info) : ClonkDialog(dialogTemplate(), 0, true, owner) {
  setTitle(res::str(50020)); // "IP configuration"
  std::string names = res::str(53000), values = info.host_name; // "Computer name:"
  auto row = [&](const std::string &name, const std::string &value) {
    names += "\n" + name;
    values += "\n" + value;
  };
  if (info.addresses.empty())
    row(res::str(53001), res::str(53004)); // "IP address:", "No network found"
  for (size_t i = 0; i < info.addresses.size(); i++) // "Other addresses:"
    row(i < 2 ? res::str(53001 + (int)i) : "", info.addresses[i].address + " (" + info.addresses[i].adapter + ")");
  if (!info.gateway.empty())
    row(res::str(53003), info.gateway); // "Router:"
  item(IDC_NAMES)->setText(names);
  item(IDC_VALUES)->setText(values);
  item(IDC_NOTE)->setText(res::str(53005));
  button(IDOK)->setText(res::str(50026));

  const int margin = dluX(8), gap = dluY(8);
  const Size n = textSize(*item(IDC_NAMES), 0, 0), v = textSize(*item(IDC_VALUES), 0, 0);
  const int width = std::max(dluX(200), n.w + margin + v.w);
  const Size note = textSize(*item(IDC_NOTE), width, DT_WORDBREAK);
  int y = gap;
  item(IDC_NAMES)->setGeometry(Rect::xywh(margin, y, n.w, n.h));
  item(IDC_VALUES)->setGeometry(Rect::xywh(margin + n.w + margin, y, width - n.w - margin, v.h));
  y += std::max(n.h, v.h) + gap;
  item(IDC_NOTE)->setGeometry(Rect::xywh(margin, y, width, note.h));
  y += note.h + gap;
  Button *ok = button(IDOK);
  ok->move({margin + (width - ok->width()) / 2, y});
  setClientSize({width + 2 * margin, y + ok->height() + gap});
  onOk = [this] { endModal(IDOK); };
  onCancel = [this] { endModal(IDCANCEL); };
  setFocusWidget(ok);
}
