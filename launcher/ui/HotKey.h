/* The hotkey control of comctl32 (class "msctls_hotkey32"): shows the name of the key pressed in
   it ("None" without one) on the window color, the text and the caret one pixel inside the
   border (Wine's HOTKEY_DrawHotKey). The keys it does not take (Tab, Enter, Space, Escape) go to
   the dialog; Backspace clears it. Modifiers are left out, as with HKM_SETRULES(0xfe, 0). */

#pragma once

#include "Control.h"

namespace ui {

class HotKey : public Control {
public:
  HotKey(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP, uint32_t exstyle = WS_EX_CLIENTEDGE);

  // HKM_SETHOTKEY / HKM_GETHOTKEY: the virtual key; extended: the key's extended flag (scan
  // code 0x100), which names the navigation keys apart from the keypad's
  void setHotKey(int vk, bool extended = true);
  int hotKey() const { return vk_; }

  // GetKeyNameText of a virtual key (offscreen: US layout), empty for an unknown key
  static std::string keyName(int vk, bool extended);

  void paintClient(Canvas &c, const Rect &client) override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t) override { return true; }
  unsigned wantedKeys() const override { return WANT_ARROWS | WANT_CHARS; }
  void mouseDown(const MouseEvent &e) override;
  void focusIn() override;
  void focusOut() override;

private:
  int vk_ = 0;
  bool extended_ = true;
  int caret_timer_ = 0;
  bool caret_on_ = false;
};

} // namespace ui
