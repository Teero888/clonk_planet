#include "RichEdit.h"
#include "Canvas.h"
#include "Font.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {

RichEdit::FontResolver &resolver() {
  static RichEdit::FontResolver r;
  return r;
}

// twips to pixels at 96 dpi
int px(int twips) { return twips >= 0 ? (twips * 96 + 720) / 1440 : -((-twips * 96 + 720) / 1440); }

// default tab stops every half inch
constexpr int DEFAULT_TAB = 48;
constexpr int WHEEL_LINES = 3;

std::string utf8(const std::u32string &s, size_t from, size_t to) {
  std::string out;
  for (size_t i = from; i < to && i < s.size(); ++i) {
    const uint32_t c = s[i];
    if (c < 0x80)
      out += (char)c;
    else if (c < 0x800) {
      out += (char)(0xC0 | (c >> 6));
      out += (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += (char)(0xE0 | (c >> 12));
      out += (char)(0x80 | ((c >> 6) & 0x3F));
      out += (char)(0x80 | (c & 0x3F));
    } else {
      out += (char)(0xF0 | (c >> 18));
      out += (char)(0x80 | ((c >> 12) & 0x3F));
      out += (char)(0x80 | ((c >> 6) & 0x3F));
      out += (char)(0x80 | (c & 0x3F));
    }
  }
  return out;
}

bool isWordChar(char32_t c) { return c > ' ' && c != '\r' && c != '\v' && c != '\t'; }

} // namespace

void RichEdit::setFontResolver(FontResolver r) { resolver() = std::move(r); }

RichEdit::RichEdit(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  setFocusable(true);
  setTabStop(style & WS_TABSTOP);
  setCursor(Cursor::IBeam);
  default_format_.face = "MS Sans Serif";
  default_format_.size = 16;
  doc_ = RichDocument::fromText("", default_format_);
}

void RichEdit::setDefaultFormat(const CharFormat &format) { default_format_ = format; }

std::shared_ptr<Font> RichEdit::fontFor(const CharFormat &f) const {
  const std::string face = f.face.empty() ? default_format_.face : f.face;
  const int height = -((f.size * 96 + 72) / 144);
  const auto key = std::make_tuple(face, height, f.bold, f.italic, f.underline, f.strike);
  auto it = fonts_.find(key);
  if (it != fonts_.end())
    return it->second;
  std::shared_ptr<Font> font;
  if (resolver())
    font = resolver()(face, height, f.bold ? 700 : 400, f.italic, f.underline, f.strike);
  if (!font)
    font = fontPtr();
  fonts_[key] = font;
  return font;
}

void RichEdit::setDocument(RichDocument doc) {
  doc_ = std::move(doc);
  if (doc_.paragraphs.empty())
    doc_.paragraphs.emplace_back();
  anchor_ = caret_ = 0;
  scroll_y_ = 0;
  layout_width_ = -1;
  layout();
  updateScrollBar();
  update();
}

void RichEdit::setRtf(const std::string &rtf) { setDocument(RichDocument::fromRtf(rtf, default_format_)); }

void RichEdit::setText(const std::string &text) {
  setDocument(RichDocument::fromText(text, default_format_));
  Control::setText(text);
}

void RichEdit::setFaceForAll(const std::string &face) {
  doc_.setFaceForAll(face);
  layout_width_ = -1;
  layout();
  updateScrollBar();
  update();
}

Rect RichEdit::formatRect() const {
  // riched20's default format rectangle: the client area less a pixel on the left and right and
  // two at the top (MainPage.png)
  const Rect cr = clientRect();
  return {1, 2, std::max(2, cr.width() - 1), std::max(2, cr.height())};
}

// layout -----------------------------------------------------------------------------------------

void RichEdit::layout() {
  flat_ = doc_.flatText();
  para_start_.clear();
  lines_.clear();
  int y = 0, pos = 0;
  for (int p = 0; p < (int)doc_.paragraphs.size(); ++p) {
    para_start_.push_back(pos);
    layoutParagraph(p, y, pos);
    pos += 1; // the paragraph mark
  }
  doc_height_ = y;
  layout_width_ = formatRect().width();
}

void RichEdit::layoutParagraph(int para, int &y, int &pos) {
  const Paragraph &P = doc_.paragraphs[para];
  const ParaFormat &pf = P.format;
  const int width = formatRect().width();
  const int left = px(pf.start_indent), first = px(pf.start_indent + pf.first_offset);
  const int right_edge = std::max(left + 1, width - px(pf.right_indent));

  struct Ch {
    char32_t c;
    size_t run, index;
    const Font *font;
  };
  std::vector<Ch> chars;
  std::vector<std::shared_ptr<Font>> run_fonts;
  for (size_t r = 0; r < P.runs.size(); ++r) {
    run_fonts.push_back(fontFor(P.runs[r].format));
    for (size_t i = 0; i < P.runs[r].text.size(); ++i)
      chars.push_back({P.runs[r].text[i], r, i, run_fonts.back().get()});
  }
  const std::shared_ptr<Font> mark_font = fontFor(P.mark);

  y += px(pf.space_before);
  const int n = (int)chars.size();
  int i = 0;
  bool first_line = true;
  while (true) {
    Line L;
    L.para = para;
    const int indent = first_line ? first : left;
    int x = indent;
    int j = i, last_break = -1, break_x = 0;
    bool forced = false;
    std::vector<int> xs; // x of each character of the line
    while (j < n) {
      const Ch &ch = chars[j];
      if (ch.c == '\v') {
        forced = true;
        break;
      }
      int adv;
      if (ch.c == '\t') {
        int stop = -1;
        for (int t : pf.tabs)
          if (px(t) > x) {
            stop = px(t);
            break;
          }
        if (stop < 0)
          stop = (x / DEFAULT_TAB + 1) * DEFAULT_TAB;
        adv = stop - x;
      } else {
        adv = ch.font->advance(ch.c);
      }
      // spaces may hang over the edge; other characters wrap after the last space
      if (ch.c != ' ' && x + adv > right_edge && j > i) {
        if (last_break > i) {
          j = last_break;
          xs.resize(j - i);
          x = break_x;
        }
        break;
      }
      xs.push_back(x);
      x += adv;
      ++j;
      if (ch.c == ' ' || ch.c == '\t')
        last_break = j, break_x = x;
    }
    // the line's characters [i, j)
    int ascent = 0, descent = 0;
    auto measure = [&](const Font *f) {
      ascent = std::max(ascent, f->ascent());
      descent = std::max(descent, f->height() - f->ascent());
    };
    int end_x = indent;
    for (int k = i; k < j; ++k) {
      measure(chars[k].font);
      if (chars[k].c != ' ')
        end_x = (k + 1 < j ? xs[k + 1 - i] : x);
    }
    const bool last_line = !forced && j >= n;
    if (last_line || i == j)
      measure(mark_font.get());
    L.ascent = ascent;
    L.height = ascent + descent;
    L.top = y;
    L.start = pos + i;
    L.end = pos + j;
    L.width = end_x - indent;
    const int avail = right_edge - indent;
    if (pf.align == PFA_RIGHT)
      L.x = std::max(0, avail - L.width);
    else if (pf.align == PFA_CENTER)
      L.x = std::max(0, (avail - L.width) / 2);
    // pieces: runs of characters with the same run, tabs on their own
    for (int k = i; k < j;) {
      Piece pc;
      pc.run = chars[k].run;
      pc.from = chars[k].index;
      pc.x = xs[k - i];
      pc.font = chars[k].font;
      const CharFormat &cf = P.runs[pc.run].format;
      pc.color = cf.auto_color ? sysColor(COLOR_WINDOWTEXT) : cf.color;
      pc.tab = chars[k].c == '\t';
      int m = k + 1;
      if (!pc.tab)
        while (m < j && chars[m].run == pc.run && chars[m].c != '\t')
          ++m;
      pc.to = chars[m - 1].index + 1;
      pc.width = (m < j ? xs[m - i] : x) - pc.x;
      L.pieces.push_back(pc);
      k = m;
    }
    y += L.height;
    lines_.push_back(std::move(L));
    first_line = false;
    i = forced ? j + 1 : j;
    if (last_line)
      break;
    if (i >= n && !forced)
      break;
  }
  y += px(pf.space_after);
  pos += n;
}

int RichEdit::documentHeight() const { return doc_height_; }

void RichEdit::updateScrollBar() {
  if (!(style() & WS_VSCROLL))
    return;
  ScrollInfo info;
  info.min = 0;
  info.max = std::max(0, doc_height_ - 1);
  // the page is the client height, not the format rectangle's (NetworkOn.png: thumb of 89)
  info.page = std::max(1, clientRect().height());
  info.pos = scroll_y_;
  setScrollInfo(SB_VERT, info, (style() & 0x2000) != 0); // ES_DISABLENOSCROLL
}

void RichEdit::resized() {
  if (formatRect().width() != layout_width_)
    layout();
  updateScrollBar(); // the page is the height
  scrollTo(scroll_y_);
  update();
}

void RichEdit::scrollTo(int y) {
  const int max_y = std::max(0, doc_height_ - clientRect().height());
  y = std::clamp(y, 0, max_y);
  if (y == scroll_y_)
    return;
  scroll_y_ = y;
  setScrollPos(SB_VERT, scroll_y_);
  update();
}

int RichEdit::lineScroll() const {
  // the height of the first shown line
  for (const Line &l : lines_)
    if (l.top + l.height > scroll_y_)
      return std::max(1, l.height);
  return 16;
}

void RichEdit::scrolled(int bar, int code, int pos) {
  if (bar != SB_VERT)
    return;
  const int page = formatRect().height();
  switch (code) {
  case SB_LINEUP: {
    // to the top of the line above
    int target = 0;
    for (const Line &l : lines_)
      if (l.top < scroll_y_)
        target = l.top;
    scrollTo(target);
    break;
  }
  case SB_LINEDOWN:
    for (const Line &l : lines_)
      if (l.top > scroll_y_) {
        scrollTo(l.top);
        break;
      }
    break;
  case SB_PAGEUP: scrollTo(scroll_y_ - page); break;
  case SB_PAGEDOWN: scrollTo(scroll_y_ + page); break;
  case SB_THUMBTRACK:
  case SB_THUMBPOSITION: scrollTo(pos); break;
  case SB_TOP: scrollTo(0); break;
  case SB_BOTTOM: scrollTo(doc_height_); break;
  default: break;
  }
}

// painting ---------------------------------------------------------------------------------------

void RichEdit::paintClient(Canvas &c, const Rect &client) {
  erase(c, client, sysColor(COLOR_WINDOW));
  const Rect fr = formatRect();
  c.clip(fr);
  const bool show_sel = hasFocus() && selectionStart() != selectionEnd();
  const int s0 = selectionStart(), s1 = selectionEnd();
  for (const Line &L : lines_) {
    const int top = fr.top + L.top - scroll_y_;
    if (top >= fr.bottom)
      break;
    if (top + L.height <= fr.top)
      continue;
    const Paragraph &P = doc_.paragraphs[L.para];
    const int pstart = para_start_[L.para];
    for (const Piece &pc : L.pieces) {
      const int x = fr.left + L.x + pc.x;
      const int y = top + L.ascent - pc.font->ascent();
      const std::u32string &text = P.runs[pc.run].text;
      // flat position of the piece's first character
      int run_pos = pstart;
      for (size_t r = 0; r < pc.run; ++r)
        run_pos += (int)P.runs[r].text.size();
      const int a = run_pos + (int)pc.from, b = run_pos + (int)pc.to;
      if (!show_sel || s1 <= a || s0 >= b) {
        if (!pc.tab)
          c.text(*pc.font, x, y, utf8(text, pc.from, pc.to), pc.color);
        continue;
      }
      // split into the parts before, in and after the selection
      const size_t m0 = pc.from + (size_t)std::max(0, s0 - a), m1 = pc.from + (size_t)std::min(b - a, s1 - a);
      int cx = x;
      auto part = [&](size_t from, size_t to, bool selected) {
        if (from >= to)
          return;
        const std::string s = utf8(text, from, to);
        const int w = pc.tab ? pc.width : pc.font->textWidth(s);
        if (selected) {
          c.fill(Rect(cx, top, cx + w, top + L.height), sysColor(COLOR_HIGHLIGHT));
          if (!pc.tab)
            c.text(*pc.font, cx, y, s, sysColor(COLOR_HIGHLIGHTTEXT));
        } else if (!pc.tab) {
          c.text(*pc.font, cx, y, s, pc.color);
        }
        cx += w;
      };
      part(pc.from, m0, false);
      part(m0, m1, true);
      part(m1, pc.to, false);
    }
  }
}

// positions --------------------------------------------------------------------------------------

int RichEdit::lineOf(int pos) const {
  int found = 0;
  for (int i = 0; i < (int)lines_.size(); ++i)
    if (lines_[i].start <= pos)
      found = i;
  return found;
}

int RichEdit::positionAt(Point p) const {
  if (lines_.empty())
    return 0;
  const Rect fr = formatRect();
  const int dy = p.y - fr.top + scroll_y_;
  int li = 0;
  for (int i = 0; i < (int)lines_.size(); ++i)
    if (lines_[i].top <= dy)
      li = i;
  const Line &L = lines_[li];
  const Paragraph &P = doc_.paragraphs[L.para];
  int x = p.x - fr.left - L.x;
  int pos = L.start;
  for (const Piece &pc : L.pieces) {
    const std::u32string &text = P.runs[pc.run].text;
    int cx = pc.x;
    for (size_t i = pc.from; i < pc.to; ++i) {
      const int adv = pc.tab ? pc.width : pc.font->advance(text[i]);
      if (x < cx + adv / 2)
        return pos;
      cx += adv;
      ++pos;
    }
  }
  return L.end;
}

Point RichEdit::pointOf(int pos) const {
  const Rect fr = formatRect();
  if (lines_.empty())
    return {fr.left, fr.top};
  const Line &L = lines_[lineOf(pos)];
  const Paragraph &P = doc_.paragraphs[L.para];
  int p = L.start;
  int x = 0;
  for (const Piece &pc : L.pieces) {
    const std::u32string &text = P.runs[pc.run].text;
    x = pc.x;
    for (size_t i = pc.from; i < pc.to; ++i) {
      if (p == pos)
        return {fr.left + L.x + x, fr.top + L.top - scroll_y_};
      x += pc.tab ? pc.width : pc.font->advance(text[i]);
      ++p;
    }
  }
  return {fr.left + L.x + x, fr.top + L.top - scroll_y_};
}

void RichEdit::ensureVisible(int pos) {
  if (lines_.empty())
    return;
  const Line &L = lines_[lineOf(pos)];
  const int h = formatRect().height();
  if (L.top < scroll_y_)
    scrollTo(L.top);
  else if (L.top + L.height > scroll_y_ + h)
    scrollTo(L.top + L.height - h);
}

void RichEdit::setCaret(int pos, bool extend) {
  pos = std::clamp(pos, 0, (int)flat_.size());
  caret_ = pos;
  if (!extend)
    anchor_ = pos;
  update();
}

void RichEdit::setSelection(int start, int end) {
  const int n = (int)flat_.size();
  if (start < 0 || end < 0 || end > n)
    end = n;
  anchor_ = std::clamp(start, 0, n);
  caret_ = std::clamp(end, 0, n);
  update();
}

void RichEdit::selectAll() { setSelection(0, -1); }

std::string RichEdit::selectedText() const {
  std::string out;
  const int a = selectionStart(), b = selectionEnd();
  for (int i = a; i < b && i < (int)flat_.size(); ++i) {
    const char32_t c = flat_[i];
    if (c == '\r' || c == '\v')
      out += "\r\n";
    else
      out += utf8(flat_, i, i + 1);
  }
  return out;
}

void RichEdit::copy() const {
  if (selectionStart() != selectionEnd())
    App::setClipboard(selectedText());
}

// input ------------------------------------------------------------------------------------------

void RichEdit::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  setFocus();
  const Rect cr = clientRect();
  setCaret(positionAt({e.pos.x - cr.left, e.pos.y - cr.top}), e.mods & MOD_SHIFT);
  selecting_ = true;
}

void RichEdit::mouseDoubleClick(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const Rect cr = clientRect();
  const int pos = positionAt({e.pos.x - cr.left, e.pos.y - cr.top});
  const int n = (int)flat_.size();
  int a = pos, b = pos;
  while (a > 0 && isWordChar(flat_[a - 1]))
    --a;
  while (b < n && isWordChar(flat_[b]))
    ++b;
  while (b < n && flat_[b] == ' ')
    ++b;
  anchor_ = a;
  setCaret(b, true);
}

void RichEdit::mouseMove(const MouseEvent &e) {
  if (!selecting_ || !e.left_down)
    return;
  const Rect cr = clientRect();
  const Point p{e.pos.x - cr.left, e.pos.y - cr.top};
  setCaret(positionAt(p), true);
  // dragging beyond the edges scrolls
  const Rect fr = formatRect();
  if (p.y < fr.top)
    scrollTo(scroll_y_ - lineScroll());
  else if (p.y >= fr.bottom)
    scrollTo(scroll_y_ + lineScroll());
}

void RichEdit::mouseUp(const MouseEvent &e) {
  if (e.button == MouseButton::Left)
    selecting_ = false;
}

void RichEdit::mouseWheel(Point, int delta) {
  if ((delta < 0 && wheel_rest_ < 0) || (delta > 0 && wheel_rest_ > 0))
    wheel_rest_ += delta;
  else
    wheel_rest_ = delta;
  const int lines = WHEEL_LINES * wheel_rest_ / 120;
  if (!lines)
    return;
  wheel_rest_ -= lines * 120 / WHEEL_LINES;
  for (int i = 0; i < std::abs(lines); ++i)
    scrolled(SB_VERT, lines > 0 ? SB_LINEUP : SB_LINEDOWN, 0);
}

bool RichEdit::keyDown(const KeyEvent &e) {
  const bool ctrl = e.mods & MOD_CONTROL;
  if (ctrl && (e.key == 'C' || e.key == VK_INSERT)) {
    copy();
    return true;
  }
  if (ctrl && e.key == 'A') {
    selectAll();
    return true;
  }
  // read only: the keys move the view
  switch (e.key) {
  case VK_UP: scrolled(SB_VERT, SB_LINEUP, 0); return true;
  case VK_DOWN: scrolled(SB_VERT, SB_LINEDOWN, 0); return true;
  case VK_PRIOR: scrolled(SB_VERT, SB_PAGEUP, 0); return true;
  case VK_NEXT: scrolled(SB_VERT, SB_PAGEDOWN, 0); return true;
  case VK_HOME:
    if (ctrl)
      scrollTo(0);
    return true;
  case VK_END:
    if (ctrl)
      scrollTo(doc_height_);
    return true;
  case VK_LEFT:
  case VK_RIGHT: return true;
  default: return false;
  }
}

void RichEdit::focusIn() { update(); }

void RichEdit::focusOut() {
  selecting_ = false;
  update();
}

} // namespace ui
