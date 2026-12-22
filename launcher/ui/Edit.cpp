#include "Edit.h"
#include "Theme.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>
#include <ctype.h>

namespace ui {

namespace {

constexpr int HSCROLL_FRACTION = 3; // a single line scrolls a third of its width at a time
constexpr int BLINK_MS = 530;
constexpr int WHEEL_LINES = 3;

bool isSpace(uint32_t c) { return c == ' ' || c == '\t'; }

bool isWordChar(uint32_t c) {
  // the default word break procedure separates at white space only
  return !isSpace(c) && c != '\n';
}

} // namespace

std::u32string toUtf32(std::string_view utf8) {
  std::u32string out;
  for (size_t i = 0; i < utf8.size();)
    out += (char32_t)decodeUtf8(utf8, i);
  return out;
}

std::string toUtf8(const std::u32string &s) {
  std::string out;
  for (char32_t c : s) {
    const uint32_t cp = (uint32_t)c;
    if (cp < 0x80) {
      out += (char)cp;
    } else if (cp < 0x800) {
      out += (char)(0xC0 | (cp >> 6));
      out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += (char)(0xE0 | (cp >> 12));
      out += (char)(0x80 | ((cp >> 6) & 0x3F));
      out += (char)(0x80 | (cp & 0x3F));
    } else {
      out += (char)(0xF0 | (cp >> 18));
      out += (char)(0x80 | ((cp >> 12) & 0x3F));
      out += (char)(0x80 | ((cp >> 6) & 0x3F));
      out += (char)(0x80 | (cp & 0x3F));
    }
  }
  return out;
}

Edit::Edit(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  setFocusable(true);
  wrap();
}

Edit::~Edit() {
  if (blink_timer_)
    App::stopTimer(blink_timer_);
}

void Edit::setStyle(uint32_t style) {
  Control::setStyle(style);
  wrap();
  updateScrollBars();
}

void Edit::setReadOnly(bool on) { setStyle(on ? style() | ES_READONLY : style() & ~(uint32_t)ES_READONLY); }

void Edit::setMargins(int left, int right) {
  left_margin_ = left;
  right_margin_ = right;
  wrap();
  update();
}

void Edit::setText(const std::string &text) {
  // line breaks are kept as \n inside
  std::u32string t;
  for (char32_t c : toUtf32(text))
    if (c != '\r')
      t += c;
  if (!multiLine()) {
    // a single line shows the text up to the first break
    const size_t nl = t.find(U'\n');
    if (nl != std::u32string::npos)
      t.resize(nl);
  }
  text_ = t;
  sel_start_ = sel_end_ = 0;
  x_offset_ = 0;
  top_line_ = 0;
  can_undo_ = false;
  modified_ = false;
  wrap();
  updateScrollBars();
  Control::setText(text);
  if (!multiLine()) {
    notify(EN_UPDATE);
    notify(EN_CHANGE);
  }
  update();
}

void Edit::changed() {
  // the outside text uses CR LF breaks like Windows
  std::u32string out;
  for (char32_t c : text_) {
    if (c == U'\n')
      out += U'\r';
    out += c;
  }
  Control::setText(toUtf8(out));
  modified_ = true;
  wrap();
  updateScrollBars();
  scrollCaret();
  notify(EN_UPDATE);
  notify(EN_CHANGE);
  update();
}

int Edit::lineHeight() const { return font().height(); }

uint32_t Edit::shown(uint32_t c) const { return (style() & ES_PASSWORD) && !multiLine() ? password_char_ : c; }

int Edit::charWidth(uint32_t c) const { return font().advance(shown(c)); }

int Edit::widthOf(int start, int end) const {
  int w = 0;
  const int tab = std::max(1, font().metrics().avg_char_width * 8);
  for (int i = start; i < end && i < (int)text_.size(); i++) {
    if (text_[i] == U'\t' && multiLine())
      w = (w / tab + 1) * tab;
    else
      w += charWidth(text_[i]);
  }
  return w;
}

Rect Edit::formatRect() const {
  // EDIT_SetRectNP: the client minus a pixel for the 3D border (and one more line pair if the
  // control is high enough), two pixels inside WS_BORDER, then the margins
  const Rect cr = clientRect();
  Rect r(0, 0, cr.width(), cr.height());
  const int lh = lineHeight();
  if (exStyle() & WS_EX_CLIENTEDGE) {
    r.left++, r.right--;
    if (r.height() >= lh + 2)
      r.top++, r.bottom--;
  } else if (style() & WS_BORDER) {
    r.left += 2, r.right -= 2;
    if (r.height() >= lh + 4)
      r.top += 2, r.bottom -= 2;
  }
  const bool tt = font().file().size() < 4 || font().file().compare(font().file().size() - 4, 4, ".fon") != 0;
  const int lm = left_margin_ >= 0 ? left_margin_ : (tt ? 1 : 0);
  const int rm = right_margin_ >= 0 ? right_margin_ : (tt ? 1 : 0);
  r.left += lm;
  r.right -= rm;
  if (r.right < r.left)
    r.right = r.left;
  if (!multiLine())
    r.bottom = r.top + lh;
  return r;
}

void Edit::wrap() {
  lines_.clear();
  const bool word_wrap = multiLine() && !(style() & ES_AUTOHSCROLL);
  const int width = word_wrap ? formatRect().width() : 1 << 30;
  const int n = (int)text_.size();
  int start = 0;
  while (true) {
    int end = start;
    while (end < n && text_[end] != U'\n')
      end++;
    if (!multiLine()) {
      lines_.push_back({0, n, widthOf(0, n)});
      return;
    }
    // the paragraph [start, end) in lines
    int ls = start;
    while (true) {
      int i = ls, last_break = -1;
      while (i < end) {
        if (widthOf(ls, i + 1) > width && !isSpace(text_[i]))
          break;
        if (isSpace(text_[i]))
          last_break = i + 1;
        i++;
      }
      if (i >= end) {
        lines_.push_back({ls, end - ls, widthOf(ls, end)});
        break;
      }
      int brk = last_break > ls ? last_break : std::max(i, ls + 1);
      lines_.push_back({ls, brk - ls, widthOf(ls, brk)});
      ls = brk;
    }
    if (end >= n)
      break;
    start = end + 1;
  }
  if (lines_.empty())
    lines_.push_back({0, 0, 0});
}

int Edit::lineCount() const { return (int)lines_.size(); }

int Edit::lineOf(int pos) const {
  for (int i = (int)lines_.size() - 1; i >= 0; i--)
    if (lines_[i].start <= pos)
      return i;
  return 0;
}

Point Edit::posFromChar(int pos) const {
  const Rect f = formatRect();
  if (!multiLine()) {
    int x = f.left + widthOf(0, pos) - widthOf(0, x_offset_);
    const int tw = widthOf(0, (int)text_.size());
    if ((style() & (ES_CENTER | ES_RIGHT)) && tw <= f.width())
      x = (style() & ES_CENTER ? f.left + (f.width() - tw) / 2 : f.right - tw) + widthOf(0, pos);
    return {x, f.top};
  }
  const int l = lineOf(pos);
  const Line &line = lines_[l];
  int x = f.left - x_offset_ + widthOf(line.start, std::min(pos, line.start + line.length));
  if (style() & (ES_CENTER | ES_RIGHT))
    x += style() & ES_CENTER ? (f.width() - line.width) / 2 : f.width() - line.width;
  return {x, f.top + (l - top_line_) * lineHeight()};
}

int Edit::charFromPos(Point p) const {
  const Rect f = formatRect();
  int l = 0;
  if (multiLine())
    l = std::clamp(top_line_ + (p.y - f.top) / std::max(1, lineHeight()) - (p.y < f.top ? 1 : 0), 0, (int)lines_.size() - 1);
  const Line &line = lines_[l];
  const int start = multiLine() ? line.start : 0, end = multiLine() ? line.start + line.length : (int)text_.size();
  int best = start;
  int best_d = 1 << 30;
  for (int i = start; i <= end; i++) {
    const int d = abs(posFromChar(i).x - p.x);
    if (d < best_d)
      best = i, best_d = d;
    // past the point: the boundaries only get further away
    if (posFromChar(i).x > p.x)
      break;
  }
  return best;
}

void Edit::scrollCaret() {
  const Rect f = formatRect();
  if (!multiLine()) {
    if (style() & (ES_CENTER | ES_RIGHT))
      return;
    int x = posFromChar(sel_end_).x;
    const int fw = f.width();
    if (x < f.left) {
      const int goal = f.left + fw / HSCROLL_FRACTION;
      do {
        x_offset_--;
        x = posFromChar(sel_end_).x;
      } while (x < goal && x_offset_ > 0);
      x_offset_ = std::max(0, x_offset_);
      update();
    } else if (x > f.right) {
      const int goal = f.right - fw / HSCROLL_FRACTION;
      const int n = (int)text_.size();
      int x_last;
      do {
        x_offset_++;
        x = posFromChar(sel_end_).x;
        x_last = posFromChar(n).x;
      } while (x > goal && x_last > f.right && x_offset_ < n);
      update();
    }
    return;
  }
  const int l = lineOf(sel_end_);
  const int visible = std::max(1, f.height() / std::max(1, lineHeight()));
  if (l < top_line_)
    scrollToLine(l);
  else if (l >= top_line_ + visible)
    scrollToLine(l - visible + 1);
  if (style() & ES_AUTOHSCROLL) {
    const int x = posFromChar(sel_end_).x;
    if (x < f.left)
      x_offset_ = std::max(0, x_offset_ - (f.left - x) - f.width() / HSCROLL_FRACTION), update();
    else if (x > f.right)
      x_offset_ += x - f.right + f.width() / HSCROLL_FRACTION, update();
  }
}

void Edit::scrollToLine(int line) {
  const Rect f = formatRect();
  const int visible = std::max(1, f.height() / std::max(1, lineHeight()));
  line = std::clamp(line, 0, std::max(0, (int)lines_.size() - visible));
  if (line == top_line_)
    return;
  top_line_ = line;
  setScrollPos(SB_VERT, top_line_);
  notify(EN_VSCROLL);
  update();
}

void Edit::updateScrollBars() {
  if (!multiLine())
    return;
  if (style() & WS_VSCROLL || scrollBarShown(SB_VERT)) {
    const Rect f = formatRect();
    ScrollInfo i;
    i.min = 0;
    i.max = std::max(0, (int)lines_.size() - 1);
    i.page = std::max(1, f.height() / std::max(1, lineHeight()));
    i.pos = top_line_;
    setScrollInfo(SB_VERT, i, true);
  }
}

void Edit::resized() {
  wrap();
  updateScrollBars();
  scrollCaret();
  update();
}

void Edit::scrolled(int bar, int code, int pos) {
  if (bar != SB_VERT)
    return;
  const int page = std::max(1, formatRect().height() / std::max(1, lineHeight()));
  switch (code) {
  case SB_LINEUP: scrollToLine(top_line_ - 1); break;
  case SB_LINEDOWN: scrollToLine(top_line_ + 1); break;
  case SB_PAGEUP: scrollToLine(top_line_ - page); break;
  case SB_PAGEDOWN: scrollToLine(top_line_ + page); break;
  case SB_THUMBTRACK:
  case SB_THUMBPOSITION: scrollToLine(pos); break;
  case SB_TOP: scrollToLine(0); break;
  case SB_BOTTOM: scrollToLine(1 << 20); break;
  default: break;
  }
}

// painting ---------------------------------------------------------------------------------------

void Edit::paintClient(Canvas &c, const Rect &client) {
  // read only and disabled edits get the dialog color (WM_CTLCOLORSTATIC)
  const bool grey = readOnly() || !isEnabled();
  if (themed() && grey && !hasBrush())
    themeMarble(c, client);
  else
    erase(c, client, sysColor(grey ? COLOR_BTNFACE : COLOR_WINDOW));
  const Font &f = font();
  const Rect fr = formatRect();
  const Color fg = isEnabled() ? textColor(sysColor(COLOR_WINDOWTEXT)) : sysColor(COLOR_GRAYTEXT);
  const bool show_sel = hasFocus() || (style() & ES_NOHIDESEL);
  const int s0 = selectionStart(), s1 = selectionEnd();
  const Canvas::State st = c.save();
  c.clip(fr);
  const int lh = lineHeight();
  const int tab = std::max(1, f.metrics().avg_char_width * 8);
  const int first = multiLine() ? top_line_ : 0;
  for (int l = first; l < (int)lines_.size(); l++) {
    const Line &line = lines_[l];
    Point p = posFromChar(line.start);
    if (!multiLine())
      p = posFromChar(0);
    if (p.y >= fr.bottom)
      break;
    // runs of characters with the same selection state
    int x = p.x, w = 0;
    for (int i = line.start; i < line.start + line.length; i++) {
      const uint32_t ch = text_[i];
      int cw;
      if (ch == U'\t' && multiLine())
        cw = (w / tab + 1) * tab - w;
      else
        cw = charWidth(ch);
      const bool sel = show_sel && i >= s0 && i < s1;
      if (sel)
        c.fill(Rect(x, p.y, x + cw, p.y + lh), sysColor(COLOR_HIGHLIGHT));
      if (ch != U'\t')
        c.text(f, x, p.y, toUtf8(std::u32string(1, (char32_t)shown(ch))), sel ? sysColor(COLOR_HIGHLIGHTTEXT) : fg);
      x += cw;
      w += cw;
    }
  }
  c.restore(st);
  // the caret: an inverted line as high as the text
  if (hasFocus() && caret_on_ && s0 == s1) {
    const Point p = posFromChar(sel_end_);
    if (p.y + lh > 0 && p.y < client.height())
      c.invert(Rect(p.x, p.y, p.x + 1, p.y + lh).intersected(client));
  }
}

// editing ----------------------------------------------------------------------------------------

void Edit::setSelection(int start, int end) {
  const int n = (int)text_.size();
  if (start < 0)
    start = n;
  if (end < 0)
    end = n;
  sel_start_ = std::clamp(start, 0, n);
  sel_end_ = std::clamp(end, 0, n);
  scrollCaret();
  update();
}

void Edit::setCaret(int pos, bool extend) {
  pos = std::clamp(pos, 0, (int)text_.size());
  sel_end_ = pos;
  if (!extend)
    sel_start_ = pos;
  caret_on_ = true;
  scrollCaret();
  update();
}

bool Edit::acceptChar(uint32_t c) const {
  if ((style() & ES_NUMBER) && !(c >= '0' && c <= '9'))
    return false;
  return true;
}

void Edit::insert(const std::u32string &s_in) {
  std::u32string s;
  for (char32_t c : s_in) {
    if (c == U'\r')
      continue;
    if (c == U'\n' && !multiLine())
      break;
    char32_t ch = c;
    if ((style() & ES_UPPERCASE) && ch < 0x80)
      ch = (char32_t)toupper((int)ch);
    if ((style() & ES_LOWERCASE) && ch < 0x80)
      ch = (char32_t)tolower((int)ch);
    s += ch;
  }
  const int s0 = selectionStart(), s1 = selectionEnd();
  if (limit_ > 0) {
    const int room = limit_ - ((int)text_.size() - (s1 - s0));
    if ((int)s.size() > room) {
      s.resize(std::max(0, room));
      notify(EN_MAXTEXT);
    }
  }
  if (s.empty() && s0 == s1)
    return;
  undo_text_ = text_;
  undo_sel_ = sel_end_;
  can_undo_ = true;
  text_.replace(s0, s1 - s0, s);
  sel_start_ = sel_end_ = s0 + (int)s.size();
  changed();
}

void Edit::replaceSelection(const std::string &text, bool can_undo) {
  const bool had = can_undo_;
  insert(toUtf32(text));
  if (!can_undo)
    can_undo_ = had;
}

void Edit::clearSelection() {
  if (selectionStart() != selectionEnd())
    insert(U"");
}

void Edit::undo() {
  if (!can_undo_)
    return;
  std::swap(text_, undo_text_);
  sel_start_ = sel_end_ = std::min(undo_sel_, (int)text_.size());
  changed();
}

void Edit::copy() const {
  if (selectionStart() == selectionEnd() || (style() & ES_PASSWORD))
    return;
  std::u32string s = text_.substr(selectionStart(), selectionEnd() - selectionStart()), out;
  for (char32_t c : s) {
    if (c == U'\n')
      out += U'\r';
    out += c;
  }
  App::setClipboard(toUtf8(out));
}

void Edit::cut() {
  if (readOnly())
    return;
  copy();
  clearSelection();
}

void Edit::paste() {
  if (readOnly())
    return;
  std::u32string s = toUtf32(App::clipboard());
  if (style() & ES_NUMBER) {
    for (char32_t c : s)
      if (!acceptChar(c))
        return;
  }
  insert(s);
}

int Edit::wordLeft(int pos) const {
  while (pos > 0 && !isWordChar(text_[pos - 1]))
    pos--;
  while (pos > 0 && isWordChar(text_[pos - 1]))
    pos--;
  return pos;
}

int Edit::wordRight(int pos) const {
  const int n = (int)text_.size();
  while (pos < n && isWordChar(text_[pos]))
    pos++;
  while (pos < n && !isWordChar(text_[pos]) && text_[pos] != U'\n')
    pos++;
  return pos;
}

// input ------------------------------------------------------------------------------------------

unsigned Edit::wantedKeys() const {
  unsigned k = WANT_ARROWS | WANT_CHARS;
  if (multiLine() && (style() & ES_WANTRETURN))
    k |= WANT_RETURN;
  return k;
}

bool Edit::keyDown(const KeyEvent &e) {
  if (keyFilter && keyFilter(e))
    return true;
  const bool shift = e.mods & MOD_SHIFT, ctrl = e.mods & MOD_CONTROL;
  const int n = (int)text_.size();
  const bool ml = multiLine();
  switch (e.key) {
  case VK_LEFT: setCaret(ctrl ? wordLeft(sel_end_) : sel_end_ - 1, shift); return true;
  case VK_RIGHT: setCaret(ctrl ? wordRight(sel_end_) : sel_end_ + 1, shift); return true;
  case VK_HOME:
    if (ml && !ctrl)
      setCaret(lines_[lineOf(sel_end_)].start, shift);
    else
      setCaret(0, shift);
    return true;
  case VK_END:
    if (ml && !ctrl) {
      const Line &l = lines_[lineOf(sel_end_)];
      int end = l.start + l.length;
      // a wrapped line ends before its trailing space
      if (lineOf(sel_end_) + 1 < (int)lines_.size() && end > l.start && end < n && text_[end] != U'\n')
        end--;
      setCaret(end, shift);
    } else {
      setCaret(n, shift);
    }
    return true;
  case VK_UP:
  case VK_DOWN:
  case VK_PRIOR:
  case VK_NEXT: {
    if (!ml)
      return e.key == VK_UP || e.key == VK_DOWN;
    const int page = std::max(1, formatRect().height() / std::max(1, lineHeight()));
    const int d = e.key == VK_UP ? -1 : e.key == VK_DOWN ? 1 : e.key == VK_PRIOR ? -page : page;
    const Point p = posFromChar(sel_end_);
    const int target = std::clamp(lineOf(sel_end_) + d, 0, (int)lines_.size() - 1);
    if (target < top_line_ || target >= top_line_ + page)
      scrollToLine(target < top_line_ ? target : target - page + 1);
    const Point q = {p.x, formatRect().top + (target - top_line_) * lineHeight()};
    setCaret(charFromPos(q), shift);
    return true;
  }
  case VK_BACK:
    if (readOnly())
      return true;
    if (e.mods & MOD_ALT) {
      undo();
      return true;
    }
    if (selectionStart() == selectionEnd() && sel_end_ > 0)
      sel_start_ = sel_end_ - 1;
    clearSelection();
    return true;
  case VK_DELETE:
    if (readOnly())
      return true;
    if (shift) {
      cut();
      return true;
    }
    if (selectionStart() == selectionEnd() && sel_end_ < n)
      sel_start_ = sel_end_ + 1;
    clearSelection();
    return true;
  case VK_INSERT:
    if (ctrl)
      copy();
    else if (shift)
      paste();
    return true;
  case VK_RETURN:
    if (ml && !readOnly() && ((style() & ES_WANTRETURN) || ctrl)) {
      insert(U"\n");
      return true;
    }
    return false;
  default: break;
  }
  if (ctrl) {
    switch (e.key) {
    case 'C': copy(); return true;
    case 'X': cut(); return true;
    case 'V': paste(); return true;
    case 'Z': undo(); return true;
    case 'A': selectAll(); return true;
    default: break;
    }
  }
  return false;
}

bool Edit::charInput(uint32_t c) {
  if (c < 0x20 || c == 0x7F)
    return false;
  if (readOnly())
    return true;
  if (!acceptChar(c))
    return true; // ES_NUMBER beeps
  insert(std::u32string(1, (char32_t)c));
  return true;
}

void Edit::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const Rect cr = clientRect();
  const int pos = charFromPos({e.pos.x - cr.left, e.pos.y - cr.top});
  setCaret(pos, e.mods & MOD_SHIFT);
  selecting_ = true;
}

void Edit::mouseDoubleClick(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  const Rect cr = clientRect();
  const int pos = charFromPos({e.pos.x - cr.left, e.pos.y - cr.top});
  int a = pos, b = pos;
  const int n = (int)text_.size();
  if (pos < n && isWordChar(text_[pos])) {
    while (a > 0 && isWordChar(text_[a - 1]))
      a--;
    while (b < n && isWordChar(text_[b]))
      b++;
  } else {
    a = wordLeft(pos);
    b = pos;
  }
  while (b < n && isSpace(text_[b]))
    b++;
  sel_start_ = a;
  setCaret(b, true);
  selecting_ = true;
}

void Edit::mouseMove(const MouseEvent &e) {
  if (!selecting_ || !e.left_down)
    return;
  const Rect cr = clientRect();
  setCaret(charFromPos({e.pos.x - cr.left, e.pos.y - cr.top}), true);
}

void Edit::mouseUp(const MouseEvent &e) {
  if (e.button == MouseButton::Left)
    selecting_ = false;
}

void Edit::mouseWheel(Point, int delta) {
  if (!multiLine())
    return;
  if ((delta < 0 && wheel_rest_ < 0) || (delta > 0 && wheel_rest_ > 0))
    wheel_rest_ += delta;
  else
    wheel_rest_ = delta;
  const int lines = WHEEL_LINES * wheel_rest_ / 120;
  if (!lines)
    return;
  wheel_rest_ -= lines * 120 / WHEEL_LINES;
  scrollToLine(top_line_ - lines);
}

void Edit::blink() {
  caret_on_ = !caret_on_;
  update();
}

void Edit::focusIn() {
  caret_on_ = true;
  if (!blink_timer_ && !App::offscreen())
    blink_timer_ = App::startTimer(BLINK_MS, [this] { blink(); });
  notify(EN_SETFOCUS);
  update();
}

void Edit::focusOut() {
  if (blink_timer_)
    App::stopTimer(blink_timer_);
  blink_timer_ = 0;
  selecting_ = false;
  notify(EN_KILLFOCUS);
  if (onFocusLost)
    onFocusLost();
  update();
}

} // namespace ui
