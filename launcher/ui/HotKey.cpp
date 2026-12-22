#include "HotKey.h"
#include "Theme.h"

#include "Canvas.h"
#include "Edit.h"
#include "Window.h"

#include <StdKey.h>

namespace ui {

HotKey::HotKey(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) { setCursor(Cursor::IBeam); }

void HotKey::setHotKey(int vk, bool extended) {
  vk_ = vk;
  extended_ = extended;
  update();
}

std::string HotKey::keyName(int vk, bool ext) {
  if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z'))
    return std::string(1, (char)vk);
  if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD0 + 9)
    return "Num " + std::to_string(vk - VK_NUMPAD0);
  if (vk >= VK_F1 && vk < VK_F1 + 24)
    return "F" + std::to_string(vk - VK_F1 + 1);
  if (vk >= VK_OEM_1 && vk <= VK_OEM_102 && !App::offscreen())
    if (const char *label = VirtualKeyLabel(vk)) {
      std::string name = label;
      // capital umlauts and accented letters
      if (name.size() == 2 && name[0] == '\xC3' && (unsigned char)name[1] >= 0xA0 && name[1] != '\xB7' && name[1] != '\xBF')
        name[1] = (char)(name[1] - 0x20);
      return name;
    }
  switch (vk) {
  case VK_BACK: return "Backspace";
  case VK_TAB: return "Tab";
  case 0x0C: return "Num 5"; // VK_CLEAR
  case VK_RETURN: return ext ? "Num Enter" : "Enter";
  case VK_SHIFT: return "Shift";
  case VK_CONTROL: return ext ? "Right Ctrl" : "Ctrl";
  case VK_MENU: return ext ? "Right Alt" : "Alt";
  case VK_PAUSE: return "Pause";
  case VK_CAPITAL: return "Caps Lock";
  case VK_ESCAPE: return "Esc";
  case VK_SPACE: return "Space";
  // the navigation keys without the extended flag are the keypad's
  case VK_PRIOR: return ext ? "Page Up" : "Num 9";
  case VK_NEXT: return ext ? "Page Down" : "Num 3";
  case VK_END: return ext ? "End" : "Num 1";
  case VK_HOME: return ext ? "Home" : "Num 7";
  case VK_LEFT: return ext ? "Left" : "Num 4";
  case VK_UP: return ext ? "Up" : "Num 8";
  case VK_RIGHT: return ext ? "Right" : "Num 6";
  case VK_DOWN: return ext ? "Down" : "Num 2";
  case VK_SNAPSHOT: return "Prnt Scrn";
  case VK_INSERT: return ext ? "Insert" : "Num 0";
  case VK_DELETE: return ext ? "Delete" : "Num Del";
  case VK_MULTIPLY: return "Num *";
  case VK_ADD: return "Num +";
  case VK_SUBTRACT: return "Num -";
  case VK_DECIMAL: return "Num Del";
  case VK_DIVIDE: return ext ? "Num /" : "/";
  case VK_NUMLOCK: return ext ? "Num Lock" : "Pause";
  case VK_SCROLL: return "Scroll Lock";
  case VK_OEM_1: return ";";
  case VK_OEM_PLUS: return "=";
  case VK_OEM_COMMA: return ",";
  case VK_OEM_MINUS: return "-";
  case VK_OEM_PERIOD: return ".";
  case 0xBF: return "/";  // VK_OEM_2
  case 0xC0: return "`";  // VK_OEM_3
  case 0xDB: return "[";  // VK_OEM_4
  case 0xDC: return "\\"; // VK_OEM_5
  case 0xDD: return "]";  // VK_OEM_6
  case 0xDE: return "'";  // VK_OEM_7
  case 0xE2: return "\\"; // VK_OEM_102
  default: return {};
  }
}

void HotKey::paintClient(Canvas &c, const Rect &client) {
  const bool enabled = isEnabled();
  if (themed() && !enabled)
    themeMarble(c, client);
  else
    erase(c, client, sysColor(enabled ? COLOR_WINDOW : COLOR_BTNFACE));
  const std::string name = vk_ ? keyName(vk_, extended_) : std::string("None");
  // SM_CXBORDER, SM_CYBORDER from the client's corner
  c.text(font(), 1, 1, name, sysColor(enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
  if (hasFocus() && caret_on_) {
    const int x = 1 + font().textWidth(name);
    c.fill(Rect(x, 1, x + 1, 1 + font().height()), sysColor(COLOR_WINDOWTEXT));
  }
}

bool HotKey::keyDown(const KeyEvent &e) {
  switch (e.key) {
  case VK_TAB:
  case VK_RETURN:
  case VK_SPACE:
  case VK_ESCAPE:
    return false;
  case VK_SHIFT:
  case VK_CONTROL:
  case VK_MENU:
  case VK_LSHIFT:
  case VK_RSHIFT:
  case VK_LCONTROL:
  case VK_RCONTROL:
  case VK_LMENU:
  case VK_RMENU:
  case VK_LWIN:
  case VK_RWIN:
    return true;
  case VK_BACK:
    setHotKey(0);
    notify(EN_CHANGE);
    return true;
  case 0: return true;
  default: break;
  }
  setHotKey(e.key, (e.scancode & 0x100) != 0);
  notify(EN_CHANGE);
  return true;
}

void HotKey::mouseDown(const MouseEvent &e) {
  if (e.button == MouseButton::Left)
    setFocus();
}

void HotKey::focusIn() {
  caret_on_ = true;
  setHotKey(vk_, extended_);
  if (!caret_timer_ && !App::offscreen())
    caret_timer_ = App::startTimer(530, [this] { // GetCaretBlinkTime
      caret_on_ = !caret_on_;
      update();
    });
  update();
}

void HotKey::focusOut() {
  if (caret_timer_)
    App::stopTimer(caret_timer_);
  caret_timer_ = 0;
  caret_on_ = false;
  update();
}

} // namespace ui
