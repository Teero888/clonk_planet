/* The launcher's network watch (Planet.exe 0x41e180-0x41f210 "C4NetWatch" plus the ExplorerDlg
   network handlers 0x414fe0, 0x415820-0x415a00, OnUserMsg2/16/17).

   While the network is active (config Network\Active), a worker thread polls every two seconds:
     - one entry of the host list (Network\HostList, "; " separated, "Name (address)" allowed):
       connects with the engine's C4Stream protocol on port 11111 and requests the game reference
       (each host at most once per 60 s),
     - every 30th cycle the master server (Network\MasterServerAddress): action=status once for
       the data url, then action=list&filename=*.c4s, then GET <dataurl>/<filename> of every
       listed reference.
   Received references (scenario groups with [Head] NetworkReference=1, written by the engine's
   C4Game::SaveNetworkReference) are stored in the "Network" folder <data>/Network.c4f, which is
   created from the BINARY template 5004 when the network is activated and deleted when it is
   deactivated or the launcher closes. References older than 70 s are removed again.

   Status texts (string ids 51200-51220) and the clip of the planet symbol (6000 network error,
   6001 inactive, 6002 receiving, 6003 searching, 6004 active) come to the main thread through the
   callbacks. */

#pragma once

#include "GroupEdit.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// [Head] network data of a reference scenario (C4Scenario: Network*)
struct NetReference {
  bool reference = false;       // NetworkReference=1
  bool lobby = false;           // NetworkLobby
  bool developer_mode = false;  // NetworkDeveloperMode
  bool no_runtime_join = false; // NetworkNoRuntimeJoin
  std::string title;            // Title
  std::string host_name;        // NetworkHostName
  std::string host_address;     // NetworkHostAddress
  std::string filename;         // NetworkFilename (scenario path on the host)
};

// Config the watch works with (copied into the thread at init)
struct NetWatchSettings {
  bool active = false;
  std::string local_name;       // Network\LocalName
  std::string host_list;        // Network\HostList ("; " separated)
  std::string master_address;   // Network\MasterServerAddress without a directory part
  std::string master_directory; // directory part of the address or Network\MasterServerDirectory
  std::string temp_dir;         // where received files are stored before they go into Network.c4f
};

struct NetWatchState;

class Network {
public:
  // Clips of the planet symbol (SysAnimate32 control 2000 of the main window)
  enum Avi { AviError = 6000, AviInactive = 6001, AviReceiving = 6002, AviSearching = 6003, AviActive = 6004 };

  Network();
  ~Network();
  Network(const Network &) = delete;
  Network &operator=(const Network &) = delete;

  // Main thread notifications: a status line text (ExplorerDlg::OnUserMsg2 -> SetStatus), the
  // planet symbol's clip, and Network.c4f created, deleted or changed
  std::function<void(const std::string &)> onStatus;
  std::function<void(int avi)> onAnimation;
  std::function<void()> onFolderChanged;

  // ExplorerDlg::NetworkInit (0x414fe0): applies the config (Network\Active, host list, master
  // server, local name). Creates or deletes the Network folder and starts the watch thread.
  // Call at startup (OnInitDialog) and after the options dialog was closed with OK.
  void init();
  // Sets Network\Active (in memory) and calls init()
  void activate();
  void deactivate();
  // 0x415a00 without its sound: flips Network\Active and calls init()
  void toggle();
  bool isActive() const { return active_; }
  // OnUserMsg7: re-init when active and log "Network reset."
  void reset();
  // The watch pauses while the engine or the options dialog runs (0x41e540 / 0x41e530)
  void pause();
  void resume();
  // 0x431000: sends a message to the host of a reference (in the background)
  void sendMessage(const NetReference &ref, const std::string &text);
  // ExplorerDlg::OnClose: deletes the Network folder; stops the thread
  void shutdown();

  // <data>/Network.c4f
  std::string networkFolder() const;
  int avi() const { return avi_; }

  // Scenario.txt [Head] of a scenario item; false if it cannot be read
  static bool readReference(const ItemPath &scenario, NetReference &out);
  // Network part of the start checks (ExplorerDlg 0x4152c0) for a reference: 0 if it may be
  // joined, else the string id of the message to show (51134, 51135, 51119)
  static int joinCheck(const NetReference &ref, bool developer_mode);
  // Extra engine arguments of a network start (OnStartClicked): "--lobby" if Network\Active and
  // Network\Lobby
  static std::vector<std::string> engineArgs();

private:
  friend struct NetWatchState;
  bool ensureFolder(); // 0x415820 / 0x415900(1)
  void removeFolder(); // 0x415900(0)
  void setAvi(int id);
  void status(int id, const std::string &arg = {});
  void startThread();
  void stopThread();
  NetWatchSettings readSettings() const;
  void referenceReceived(const std::string &file);
  void purge();

  bool active_ = false;
  int avi_ = 0;
  std::string temp_dir_;
  std::shared_ptr<NetWatchState> watch_;
  // calls the worker posts to the main thread run only while this lives
  std::shared_ptr<int> alive_;
};
