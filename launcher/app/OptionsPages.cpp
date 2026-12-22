#include "OptionsPages.h"

#include "ComboBox.h"
#include "Edit.h"
#include "HotKey.h"
#include "ImageList.h"
#include "Joystick.h"
#include "FileDialog.h"
#include "Launcher.h"
#include "ListBox.h"
#include "Res.h"
#include "Skin.h"
#include "Trackbar.h"
#include "UpDown.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <unistd.h>
#endif

using namespace ui;

namespace {

bool sameText(const std::string &a, const char *b) {
  if (a.size() != strlen(b))
    return false;
  for (size_t i = 0; i < a.size(); i++)
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  return true;
}

// The first of the programs found in the PATH, started without waiting
void runTool(std::initializer_list<const char *> programs, const std::vector<std::string> &args = {}) {
  const char *path = getenv("PATH");
#ifdef _WIN32
  const char sep = ';';
#else
  const char sep = ':';
#endif
  for (const char *p : programs) {
    std::string dirs = path ? path : "";
    size_t start = 0;
    while (start <= dirs.size()) {
      size_t end = dirs.find(sep, start);
      if (end == std::string::npos)
        end = dirs.size();
      const std::string dir = dirs.substr(start, end - start);
      start = end + 1;
      if (dir.empty())
        continue;
      const std::string file = (std::filesystem::path(dir) / p).string();
      std::error_code ec;
      if (std::filesystem::is_regular_file(file, ec) && App::startProcess(file, args, {}, nullptr))
        return;
    }
  }
}

std::string hostName() {
  char name[256] = {};
  if (gethostname(name, sizeof(name) - 1) != 0)
    return "localhost";
  return name;
}

std::string upper(std::string s) {
  for (char &c : s)
    c = (char)toupper((unsigned char)c);
  return s;
}

// The image list of the keyboard and game pad pages (bitmap 1008, 32 px, mask color 0xff00ff),
// in the screen's colors (OptionsKeyboardBlock1.png: the green is 0,128,0, not 16 bit's 0,132,0)
const ImageList &controlIcons() {
  static ImageList list(32, 32, false);
  if (list.count() == 0)
    list.addMasked(res::bitmap(1008), rgb(255, 0, 255));
  return list;
}

} // namespace

// ============================================================================ PageProgram

OptProgramPage::OptProgramPage(Widget *parent) : OptPage(3020, parent) {
  // FUN_00424530 (ctor): language radio index 0 = "DE", 1 = "US", none otherwise
  const std::string lang = launcher::cfg("General\\Language");
  setChecked(2207, sameText(lang, "DE"));
  setChecked(2208, sameText(lang, "US"));

  // the font: DDX_CBString(FEFontName); the list is filled on drop down (On2105, CBN_DROPDOWN:
  // EnumFontFamilies). The engine draws with Comic Sans only.
  ComboBox *font = item<ComboBox>(2105);
  font->setText(launcher::cfg("General\\FEFontName", "Comic Sans MS"));
  font->onCommand = [font](Control *, int code) {
    if (code == CBN_DROPDOWN && font->count() == 0)
      font->addString("Comic Sans MS");
  };

  // DDX_Text + DDV_MinMaxInt(8, 16), UDM_SETRANGE(8, 16)
  item<UpDown>(2262)->setRange(8, 16);
  item<UpDown>(2263)->setRange(8, 16);
  item<UpDown>(2262)->setPos(cfgInt("General\\FEFontSize", 9));
  item<UpDown>(2263)->setPos(cfgInt("General\\RXFontSize", 10));

  setChecked(2098, cfgInt("Explorer\\ShowQuickStart", 1) != 0);
  setChecked(2080, cfgInt("Developer\\Active", 0) != 0);
  button(2080)->onClick = [this] { onDeveloperClicked(); };

  // PageProgram::OnInitDialog: the developer mode is only offered to registered players
  if (!launcher::registered()) {
    item(2324)->hide();
    button(2080)->hide();
  }
}

// PageProgram::OnDeveloperActiveClicked
void OptProgramPage::onDeveloperClicked() {
  if (!checked(2080))
    return;
  if (showLicense(dialog())) {
    std::string password;
    if (clonkPrompt(dialog(), res::str(51105), password, true) && password == res::str(51601))
      return; // "Enter password:"
  }
  setChecked(2080, false);
}

// FUN_004245f0
void OptProgramPage::apply() {
  const char *lang = checked(2207) ? "DE" : checked(2208) ? "US" : nullptr;
  if (lang)
    launcher::setCfg("General\\Language", lang);
  const std::string font = item<ComboBox>(2105)->currentText();
  if (!font.empty()) {
    launcher::setCfg("General\\FEFontName", font);
    launcher::setCfg("General\\RXFontName", font);
  }
  setCfgInt("General\\FEFontSize", item<UpDown>(2262)->pos());
  setCfgInt("General\\RXFontSize", item<UpDown>(2263)->pos());
  setCfgInt("Developer\\Active", checked(2080));
  setCfgInt("Explorer\\ShowQuickStart", checked(2098));
}

// ============================================================================ PageGraphics

namespace {
const std::pair<int, const char *> GRAPHICS_CHECKS[] = {
    {2077, "Graphics\\ColorAnimation"},       {2091, "Graphics\\ShowCommands"},     {2094, "Graphics\\ShowPlayerInfoAlways"},
    {2095, "Graphics\\ShowPortraits"},         {2104, "Graphics\\SplitscreenDividers"}, {2101, "Graphics\\ShowStartupMessages"},
};
const int RESOLUTIONS[] = {2215, 2216, 2217}; // 640x480, 800x600, 1024x768
} // namespace

OptGraphicsPage::OptGraphicsPage(Widget *parent) : OptPage(3015, parent) {
  // FUN_00418dc0 (ctor) / PageGraphics::OnInitDialog
  const int res = cfgInt("Graphics\\Resolution", 1) - 1;
  for (int i = 0; i < 3; i++)
    setChecked(RESOLUTIONS[i], i == res);
  for (const auto &c : GRAPHICS_CHECKS)
    setChecked(c.first, cfgInt(c.second, 1) != 0);
  // "DirectDraw software emulation" is !DDrawAccel
  setChecked(2078, cfgInt("Graphics\\DDrawAccel", 1) == 0);
  // CSliderCtrl::SetRange(0, 300), TBM_SETPOS(SmokeLevel)
  Trackbar *smoke = item<Trackbar>(2247);
  smoke->setRange(0, 300);
  smoke->setPos(cfgInt("Graphics\\SmokeLevel", 200));
}

// FUN_00418d10
void OptGraphicsPage::apply() {
  for (int i = 0; i < 3; i++)
    if (checked(RESOLUTIONS[i]))
      setCfgInt("Graphics\\Resolution", i + 1);
  for (const auto &c : GRAPHICS_CHECKS)
    setCfgInt(c.second, checked(c.first));
  setCfgInt("Graphics\\SmokeLevel", item<Trackbar>(2247)->pos());
  setCfgInt("Graphics\\DDrawAccel", !checked(2078));
}

// ============================================================================ PageSound

namespace {
const std::pair<int, const char *> SOUND_CHECKS[] = {
    {2084, "Sound\\RXSound"}, {2085, "Sound\\RXSoundLoops"}, {2086, "Sound\\RXMusic"}, {2082, "Sound\\FESamples"}, {2083, "Sound\\FEMusic"},
};
}

OptSoundPage::OptSoundPage(Widget *parent) : OptPage(3021, parent) {
  // FUN_00429b30 / PageSound::OnInitDialog
  for (const auto &c : SOUND_CHECKS)
    setChecked(c.first, cfgInt(c.second, 1) != 0);
  // PageSound::OnSoundfxClicked: the sound loops only with the sound effects
  auto update_loops = [this] { item(2085)->setEnabled(checked(2084)); };
  button(2084)->onClick = update_loops;
  update_loops();
  // PageSound::OnVolumeClicked runs sndvol32.exe: the platform's mixer
  button(2073)->onClick = [] {
#ifdef _WIN32
    runTool({"sndvol.exe", "sndvol32.exe"});
#else
    runTool({"pavucontrol", "pwvucontrol"});
#endif
  };
}

// FUN_00429a70
void OptSoundPage::apply() {
  for (const auto &c : SOUND_CHECKS)
    setCfgInt(c.second, checked(c.first));
}

// ============================================================================ PageKeyboard

namespace {
// per key index (Config.Keyboard[block][i]): hotkey, block 4 edit, icon static
const int KBD_HOTKEY[12] = {2112, 2116, 2117, 2118, 2119, 2120, 2121, 2122, 2123, 2113, 2114, 2115};
const int KBD_FIXED[12] = {2131, 2135, 2136, 2137, 2138, 2139, 2140, 2141, 2142, 2132, 2133, 2134};
const int KBD_ICON[12] = {2002, 2008, 2009, 2010, 2011, 2012, 2013, 2014, 2015, 2003, 2004, 2005};
const int KBD_BLOCK_RADIO[4] = {2035, 2036, 2037, 2038};

// C4Config defaults of the section "Controls"; block 4 is fixed
const int KBD_DEFAULT[4][12] = {
    {'Q', 'W', 'E', 'A', 'S', 'D', 'Y', 'X', 'C', 226, 'V', 'F'},
    {103, 104, 105, 100, 101, 102, 97, 98, 99, 96, 110, 107},
    {'I', 'O', 'P', 'K', 'L', 192, 188, 190, 189, 'M', 222, 186},
    {VK_INSERT, VK_HOME, VK_PRIOR, VK_DELETE, VK_UP, VK_NEXT, VK_LEFT, VK_DOWN, VK_RIGHT, VK_END, VK_RETURN, VK_BACK},
};

std::string kbdKey(int block, int i) { return "Controls\\Kbd" + std::to_string(block) + "Key" + std::to_string(i + 1); }

// FUN_0041beb0: the names of the fixed keys of block 4
std::string fixedKeyName(int vk) {
  switch (vk) {
  case VK_BACK: return res::str(50900);
  case VK_RETURN: return res::str(50909);
  case VK_PRIOR: return res::str(50908);
  case VK_NEXT: return res::str(50907);
  case VK_END: return res::str(50903);
  case VK_HOME: return res::str(50904);
  case VK_LEFT: return res::str(50906);
  case VK_UP: return res::str(50911);
  case VK_RIGHT: return res::str(50910);
  case VK_DOWN: return res::str(50902);
  case VK_INSERT: return res::str(50905);
  case VK_DELETE: return res::str(50901);
  default: return {};
  }
}
} // namespace

OptKeyboardPage::OptKeyboardPage(Widget *parent) : OptPage(3016, parent) {
  // PageKeyboard::ctor: the page works on the config values
  for (int b = 0; b < 4; b++)
    for (int i = 0; i < 12; i++)
      keys_[b][i] = b < 3 ? cfgInt(kbdKey(b + 1, i), KBD_DEFAULT[b][i]) : KBD_DEFAULT[b][i];
  // FUN_0041bfe0: the fixed keys
  for (int i = 0; i < 12; i++)
    item(KBD_FIXED[i])->setText(fixedKeyName(keys_[3][i]));
  for (int i = 0; i < 12; i++)
    hotkeys_[i] = item<HotKey>(KBD_HOTKEY[i]);
  for (int b = 0; b < 4; b++)
    button(KBD_BLOCK_RADIO[b])->onClick = [this, b] { onBlockClicked(b + 1); };
  button(2060)->onClick = [this] { onResetClicked(); };
  // PageKeyboard::OnInitDialog: BLOCK1 checked, OnBlock1Clicked without storing the controls
  loading_ = true;
  setChecked(KBD_BLOCK_RADIO[0], true);
  onBlockClicked(1);
}

void OptKeyboardPage::selectBlock(int block) {
  if (block < 1 || block > 4)
    return;
  for (int b = 0; b < 4; b++)
    setChecked(KBD_BLOCK_RADIO[b], b == block - 1);
  onBlockClicked(block);
}

void OptKeyboardPage::storeBlock() {
  for (int i = 0; i < 12; i++)
    keys_[block_ - 1][i] = hotkeys_[i]->hotKey();
}

void OptKeyboardPage::showBlock() {
  // FUN_0041cb40: block 4 shows the fixed keys in place of the hotkey controls
  const bool fixed = block_ == 4;
  for (int i = 0; i < 12; i++) {
    item(KBD_FIXED[i])->setVisible(fixed);
    hotkeys_[i]->setVisible(!fixed);
    // HKM_SETHOTKEY with the low byte only
    hotkeys_[i]->setHotKey(keys_[block_ - 1][i] & 0xff);
  }
  update();
}

// PageKeyboard::OnBlock1Clicked .. OnBlock4Clicked
void OptKeyboardPage::onBlockClicked(int block) {
  if (!loading_)
    storeBlock();
  loading_ = false;
  block_ = block;
  showBlock();
}

// PageKeyboard::OnResetClicked
void OptKeyboardPage::onResetClicked() {
  if (!clonkMessage(dialog(), res::str(51131), MsgButtons::OKCancel)) // "Reset all controls?"
    return;
  // C4Config::ResetControls
  for (int b = 0; b < 4; b++)
    for (int i = 0; i < 12; i++)
      keys_[b][i] = KBD_DEFAULT[b][i];
  loading_ = true;
  selectBlock(1);
}

// PageKeyboard::OnOK
void OptKeyboardPage::onOK() { onBlockClicked(1); }

void OptKeyboardPage::apply() {
  // the three configurable blocks
  for (int b = 0; b < 3; b++)
    for (int i = 0; i < 12; i++)
      setCfgInt(kbdKey(b + 1, i), keys_[b][i]);
}

// PageKeyboard::OnPaint: ImageList_Draw(icon i) at the top left of the icon statics
void OptKeyboardPage::paint(Canvas &c) {
  OptPage::paint(c);
  const ImageList &icons = controlIcons();
  for (int i = 0; i < 12 && i < icons.count(); i++)
    if (Control *w = item(KBD_ICON[i]))
      icons.draw(c, i, w->pos().x, w->pos().y);
}

// ============================================================================ PageGamepad

namespace {
// per control index (Config.Gamepad.Button[i]): icon static
const int PAD_ICON[12] = {2002, 2008, 2009, 2010, 2011, 2012, 2013, 2014, 2015, 2003, 2006, 2007};
// PageGamepad::OnAssignClicked .. OnAssignClicked_8: button, control index
const int PAD_ASSIGN[][2] = {{2026, 0}, {2030, 1}, {2031, 2}, {2032, 3}, {2033, 5}, {2027, 9}, {2028, 10}, {2029, 11}};
// the directions are always the pad's (up, left, down, right)
const int PAD_FIXED[] = {2147, 2148, 2149, 2150};
constexpr int IDC_PROMPT = 2333;
constexpr int IDC_RESET_CALIBRATION = 2059;
constexpr int ICON_UP = 4, ICON_LEFT = 6, ICON_DOWN = 7, ICON_RIGHT = 8;

std::string buttonKey(int i) { return "Gamepad\\Button" + std::to_string(i + 1); }
} // namespace

OptGamepadPage::OptGamepadPage(Widget *parent) : OptPage(3014, parent), joystick_(std::make_unique<Joystick>()) {
  // FUN_00417320 (ctor): the calibration and the buttons from the config
  Joystick::setCalibration(cfgInt("Gamepad\\MinX", 0), cfgInt("Gamepad\\MaxX", 0), cfgInt("Gamepad\\MinY", 0), cfgInt("Gamepad\\MaxY", 0));
  for (int i = 0; i < 12; i++)
    buttons_[i] = cfgInt(buttonKey(i), -1);
  for (int id : PAD_FIXED)
    item(id)->setText(res::str(50260)); // "Joy pad"
  for (const auto &a : PAD_ASSIGN) {
    const int button_id = a[0], ctrl = a[1];
    button(button_id)->onClick = [this, ctrl, button_id] { assign(ctrl, button_id); };
  }
  // PageGamepad::OnResetcalibrationClicked
  button(IDC_RESET_CALIBRATION)->onClick = [] { Joystick::setCalibration(0, 0, 0, 0); };
  // FUN_00417980: a thread polls the game pad every 300 ms and posts the changes (WM_USER + 3)
  if (!App::offscreen())
    timer_ = App::startTimer(300, [this] { poll(); });
}

OptGamepadPage::~OptGamepadPage() {
  if (timer_)
    App::stopTimer(timer_);
  if (wait_timer_)
    App::stopTimer(wait_timer_);
}

void OptGamepadPage::poll() {
  unsigned pos = 0, buttons = 0;
  if (!joystick_->getGamepad(pos, buttons))
    return;
  if (pos != last_pos_ || buttons != last_buttons_) {
    last_pos_ = pos;
    last_buttons_ = buttons;
    onJoystick(pos, buttons);
  }
}

// PageGamepad::OnUserMsg3
void OptGamepadPage::onJoystick(unsigned pos, unsigned buttons) {
  for (int b = 0; b < 32; b++)
    for (int i = 0; i < 12; i++)
      if (buttons_[i] - 1 == b)
        setState(i, (buttons >> b) & 1);
  setState(ICON_UP, pos & Joystick::PAD_Up);
  setState(ICON_LEFT, pos & Joystick::PAD_Left);
  setState(ICON_DOWN, pos & Joystick::PAD_Down);
  setState(ICON_RIGHT, pos & Joystick::PAD_Right);
}

void OptGamepadPage::setState(int ctrl, bool on) {
  if (state_[ctrl] == (int)on)
    return;
  state_[ctrl] = on;
  update();
}

// PageGamepad::OnAssignClicked (FUN_00417bf0): waits for a game pad button
void OptGamepadPage::assign(int ctrl, int button_id) {
  if (assigning_ >= 0)
    return;
  unsigned pos = 0, buttons = 0;
  if (!joystick_->getGamepad(pos, buttons))
    return; // no game pad: nothing happens
  assigning_ = ctrl;
  assign_button_ = button_id;
  item(IDC_PROMPT)->setText(res::str(50279)); // "Please press game pad button."
  button(button_id)->setPressed(true);         // BM_SETSTATE
  wait_timer_ = App::startTimer(20, [this] {
    unsigned p = 0, b = 0;
    const bool ok = joystick_->getGamepad(p, b);
    if (ok && b == 0)
      return;
    if (ok)
      buttons_[assigning_] = Joystick::firstSetBit(b) + 1;
    button(assign_button_)->setPressed(false);
    item(IDC_PROMPT)->setText(res::str(50127));
    assigning_ = -1;
    App::stopTimer(wait_timer_);
    wait_timer_ = 0;
  });
}

// FUN_00417380
void OptGamepadPage::apply() {
  int min_x, max_x, min_y, max_y;
  Joystick::getCalibration(min_x, max_x, min_y, max_y);
  setCfgInt("Gamepad\\MinX", min_x);
  setCfgInt("Gamepad\\MaxX", max_x);
  setCfgInt("Gamepad\\MinY", min_y);
  setCfgInt("Gamepad\\MaxY", max_y);
  for (int i = 0; i < 12; i++)
    setCfgInt(buttonKey(i), buttons_[i]);
}

// PageGamepad::OnPaint: icon i (+12 while active) at the top left of the icon statics
void OptGamepadPage::paint(Canvas &c) {
  OptPage::paint(c);
  const ImageList &icons = controlIcons();
  for (int i = 0; i < 12; i++) {
    const int index = state_[i] * 12 + i;
    if (Control *w = item(PAD_ICON[i]); w && index < icons.count())
      icons.draw(c, index, w->pos().x, w->pos().y);
  }
}

// ============================================================================ PageNetwork

namespace {
enum {
  IDC_ACTIVE = 2075,
  IDC_LOCAL = 2314,
  IDC_NAME_LABEL = 2315,
  IDC_NAME = 2144,
  IDC_HOST = 2305,
  IDC_ADDRESS = 2306,
  IDC_HOSTS = 2197,
  IDC_NEW = 2056,
  IDC_DELETE = 2040,
  IDC_EDIT = 2041,
  IDC_IPCONFIG = 2052,
  IDC_SERVER = 2348,
  IDC_SERVER_ADDRESS = 2153,
};
// FUN_0041f9d0: all but the Active check box and IP configuration
const int NETWORK_CONTROLS[] = {IDC_LOCAL, IDC_NAME_LABEL, IDC_ADDRESS, IDC_NAME,   IDC_HOST,          IDC_HOSTS,
                                IDC_NEW,   IDC_DELETE,     IDC_EDIT,    IDC_SERVER, IDC_SERVER_ADDRESS};
// removed from the local name (FUN_0042b5e0 with 0x47d090), Latin-1 '\xa7' as UTF-8
const char *const FORBIDDEN_NAME_CHARS[] = {"!", "\"", "\xc2\xa7", "%", "&", "/", "=", "?", "+", "*", "#", ":", ";"};
} // namespace

OptNetworkPage::OptNetworkPage(Widget *parent) : OptPage(3018, parent) {
  // FUN_0041f710: "Address: %s" with Network.LocalAddress (the host name while not known)
  std::string address = launcher::cfg("Network\\LocalAddress");
  if (address.empty() || address == "Unknown")
    address = hostName();
  std::string text = res::str(50202);
  if (const size_t p = text.find("%s"); p != std::string::npos)
    text.replace(p, 2, address);
  item(IDC_ADDRESS)->setText(text);

  // FUN_0041f900 (ctor): Active, LocalName (DDV_MaxChars 30), HostList, MasterServerAddress
  setChecked(IDC_ACTIVE, cfgInt("Network\\Active", 0) != 0);
  std::string name = launcher::cfg("Network\\LocalName", "Unknown");
  if (name.empty() || name == "Unknown")
    name = upper(hostName()); // the computer name
  Edit *name_edit = item<Edit>(IDC_NAME);
  name_edit->setLimitText(30);
  name_edit->setText(name);
  item(IDC_SERVER_ADDRESS)->setText(launcher::cfg("Network\\MasterServerAddress", "www.clonk.de"));

  // FUN_00402790: the host list, ';' separated, blanks trimmed, empty entries left out
  ListBox *hosts = item<ListBox>(IDC_HOSTS);
  for (std::string h : launcher::splitList(launcher::cfg("Network\\HostList"))) {
    const size_t a = h.find_first_not_of(" \t"), b = h.find_last_not_of(" \t");
    h = a == std::string::npos ? std::string() : h.substr(a, b - a + 1);
    if (!h.empty())
      hosts->addString(h);
  }

  button(IDC_ACTIVE)->onClick = [this] { enableControls(checked(IDC_ACTIVE)); };
  button(IDC_NEW)->onClick = [this] { onNew(); };
  button(IDC_EDIT)->onClick = [this] { onEdit(); };
  button(IDC_DELETE)->onClick = [this] { onDelete(); };
  hosts->onCommand = [this](Control *, int code) {
    if (code == LBN_DBLCLK)
      onEdit();
  };
  // PageNetwork::OnIpConfigClicked runs winipcfg.exe: the network settings
  button(IDC_IPCONFIG)->onClick = [] {
#ifdef _WIN32
    runTool({"control.exe"}, {"ncpa.cpl"});
#else
    runTool({"nm-connection-editor"});
#endif
  };
  // PageNetwork::OnInitDialog
  enableControls(checked(IDC_ACTIVE));
}

void OptNetworkPage::enableControls(bool enable) {
  for (int id : NETWORK_CONTROLS)
    if (Control *c = item(id))
      c->setEnabled(enable);
}

// PageNetwork::OnNewClicked
void OptNetworkPage::onNew() {
  std::string address;
  if (clonkPrompt(dialog(), res::str(51113), address)) // "New host address:"
    item<ListBox>(IDC_HOSTS)->addString(address);
}

// PageNetwork::OnEditClicked, LBN_DBLCLK
void OptNetworkPage::onEdit() {
  ListBox *hosts = item<ListBox>(IDC_HOSTS);
  const int row = hosts->curSel();
  if (row < 0)
    return;
  std::string address = hosts->itemText(row);
  if (clonkPrompt(dialog(), res::str(51103), address)) { // "Edit host address:"
    hosts->deleteString(row);
    hosts->insertString(row, address);
  }
}

// PageNetwork::OnDeleteClicked
void OptNetworkPage::onDelete() {
  ListBox *hosts = item<ListBox>(IDC_HOSTS);
  if (hosts->curSel() >= 0)
    hosts->deleteString(hosts->curSel());
}

// FUN_0041f870
void OptNetworkPage::apply() {
  setCfgInt("Network\\Active", checked(IDC_ACTIVE));
  std::string name = item(IDC_NAME)->text();
  for (const char *f : FORBIDDEN_NAME_CHARS)
    for (size_t p; (p = name.find(f)) != std::string::npos;)
      name.erase(p, strlen(f));
  launcher::setCfg("Network\\LocalName", name);
  // FUN_00402830: "a; b; c"
  ListBox *hosts = item<ListBox>(IDC_HOSTS);
  std::string list;
  for (int i = 0; i < hosts->count(); i++)
    list += (i ? "; " : "") + hosts->itemText(i);
  launcher::setCfg("Network\\HostList", list);
  launcher::setCfg("Network\\MasterServerAddress", item(IDC_SERVER_ADDRESS)->text());
}

// ============================================================================ PageEditor

namespace {
struct EditorRow {
  int edit, browse, label;
  const char *key, *def; // Explorer.Editor*
};
const EditorRow EDITOR_ROWS[] = {
    {2129, 2047, 2358, "Explorer\\EditorText", "Notepad.exe"},   {2126, 2044, 2340, "Explorer\\EditorRichText", "Wordpad.exe"},
    {2127, 2045, 2343, "Explorer\\EditorScript", "Notepad.exe"}, {2124, 2042, 2268, "Explorer\\EditorBitmap", "MSPaint.exe"},
    {2128, 2046, 2354, "Explorer\\EditorSound", "MPlayer.exe"},  {2125, 2043, 2325, "Explorer\\EditorMusic", "MPlayer.exe"},
    {2130, 2048, 2378, "Explorer\\EditorZip", "WinZip32.exe"},
};
constexpr int IDC_USESHELL = 2102;
} // namespace

OptEditorPage::OptEditorPage(Widget *parent) : OptPage(3011, parent) {
  // FUN_00410630 (ctor)
  for (const auto &r : EDITOR_ROWS) {
    item(r.edit)->setText(launcher::cfg(r.key, r.def));
    // PageEditor::OnBrowseClicked
    button(r.browse)->onClick = [this, edit = r.edit] {
      std::string file = item(edit)->text();
      if (openFileDialog(dialog(), res::str(50701), file))
        item(edit)->setText(file);
    };
  }
  setChecked(IDC_USESHELL, cfgInt("Explorer\\EditorUseShell", 1) != 0);
  // PageEditor::OnUseshellClicked
  button(IDC_USESHELL)->onClick = [this] { enableEditors(!checked(IDC_USESHELL)); };
  enableEditors(!checked(IDC_USESHELL));
}

// FUN_00410b40
void OptEditorPage::enableEditors(bool enable) {
  for (const auto &r : EDITOR_ROWS)
    for (int id : {r.edit, r.browse, r.label})
      item(id)->setEnabled(enable);
}

// FUN_00410530
void OptEditorPage::apply() {
  for (const auto &r : EDITOR_ROWS)
    launcher::setCfg(r.key, item(r.edit)->text());
  setCfgInt("Explorer\\EditorUseShell", checked(IDC_USESHELL));
}

// ============================================================================ PageDeveloper

namespace {
const std::pair<int, const char *> DEVELOPER_CHECKS[] = {
    {2079, "General\\DebugMode"},             // "Enable debug mode"
    {2103, "Graphics\\VerboseObjectLoading"}, // "Show object definition overload"
    {2096, "Developer\\SendDefReload"},       // "Send runtime object updates to engine"
    {2076, "Developer\\AutoEditScan"},        // "Background update edited objects"
};
}

OptDeveloperPage::OptDeveloperPage(Widget *parent) : OptPage(3010, parent) {
  // FUN_00420460 (ctor)
  for (const auto &c : DEVELOPER_CHECKS)
    setChecked(c.first, cfgInt(c.second, 0) != 0);
}

// FUN_004204b0
void OptDeveloperPage::apply() {
  for (const auto &c : DEVELOPER_CHECKS)
    setCfgInt(c.second, checked(c.first));
}

// ============================================================================ LicenseDlg

bool showLicense(Window *owner) {
  // LicenseDlg::OnInitDialog
  ClonkDialog dlg(3006, owner);
  dlg.setTitle(res::str(50514)); // "Developer Mode License Agreement"
  dlg.button(IDOK)->setText(res::str(50000));     // "Accept"
  dlg.button(IDCANCEL)->setText(res::str(50006)); // "Cancel"
  // TEXT resource 6005 (German) or 6006 (any other language)
  std::string text = res::text(sameText(launcher::language(), "DE") ? 6005 : 6006);
  dlg.item(2157)->setText(text);
  dlg.onOk = [&dlg] { dlg.endModal(IDOK); };
  dlg.onCancel = [&dlg] { dlg.endModal(IDCANCEL); };
  return dlg.exec() == IDOK;
}
