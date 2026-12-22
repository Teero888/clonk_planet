#include "NetStartDialog.h"

#include "Edit.h"
#include "Launcher.h"
#include "Network.h"
#include "Res.h"
#include "UpDown.h"

using namespace ui;

namespace {
// control ids (DoDataExchange 0x41dd40) and their C4Config fields
enum {
  IDD = 3009,
  IDC_WAIT = 2087,          // "Wait for clients"        -> Network\Lobby
  IDC_NOREFREQUEST = 2089,  // "Deny game info requests" -> Network\NoReferenceRequest
  IDC_NORUNTIMEJOIN = 2090, // "No runtime join"         -> Network\NoRuntimeJoin
  IDC_SIGNUP = 2100,        // "Sign up at master server" -> Network\MasterServerSignUp
  IDC_COMMENT = 2110,       // multi line                -> Network\Comment
  IDC_RATE = 2111,          // with the up-down 2260     -> Network\ControlRate (DDV 1..10)
  IDC_ADDRESS = 2154,       //                           -> Network\MasterServerAddress
  IDC_RATE_SPIN = 2260,
  IDC_RATE_LABEL = 2276,
  IDC_COMMENT_LABEL = 2274,
  IDC_ADDRESS_LABEL = 2350,
};

bool cfgFlag(const char *key) {
  const std::string v = launcher::cfg(key, "0");
  return !v.empty() && v != "0";
}
} // namespace

NetStartDialog::NetStartDialog(Window *owner) : ClonkDialog(IDD, owner) {
  // OnInitDialog -> 0x41df10: the texts
  setTitle(res::str(50517)); // "Start Network Game"
  for (int id : std::initializer_list<int>{IDOK, IDCANCEL, IDC_WAIT, IDC_NORUNTIMEJOIN, IDC_NOREFREQUEST, IDC_SIGNUP, IDC_ADDRESS_LABEL, IDC_COMMENT_LABEL, IDC_RATE_LABEL})
    if (Control *c = item(id))
      c->setText(res::controlText(IDD, id));

  // DoModal -> 0x41e090: the values, then DDX
  button(IDC_WAIT)->setCheckState(cfgFlag("Network\\Lobby"));
  button(IDC_NORUNTIMEJOIN)->setCheckState(cfgFlag("Network\\NoRuntimeJoin"));
  button(IDC_NOREFREQUEST)->setCheckState(cfgFlag("Network\\NoReferenceRequest"));
  button(IDC_SIGNUP)->setCheckState(cfgFlag("Network\\MasterServerSignUp"));
  if (auto *spin = item<UpDown>(IDC_RATE_SPIN)) {
    spin->setRange(1, 10); // UDM_SETRANGE 0x1000a
    spin->setPos(launcher::cfgInt("Network\\ControlRate", 1));
  }
  item(IDC_ADDRESS)->setText(launcher::cfg("Network\\MasterServerAddress", "www.clonk.de"));
  item(IDC_COMMENT)->setText(launcher::cfg("Network\\Comment", ""));

  // OnInitDialog / OnSignUpAtServerClicked: the address and its label only with the sign up
  auto sign_up = [this] {
    const bool on = button(IDC_SIGNUP)->checkState() == 1;
    item(IDC_ADDRESS)->setEnabled(on);
    item(IDC_ADDRESS_LABEL)->setEnabled(on);
  };
  sign_up();
  button(IDC_SIGNUP)->onClick = sign_up;
  // OnWaitForParticipantsClicked (0x421000) does nothing

  onOk = [this] {
    // DDX_Text / DDV_MinMaxInt(1, 10) on the rate: MFC's messages (AFX_IDP_PARSE_INT,
    // AFX_IDP_PARSE_INT_RANGE), shown in the message dialog here
    const std::string t = item(IDC_RATE)->text();
    char *end = nullptr;
    const long typed = strtol(t.c_str(), &end, 10);
    const bool number = !t.empty() && !*end;
    if (!number || typed < 1 || typed > 10) {
      clonkMessage(this, number ? "Please enter an integer between 1 and 10." : "Please enter an integer.");
      item(IDC_RATE)->setFocus();
      if (Edit *e = item<Edit>(IDC_RATE))
        e->selectAll();
      return;
    }
    save();
    endModal(IDOK);
  };
  onCancel = [this] { endModal(IDCANCEL); };
}

void NetStartDialog::save() {
  auto flag = [this](int id) { return std::string(button(id)->checkState() == 1 ? "1" : "0"); };
  launcher::setCfg("Network\\Lobby", flag(IDC_WAIT));
  launcher::setCfg("Network\\NoRuntimeJoin", flag(IDC_NORUNTIMEJOIN));
  launcher::setCfg("Network\\NoReferenceRequest", flag(IDC_NOREFREQUEST));
  launcher::setCfg("Network\\ControlRate", item(IDC_RATE)->text());
  launcher::setCfg("Network\\MasterServerSignUp", flag(IDC_SIGNUP));
  launcher::setCfg("Network\\MasterServerAddress", item(IDC_ADDRESS)->text());
  // the configuration stores one line per value
  std::string comment;
  const std::string &c = item(IDC_COMMENT)->text();
  for (size_t i = 0; i < c.size(); ++i) {
    if (c[i] == '\r' && i + 1 < c.size() && c[i + 1] == '\n')
      continue;
    comment += (c[i] == '\n' || c[i] == '\r') ? ' ' : c[i];
  }
  launcher::setCfg("Network\\Comment", comment);
}

bool runNetStartDialog(Window *owner, std::vector<std::string> &engine_args) {
  NetStartDialog dlg(owner);
  if (dlg.exec() != IDOK)
    return false;
  // the engine reads the network settings from the configuration, saved before CreateProcess
  launcher::saveConfig();
  for (const std::string &a : Network::engineArgs())
    engine_args.push_back(a);
  return true;
}
