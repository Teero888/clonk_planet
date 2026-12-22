/* The edit control of user32 (class "Edit"): single line with horizontal scrolling by a third of
   the width, or multi line with word wrap and a vertical scroll bar. Text is UTF-8 outside and
   code points inside; the clipboard, undo of the last change, the text limit, ES_NUMBER,
   ES_PASSWORD and ES_READONLY behave like the original's controls. */

#pragma once

#include "Control.h"

namespace ui {

// Edit styles
enum : uint32_t {
  ES_LEFT = 0x0,
  ES_CENTER = 0x1,
  ES_RIGHT = 0x2,
  ES_MULTILINE = 0x4,
  ES_UPPERCASE = 0x8,
  ES_LOWERCASE = 0x10,
  ES_PASSWORD = 0x20,
  ES_AUTOVSCROLL = 0x40,
  ES_AUTOHSCROLL = 0x80,
  ES_NOHIDESEL = 0x100,
  ES_OEMCONVERT = 0x400,
  ES_READONLY = 0x800,
  ES_WANTRETURN = 0x1000,
  ES_NUMBER = 0x2000,
};

// Notifications (WM_COMMAND codes)
enum : int {
  EN_SETFOCUS = 0x100,
  EN_KILLFOCUS = 0x200,
  EN_CHANGE = 0x300,
  EN_UPDATE = 0x400,
  EN_MAXTEXT = 0x501,
  EN_HSCROLL = 0x601,
  EN_VSCROLL = 0x602,
};

class Edit : public Control {
public:
  Edit(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, uint32_t exstyle = WS_EX_CLIENTEDGE);
  ~Edit() override;

  void setText(const std::string &text) override;
  void setStyle(uint32_t style) override;
  bool multiLine() const { return style() & ES_MULTILINE; }
  bool readOnly() const { return style() & ES_READONLY; }
  void setReadOnly(bool on);

  // EM_SETSEL in characters (code points); -1 for the end
  void setSelection(int start, int end);
  void selectAll() { setSelection(0, -1); }
  int selectionStart() const { return std::min(sel_start_, sel_end_); }
  int selectionEnd() const { return std::max(sel_start_, sel_end_); }
  // EM_REPLACESEL
  void replaceSelection(const std::string &text, bool can_undo = true);
  // EM_LIMITTEXT, 0 for no limit
  void setLimitText(int chars) { limit_ = chars; }
  int limitText() const { return limit_; }
  bool modified() const { return modified_; }
  void setModified(bool on) { modified_ = on; }
  // EM_SETPASSWORDCHAR
  void setPasswordChar(uint32_t c) { password_char_ = c, update(); }
  // EM_SETMARGINS
  void setMargins(int left, int right);
  void undo();
  void cut();
  void copy() const;
  void paste();
  void clearSelection();

  // Multi line: EM_LINESCROLL / the first visible line
  int firstVisibleLine() const { return top_line_; }
  void scrollToLine(int line);
  int lineCount() const;

  // Called with every key before the control handles it; true eats the key (a subclassed edit)
  std::function<bool(const KeyEvent &)> keyFilter;
  std::function<void()> onFocusLost;

  void paintClient(Canvas &c, const Rect &client) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override;
  void focusIn() override;
  void focusOut() override;
  void resized() override;
  void scrolled(int bar, int code, int pos) override;
  Cursor cursor() const override { return Cursor::IBeam; }

private:
  struct Line {
    int start, length; // characters, without the line break
    int width;
  };
  Rect formatRect() const; // client coordinates
  int lineHeight() const;
  uint32_t shown(uint32_t c) const; // the character drawn (password)
  int charWidth(uint32_t c) const;
  int widthOf(int start, int end) const; // pixels of text[start, end) on one line
  void wrap();
  int lineOf(int pos) const;
  Point posFromChar(int pos) const; // client coordinates of the caret before pos
  int charFromPos(Point p) const;
  void scrollCaret();
  void updateScrollBars();
  void setCaret(int pos, bool extend);
  void insert(const std::u32string &s);
  bool acceptChar(uint32_t c) const;
  void changed();
  int wordLeft(int pos) const;
  int wordRight(int pos) const;
  void blink();

  std::u32string text_;
  std::vector<Line> lines_;
  int sel_start_ = 0, sel_end_ = 0; // anchor and caret
  int limit_ = 0;
  int left_margin_ = -1, right_margin_ = -1; // -1: from the font
  int x_offset_ = 0;  // single line: first shown character; multi line: pixels
  int top_line_ = 0;
  bool modified_ = false;
  uint32_t password_char_ = '*';
  std::u32string undo_text_;
  int undo_sel_ = 0;
  bool can_undo_ = false;
  bool selecting_ = false;
  bool caret_on_ = true;
  int blink_timer_ = 0;
  int wheel_rest_ = 0;
};

// The text of a dialog item from its control (GetDlgItemText) as code points, for counting
std::u32string toUtf32(std::string_view utf8);
std::string toUtf8(const std::u32string &s);

} // namespace ui
