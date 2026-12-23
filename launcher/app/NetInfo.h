/* The IP configuration button of the network options. The original started Windows 98's
   winipcfg.exe; here the launcher shows what players need to know to host a game: the computer's
   name, its addresses and its router. */

#pragma once

#include "ClonkDialog.h"

#include <string>
#include <vector>

struct NetInfo {
  struct Address {
    std::string address; // IPv4, the engine knows no other
    std::string adapter; // "enp4s0", "Ethernet"
  };
  std::string host_name;
  std::vector<Address> addresses; // the one of the default route first
  std::string gateway;            // of the default route, empty if there is none
};

std::string hostName();
// The active adapters without the loopback
NetInfo readNetInfo();

class NetInfoDialog : public ClonkDialog {
public:
  enum { IDC_NAMES = 100, IDC_VALUES = 101, IDC_NOTE = 102 };
  NetInfoDialog(ui::Window *owner, const NetInfo &info);
};
