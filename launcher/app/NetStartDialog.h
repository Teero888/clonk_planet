/* NetStartDlg (IDD 3009, DoModal 0x41dfc0): the settings of a network game before it starts. */

#pragma once

#include "ClonkDialog.h"

#include <string>
#include <vector>

class NetStartDialog : public ClonkDialog {
public:
  explicit NetStartDialog(ui::Window *owner);
  // OnOK: the settings to the configuration
  void save();
};

// ExplorerDlg::OnStartClicked with the network active: false if the dialog was cancelled.
// Otherwise the configuration is saved and the engine's network arguments are appended.
bool runNetStartDialog(ui::Window *owner, std::vector<std::string> &engine_args);
