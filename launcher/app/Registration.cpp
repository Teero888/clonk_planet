#include "Registration.h"

#include "ClonkDialog.h"
#include "Edit.h"
#include "Help.h"
#include "Launcher.h"
#include "Res.h"
#include "TextDoc.h"

#include <stdlib.h>

using namespace ui;

namespace registration {

namespace {

// ---------------------------------------------------------------------------------------------
// Security strings of Planet.exe (C4Config fields after the registry values, filled by 0x404cc0).
// They are stored obfuscated in the binary and decoded with the string table decoder (0x404990,
// key at 0x4791bc); 0x404a20 skips the 0xA3 marker. Stored here exactly as in the binary.

const char OBF_KEY[] = "_D.lp/8f3_ 3 ] =h16%2"; // 0x4791bc

// port of DecodeResStr (0x404990)
std::string decode(const std::string &in) {
  std::string s = in;
  int ki = 0, skip = 0;
  const int key_len = sizeof(OBF_KEY) - 1;
  for (int i = 0; i < (int)s.size(); ++i) {
    const int c = static_cast<signed char>(s[i]);
    if (c == '\\') {
      skip = 2;
    } else if (skip == 0) {
      int v = c;
      if (v == -8) // 0xf8 stands for a backslash
        v = s[i] = '\\';
      if (v > 0x2f && v < 0x7b) {
        int k = OBF_KEY[ki];
        k = k < 0x30 ? 0x30 : (k > 0x7a ? 0x7a : k);
        int d = v - k + 0x30;
        if (d < 0x30)
          d = v - k + 0x7b;
        s[i] = static_cast<char>(d);
        if (++ki >= key_len)
          ki = 0;
      }
    }
    if (skip)
      --skip;
  }
  return !s.empty() && s[0] == '\xa3' ? s.substr(1) : s; // 0x404a20 returns the string after the marker
}

std::string secKey() { return decode("\xa3-a..Hndl.-dnP./mOsom]q3Zojfg"); }            // +0x8dd4 (0x479290)
std::string secKeyOld() { return decode("\xa3" "18ndiezLqKrlfH"); }                      // +0x91d5 (0x479280)
std::string masterValueName() { return decode("\xa3" "1useZrLPyIlrpGrP\xf8" "ek"); }    // +0x99d7 (0x479258)
std::string masterValue() { return decode("\xa3gF7pv1?h;b"); }                            // +0x9dd8 (0x47924c)
std::string masterNames() {                                                               // +0xa1d9 (0x47921c)
  return decode("\xa3" "1ute]e0 xhRdhrhMn_l0s YMwhZiitW>6egWQls 1fyiiR");
}
std::string blockedNames() {                                                              // +0xa5da (0x4791e8)
  return decode("\xa3" "6yd HdlnqMEmhs pl1[lAMcH hu]^pC8dKif MKkrsYgx JE7");
}
std::string forbiddenChars() { return decode("\xa3!\xa7$%&/()lS{[N}#*+"); }              // +0xa9db (0x4791d4)

// ---------------------------------------------------------------------------------------------

// 0x403dc0: sum of char * index (signed chars as in the original)
int nameChecksum(const std::string &name) {
  int sum = 0;
  for (int i = 0; i < (int)name.size(); ++i)
    sum += static_cast<signed char>(name[i]) * i;
  return sum;
}

// the common tail of 0x403df0 / 0x403cc0: xor with the key, reduce to digits
std::string finishCode(unsigned char buf[10], const std::string &key, char zero_replacement) {
  for (int i = 0; i < 10; ++i)
    buf[i] ^= static_cast<unsigned char>(key[i % key.size()]);
  std::string out(10, '0');
  for (int i = 0; i < 10; ++i)
    out[i] = static_cast<char>(std::abs(static_cast<int>(static_cast<signed char>(buf[i]))) % 10 + '0');
  if (out[0] == '0')
    out[0] = zero_replacement;
  return out;
}

// 0x403df0
std::string code(const std::string &name, const std::string &key) {
  if (name.empty() || key.empty())
    return {};
  unsigned char buf[10];
  // buf[9..0] = name[(k + 5) % len]
  for (int k = 0; k < 10; ++k)
    buf[9 - k] = static_cast<unsigned char>(name[(k + 5) % name.size()]);
  unsigned char b = static_cast<unsigned char>(nameChecksum(name));
  for (int i = 0; i < 10; ++i) {
    buf[i] ^= b;
    b = static_cast<unsigned char>(b + 0x2c);
  }
  return finishCode(buf, key, '3');
}

// 0x403cc0 (code of the previous version)
std::string codeOld(const std::string &name, const std::string &key) {
  if (name.empty() || key.empty())
    return {};
  unsigned char sum = 0;
  for (char c : name)
    sum = static_cast<unsigned char>(sum + static_cast<unsigned char>(c));
  unsigned char buf[10];
  for (int k = 0; k < 10; ++k)
    buf[9 - k] = static_cast<unsigned char>(name[k % name.size()]);
  for (int i = 0; i < 10; ++i)
    buf[i] ^= static_cast<unsigned char>(i * '!' + sum);
  return finishCode(buf, key, '5');
}

// C4Config::IsRegistered (0x404e10)
bool isRegisteredImpl(const std::string &name, const std::string &code_in, bool old_version) {
  const std::string key = old_version ? secKeyOld() : secKey();
  if (name.empty() || code_in.empty() || key.empty())
    return false;
  const std::string expected = old_version ? codeOld(name, key) : code(name, key);
  if (code_in != expected)
    return false;
  // the name has to consist of at least two words
  if (name.find(' ') == std::string::npos)
    return false;
  // and must not contain any of the forbidden characters
  for (char c : forbiddenChars())
    if (name.find(c) != std::string::npos)
      return false;
  // blocked names
  for (const std::string &n : splitString(blockedNames(), ';'))
    if (equalsNoCase(name, n))
      return false;
  // names of the authors are only valid with the developer code in the registry
  // (HKCU\Software\RedWolf Design\Clonk 4\Developer\MasterDeveloperCode)
  const std::string master = toAnsi(launcher::cfg("Developer\\" + masterValueName()));
  for (const std::string &n : splitString(masterNames(), ';'))
    if (equalsNoCase(name, n) && master != masterValue())
      return false;
  return true;
}

} // namespace

bool isValid(const std::string &name, const std::string &code_str, bool old_version) {
  return isRegisteredImpl(toAnsi(name), toAnsi(code_str), old_version);
}

bool isRegistered() { return isValid(launcher::cfg("General\\Name"), launcher::cfg("General\\Code")); }

bool runDialog(Window *owner) {
  constexpr int IDC_HELP = 2051, IDC_NAME = 2151, IDC_CODE = 2152;
  // RegistrationDlg::OnInitDialog
  ClonkDialog dlg(3026, owner);
  dlg.setTitle(res::str(50524)); // "Registration"
  for (int id : {1, 2, IDC_HELP, 2329, 2338})
    dlg.item(id)->setText(res::controlText(3026, id));
  // the name of the configuration, no code; DDV_MaxChars 100 and 10
  Edit *name_edit = dlg.item<Edit>(IDC_NAME), *code_edit = dlg.item<Edit>(IDC_CODE);
  name_edit->setLimitText(100);
  code_edit->setLimitText(10);
  name_edit->setText(launcher::cfg("General\\Name"));
  // RegistrationDlg::OnHelpClicked: WinHelp(HELP_CONTEXT, HID_BASE_RESOURCE + 3030)
  dlg.button(IDC_HELP)->onClick = [&dlg] { help::showContext(&dlg, 0x20bd6); };
  if (dlg.exec() != IDOK)
    return false;

  // FUN_00426f40
  const std::string name = name_edit->text(), code = code_edit->text();
  if (code.empty())
    return false;
  bool registered = false;
  if (isValid(name, code)) {
    launcher::setCfg("General\\Name", name);
    launcher::setCfg("General\\Code", code);
    registered = true;
    clonkMessage(owner, res::str(50288)); // "Thank you for your registration."
  } else {
    // valid for an older version, or invalid
    clonkMessage(owner, res::str(isValid(name, code, true) ? 51132 : 50252));
  }
  launcher::saveConfig();
  return registered;
}

} // namespace registration
