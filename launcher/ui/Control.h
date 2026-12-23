/* Win32 controls: a window style decides the border and the look, like user32 and comctl32
   (version 5, no visual styles: the original has no manifest) draw them. Dialogs are built from the
   original templates (see Dialog.h), so the style bits of the templates apply as they are. */

#pragma once

#include "Font.h"
#include "Widget.h"

#include <functional>
#include <memory>
#include <string>

namespace ui {

class ScrollBar;
struct ScrollInfo;

// Window styles
enum : uint32_t {
  WS_OVERLAPPED = 0,
  WS_TABSTOP = 0x00010000,
  WS_GROUP = 0x00020000,
  WS_THICKFRAME = 0x00040000,
  WS_SYSMENU = 0x00080000,
  WS_HSCROLL = 0x00100000,
  WS_VSCROLL = 0x00200000,
  WS_DLGFRAME = 0x00400000,
  WS_BORDER = 0x00800000,
  WS_CAPTION = 0x00C00000,
  WS_DISABLED = 0x08000000,
  WS_VISIBLE = 0x10000000,
  WS_CHILD = 0x40000000,
  WS_POPUP = 0x80000000,
};

enum : uint32_t {
  WS_EX_DLGMODALFRAME = 0x00000001,
  WS_EX_TRANSPARENT = 0x00000020,
  WS_EX_ACCEPTFILES = 0x00000010,
  WS_EX_WINDOWEDGE = 0x00000100,
  WS_EX_CLIENTEDGE = 0x00000200,
  WS_EX_STATICEDGE = 0x00020000,
};

// Static styles
enum : uint32_t {
  SS_LEFT = 0x0,
  SS_CENTER = 0x1,
  SS_RIGHT = 0x2,
  SS_ICON = 0x3,
  SS_BLACKRECT = 0x4,
  SS_GRAYRECT = 0x5,
  SS_WHITERECT = 0x6,
  SS_BLACKFRAME = 0x7,
  SS_GRAYFRAME = 0x8,
  SS_WHITEFRAME = 0x9,
  SS_SIMPLE = 0xB,
  SS_LEFTNOWORDWRAP = 0xC,
  SS_OWNERDRAW = 0xD,
  SS_BITMAP = 0xE,
  SS_ETCHEDHORZ = 0x10,
  SS_ETCHEDVERT = 0x11,
  SS_ETCHEDFRAME = 0x12,
  SS_TYPEMASK = 0x1F,
  SS_NOPREFIX = 0x80,
  SS_NOTIFY = 0x100,
  SS_CENTERIMAGE = 0x200,
  SS_RIGHTJUST = 0x400,
  SS_SUNKEN = 0x1000,
  SS_ENDELLIPSIS = 0x4000,
  SS_PATHELLIPSIS = 0x8000,
  SS_WORDELLIPSIS = 0xC000,
};

// Button styles
enum : uint32_t {
  BS_PUSHBUTTON = 0x0,
  BS_DEFPUSHBUTTON = 0x1,
  BS_CHECKBOX = 0x2,
  BS_AUTOCHECKBOX = 0x3,
  BS_RADIOBUTTON = 0x4,
  BS_3STATE = 0x5,
  BS_AUTO3STATE = 0x6,
  BS_GROUPBOX = 0x7,
  BS_USERBUTTON = 0x8,
  BS_AUTORADIOBUTTON = 0x9,
  BS_OWNERDRAW = 0xB,
  BS_TYPEMASK = 0xF,
  BS_LEFTTEXT = 0x20,
  BS_ICON = 0x40,
  BS_BITMAP = 0x80,
  BS_LEFT = 0x100,
  BS_RIGHT = 0x200,
  BS_CENTER = 0x300,
  BS_TOP = 0x400,
  BS_BOTTOM = 0x800,
  BS_VCENTER = 0xC00,
  BS_PUSHLIKE = 0x1000,
  BS_MULTILINE = 0x2000,
  BS_NOTIFY = 0x4000,
  BS_FLAT = 0x8000,
};

// The base of all controls: style bits, text, font, the non-client border and the colors a
// parent sets in reply to WM_CTLCOLOR*.
class Control : public Widget {
public:
  Control(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE, uint32_t exstyle = 0);

  uint32_t style() const { return style_; }
  uint32_t exStyle() const { return exstyle_; }
  virtual void setStyle(uint32_t style);
  void setExStyle(uint32_t exstyle);
  bool hasStyle(uint32_t bits) const { return (style_ & bits) == bits; }

  const std::string &text() const { return text_; }
  virtual void setText(const std::string &text);
  uint32_t mnemonic() const override;

  // The font (WM_SETFONT); without one the parent's, then the default GUI font
  void setFont(std::shared_ptr<Font> font);
  const Font &font() const;
  std::shared_ptr<Font> toolTipFont() const override { return font_; }
  std::shared_ptr<Font> fontPtr() const;
  static void setDefaultFont(std::shared_ptr<Font> font);
  static std::shared_ptr<Font> defaultFont();

  // WM_CTLCOLOR*: the brush the control erases with and the text color. A pattern brush's origin
  // is relative to the control's client area, like a device context of the control.
  void setBrush(const Brush &b) { brush_ = b, has_brush_ = true, update(); }
  void setTransparent() { setBrush(Brush::hollow()); }
  bool hasBrush() const { return has_brush_; }
  bool transparent() const { return has_brush_ && brush_.kind == Brush::Hollow; }
  void setTextColor(Color c) { text_color_ = c, has_text_color_ = true, update(); }
  Color textColor(Color def) const { return has_text_color_ ? text_color_ : def; }
  // Fills r (client coordinates) with the brush, or the color without one
  void erase(Canvas &c, const Rect &r, Color def) const;

  // Width of the border drawn by the style (WS_EX_CLIENTEDGE 2, WS_EX_STATICEDGE 1, WS_BORDER 1)
  int borderWidth() const;
  // The rectangle inside the border and the window scroll bars
  Rect clientRect() const;

  // Window scroll bars of WS_HSCROLL / WS_VSCROLL (bar SB_HORZ or SB_VERT), like SetScrollInfo
  // without SIF_DISABLENOSCROLL: a bar shows while its range is larger than the page and hides
  // otherwise. That changes the client rectangle, and resized() follows like WM_SIZE.
  // disable_no_scroll (SIF_DISABLENOSCROLL): the bar stays and is disabled instead.
  void setScrollInfo(int bar, const ScrollInfo &info, bool disable_no_scroll = false);
  ScrollInfo scrollInfo(int bar) const;
  void setScrollPos(int bar, int pos);
  int scrollPos(int bar) const;
  bool scrollBarShown(int bar) const;
  // WM_HSCROLL / WM_VSCROLL of a window scroll bar
  virtual void scrolled(int /*bar*/, int /*code*/, int /*pos*/) {}

  void paint(Canvas &c) final;
  // The client area, the canvas clipped to it and translated to its top left
  virtual void paintClient(Canvas &c, const Rect &client);
  // Draws the border; a subclass may draw more (scroll bars)
  virtual void paintNonClient(Canvas &c);

  // Notifications to the dialog (WM_COMMAND): the control id and the code
  std::function<void(Control *, int code)> onCommand;
  void notify(int code);

protected:
  void textChanged();
  void layoutNonClient() override;
  // After setFont: a control whose size depends on its font follows
  virtual void fontChanged() {}

private:
  ScrollBar *bars_[2] = {nullptr, nullptr};
  uint32_t style_, exstyle_;
  std::string text_;
  std::shared_ptr<Font> font_;
  Brush brush_;
  Color text_color_ = 0;
  bool has_brush_ = false, has_text_color_ = false;
};

class Static : public Control {
public:
  Static(Widget *parent, const std::string &text = "", uint32_t style = WS_CHILD | WS_VISIBLE | SS_LEFT, uint32_t exstyle = 0);
  void paintClient(Canvas &c, const Rect &client) override;
  void activateMnemonic() override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  // SS_BITMAP / SS_ICON
  void setImage(const Image &img) { image_ = img, update(); }

  enum { STN_CLICKED = 0, STN_DBLCLK = 1 };

private:
  Image image_;
};

class Button : public Control {
public:
  Button(Widget *parent, const std::string &text = "", uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, uint32_t exstyle = 0);

  uint32_t type() const { return style() & BS_TYPEMASK; }
  // A group box may lie above the controls it frames
  bool mouseTransparent() const override { return type() == BS_GROUPBOX; }
  bool isCheckBox() const;
  bool isRadio() const { return type() == BS_RADIOBUTTON || type() == BS_AUTORADIOBUTTON; }
  bool isPush() const { return type() == BS_PUSHBUTTON || type() == BS_DEFPUSHBUTTON || type() == BS_OWNERDRAW || type() == BS_USERBUTTON; }

  // BST_UNCHECKED 0, BST_CHECKED 1, BST_INDETERMINATE 2
  int checkState() const { return check_; }
  bool isChecked() const { return check_ == 1; }
  void setCheckState(int state);
  void setChecked(bool on) { setCheckState(on ? 1 : 0); }
  // Pressed look (BM_SETSTATE), while the mouse is held on it
  bool isPressed() const { return pressed_; }
  void setPressed(bool on);
  bool isHot() const { return hot_; }

  // The dialog's default button has the black frame (BS_DEFPUSHBUTTON)
  bool isDefault() const { return type() == BS_DEFPUSHBUTTON; }
  void setDefault(bool on);

  // Clicked (BN_CLICKED): after an auto check box or radio button changed
  std::function<void()> onClick;
  // Owner draw (BS_OWNERDRAW): replaces the whole painting
  std::function<void(Canvas &, const Button &)> onDraw;
  // Sound or other action when the mouse presses the button (the skinned class plays a wave)
  std::function<void()> onPress;
  // After a click changed the state, before onClick (the skinned check boxes' and radio buttons'
  // sounds)
  std::function<void()> onFeedback;

  void click();
  void activateMnemonic() override;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseEnter() override;
  void mouseLeave() override;
  void captureLost() override;
  bool keyDown(const KeyEvent &e) override;
  bool keyUp(const KeyEvent &e) override;
  bool charInput(uint32_t cp) override;
  unsigned wantedKeys() const override;
  void focusIn() override;
  void focusOut() override;

  enum { BN_CLICKED = 0, BN_DOUBLECLICKED = 5 };

  // Classic drawing, for skinned subclasses that draw parts of the standard look
  static void drawPushFrame(Canvas &c, Rect r, bool pressed, bool is_default, bool flat);
  static void drawCheckBox(Canvas &c, const Rect &box, int state, bool pressed, bool enabled, bool flat);
  static void drawRadio(Canvas &c, const Rect &box, bool checked, bool pressed, bool enabled, bool flat);
  // Embossed disabled text (DrawState DSS_DISABLED)
  static void drawDisabledText(Canvas &c, const Font &f, std::string_view s, Rect r, unsigned format);

private:
  void paintPush(Canvas &c, const Rect &r);
  void paintCheck(Canvas &c, const Rect &r);
  void paintGroupBox(Canvas &c, const Rect &r);
  Rect textRect(const Rect &client) const; // check boxes: the label's rectangle
  void checkRadioGroup();

  int check_ = 0;
  bool pressed_ = false, hot_ = false, space_down_ = false, mouse_tracking_ = false;
};

} // namespace ui
