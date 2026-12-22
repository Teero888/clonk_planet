/* The rich edit control (RICHEDIT / RichEdit20A of Windows XP's riched20), read only: shows a
   RichDocument with word wrap, mixed fonts, alignment and indents; selection with the mouse and
   the keyboard, copy, and the vertical scroll bar (pixel scrolling, shown while needed).

   Fonts come from a resolver by face name, so documents may name any face; the app maps the
   faces it has (and falls back for the rest). Sizes are points like in RTF (at 96 dpi). */

#pragma once

#include "Control.h"
#include "Edit.h"
#include "Rtf.h"

#include <functional>
#include <map>
#include <tuple>

namespace ui {

class RichEdit : public Control {
public:
  // face, LOGFONT height, weight, italic, underline, strikeout
  using FontResolver = std::function<std::shared_ptr<Font>(const std::string &face, int height, int weight, bool italic,
                                                           bool underline, bool strike)>;
  static void setFontResolver(FontResolver resolver);

  RichEdit(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
           uint32_t exstyle = WS_EX_CLIENTEDGE);

  // The format of plain text and of RTF before any formatting (EM_SETCHARFORMAT SCF_DEFAULT)
  void setDefaultFormat(const CharFormat &format);
  const CharFormat &defaultFormat() const { return default_format_; }

  void setDocument(RichDocument doc);
  const RichDocument &document() const { return doc_; }
  // EM_STREAMIN with SF_RTF (plain text if it is no RTF)
  void setRtf(const std::string &rtf);
  // WM_SETTEXT: plain text in the default format
  void setText(const std::string &text) override;
  // EM_SETCHARFORMAT(SCF_ALL, CFM_FACE)
  void setFaceForAll(const std::string &face);

  // EM_EXSETSEL, positions in flatText() (paragraphs end with one character)
  void setSelection(int start, int end);
  void selectAll();
  int selectionStart() const { return std::min(anchor_, caret_); }
  int selectionEnd() const { return std::max(anchor_, caret_); }
  std::string selectedText() const;
  void copy() const;

  // The first shown pixel row of the document
  int scrollY() const { return scroll_y_; }
  void scrollTo(int y);
  // Height of the laid out document in pixels
  int documentHeight() const;

  void paintClient(Canvas &c, const Rect &client) override;
  void resized() override;
  void scrolled(int bar, int code, int pos) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  bool keyDown(const KeyEvent &e) override;
  unsigned wantedKeys() const override { return WANT_ARROWS; }
  void focusIn() override;
  void focusOut() override;

  // The format rectangle inside the client area (EM_GETRECT)
  Rect formatRect() const;

private:
  struct Piece {
    size_t run = 0;           // in the paragraph
    size_t from = 0, to = 0;  // characters of the run
    int x = 0, width = 0;     // relative to the format rect, before alignment
    const Font *font = nullptr;
    Color color = 0;
    bool tab = false;
  };
  struct Line {
    int para = 0;
    int top = 0, height = 0, ascent = 0; // document pixels
    int x = 0;                           // alignment offset
    int start = 0, end = 0;              // flat positions, end excludes the line break
    int width = 0;                       // without trailing spaces
    std::vector<Piece> pieces;
  };

  std::shared_ptr<Font> fontFor(const CharFormat &f) const;
  void layout();
  void layoutParagraph(int para, int &y, int &pos);
  void updateScrollBar();
  int positionAt(Point client) const;   // flat position nearest to a client point
  Point pointOf(int pos) const;         // client point of a position (top of its line)
  int lineOf(int pos) const;
  void setCaret(int pos, bool extend);
  void ensureVisible(int pos);
  int lineScroll() const;

  RichDocument doc_;
  CharFormat default_format_;
  std::u32string flat_;
  std::vector<int> para_start_; // flat position of each paragraph
  std::vector<Line> lines_;
  int doc_height_ = 0;
  int layout_width_ = -1;
  int scroll_y_ = 0;
  int anchor_ = 0, caret_ = 0;
  bool selecting_ = false;
  int wheel_rest_ = 0;
  mutable std::map<std::tuple<std::string, int, bool, bool, bool, bool>, std::shared_ptr<Font>> fonts_;
};

} // namespace ui
