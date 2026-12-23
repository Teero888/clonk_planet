#include "HelpView.h"
#include "Theme.h"

#include "GroupEdit.h"
#include "Res.h"
#include "ScrollBar.h"

#include <algorithm>
#include <stdlib.h>
#include <string.h>

using namespace ui;

namespace {

constexpr int MARGIN = 6;
constexpr const char *NBSP = "\xC2\xA0";

std::string attribute(const std::string &tag, const char *name) {
  const std::string key = std::string(" ") + name + "=\"";
  const size_t a = tag.find(key);
  if (a == std::string::npos)
    return {};
  const size_t start = a + key.size();
  return tag.substr(start, tag.find('"', start) - start);
}

// A property of a style attribute
std::string property(const std::string &style, const std::string &name) {
  size_t start = 0;
  while (start < style.size()) {
    const size_t end = std::min(style.find(';', start), style.size());
    const size_t colon = style.find(':', start);
    if (colon < end && style.compare(start, colon - start, name) == 0)
      return style.substr(colon + 1, end - colon - 1);
    start = end + 1;
  }
  return {};
}

int number(const std::string &s) { return atoi(s.c_str()); }

std::string decodeEntities(const std::string &s) {
  static const std::pair<const char *, const char *> entities[] = {
      {"&nbsp;", NBSP}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&amp;", "&"}};
  std::string out;
  for (size_t i = 0; i < s.size();) {
    bool found = false;
    if (s[i] == '&')
      for (const auto &[name, text] : entities)
        if (s.compare(i, strlen(name), name) == 0) {
          out += text;
          i += strlen(name);
          found = true;
          break;
        }
    if (!found)
      out += s[i] == '\n' || s[i] == '\r' ? ' ' : s[i], ++i;
  }
  return out;
}

// The arrows and squares of the keyboard commands: Wingdings in Planet.hlp, no font of the
// launcher has them
std::shared_ptr<Image> symbolImage(const std::string &text, Color color) {
  constexpr int N = 9;
  static const char *const LEFT[N] = {"....#....", "...##....", "..###....", ".########", "#########", ".########", "..###....", "...##....", "....#...."};
  static const char *const UP_RIGHT[N] = {"..#######", "...######", "....#####", "...######", "..#######", ".#####.##", "#####...#", ".###.....", "..#......"};
  static const char *const SQUARE[N] = {".........", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", "........."};
  // flip: right to left and top to bottom, turn: x and y exchanged
  static const struct {
    const char *text;
    const char *const *rows;
    bool flip, turn;
  } SYMBOLS[] = {{"\u2B05", LEFT, false, false}, {"\u27A1", LEFT, true, false}, {"\u2B06", LEFT, false, true}, {"\u2B07", LEFT, true, true},
                 {"\u2B08", UP_RIGHT, false, false}, {"\u2B0B", UP_RIGHT, true, false}, {"\u25A0", SQUARE, false, false}};
  for (const auto &s : SYMBOLS) {
    if (text != s.text)
      continue;
    auto image = std::make_shared<Image>(N, N);
    for (int y = 0; y < N; ++y)
      for (int x = 0; x < N; ++x) {
        const int u = s.flip ? N - 1 - x : x, v = s.flip ? N - 1 - y : y;
        image->setPixel(x, y, (s.turn ? s.rows[u][v] : s.rows[v][u]) == '#' ? color : 0);
      }
    return image;
  }
  return nullptr;
}

} // namespace

HelpView::HelpView(Widget *parent, const std::string &dir, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle), dir_(dir) {
  if (style & WS_TABSTOP) {
    setTabStop(true);
    setFocusable(true);
  }
}

std::vector<HelpView::Block> HelpView::parse(const std::string &html, size_t &pos, const char *end_tag) {
  std::vector<Block> out;
  std::string span, href;
  while (pos < html.size()) {
    const size_t open = html.find('<', pos);
    if (open != pos) {
      // text counts inside of a span only; the rest are the line breaks between the elements
      const std::string text = decodeEntities(html.substr(pos, open - pos));
      if (!span.empty() && !out.empty() && !text.empty()) {
        Run r;
        r.text = text;
        r.href = href;
        const std::string face = property(span, "font-family"), color = property(span, "color");
        const double pt = atof(property(span, "font-size").c_str());
        r.font = res::faceFont(face, -(int)((pt > 0 ? pt : 8) * 96 / 72 + 0.5), property(span, "font-weight") == "bold" ? 700 : 400);
        if (color.size() == 7)
          r.color = 0xFF000000 | (Color)strtoul(color.c_str() + 1, nullptr, 16);
        if (!href.empty())
          r.color = rgb(0, 128, 0);
        r.image = symbolImage(r.text, r.color);
        out.back().runs.push_back(std::move(r));
      }
      if (open == std::string::npos)
        break;
      pos = open;
      continue;
    }
    const size_t close = html.find('>', pos);
    if (close == std::string::npos)
      break;
    const std::string tag = html.substr(pos + 1, close - pos - 1);
    pos = close + 1;
    const std::string name = tag.substr(0, tag.find_first_of(" /", 1));
    if (tag == end_tag)
      break;
    if (name == "p") {
      const std::string style = attribute(tag, "style"), align = property(style, "text-align");
      Block b;
      b.top = number(property(style, "margin-top"));
      b.bottom = number(property(style, "margin-bottom"));
      b.left = number(property(style, "margin-left"));
      b.align = align == "center" ? 1 : align == "right" ? 2 : 0;
      out.push_back(std::move(b));
    } else if (name == "span") {
      span = attribute(tag, "style") + ";";
    } else if (tag == "/span") {
      span.clear();
    } else if (name == "a") {
      href = attribute(tag, "href");
    } else if (tag == "/a") {
      href.clear();
    } else if (name == "img" && !out.empty()) {
      Run r;
      r.image = std::make_shared<Image>(Image::load(joinPath(dir_, attribute(tag, "src"))));
      r.href = href;
      out.back().runs.push_back(std::move(r));
    } else if (name == "table") {
      Block b;
      b.left = number(property(attribute(tag, "style"), "margin-left"));
      out.push_back(std::move(b));
    } else if (name == "tr" && !out.empty()) {
      out.back().rows.emplace_back();
    } else if (name == "td" && !out.empty() && !out.back().rows.empty()) {
      Cell cell;
      cell.width = number(attribute(tag, "width"));
      cell.padding = number(property(attribute(tag, "style"), "padding-right"));
      cell.blocks = parse(html, pos, "/td");
      out.back().rows.back().push_back(std::move(cell));
    }
  }
  return out;
}

void HelpView::setHtml(const std::string &html) {
  drawn_.clear();
  pressed_ = nullptr;
  const size_t body = html.find("<body");
  size_t pos = body == std::string::npos ? 0 : html.find('>', body) + 1;
  blocks_ = parse(html, pos, "/body");
  scroll_ = 0;
  relayout();
}

int HelpView::layoutParagraph(const Block &b, int x, int width, int y) {
  // the pieces between which a line may break: a piece ends with its spaces
  struct Piece {
    std::vector<Drawn> parts;
    int width = 0, trailing = 0;
  };
  std::vector<Piece> pieces(1);
  bool break_before = false;
  for (const Run &r : b.runs) {
    if (r.image) {
      if (break_before)
        pieces.emplace_back();
      // a symbol takes the place of a character
      const Size size = r.font ? Size{r.image->width() + 1, r.font->height()} : Size{r.image->width(), r.image->height()};
      pieces.back().parts.push_back({Rect(0, 0, size.w, size.h), &r, r.text});
      pieces.back().width += size.w;
      pieces.back().trailing = 0;
      break_before = false;
      continue;
    }
    for (size_t i = 0; i < r.text.size();) {
      size_t end = std::min(r.text.find(' ', i), r.text.size());
      const int word_w = r.font->textWidth(r.text.substr(i, end - i));
      while (end < r.text.size() && r.text[end] == ' ')
        ++end;
      if (break_before && r.text[i] != ' ')
        pieces.emplace_back();
      const std::string text = r.text.substr(i, end - i);
      const int w = r.font->textWidth(text);
      pieces.back().parts.push_back({Rect(0, 0, w, r.font->height()), &r, text});
      pieces.back().width += w;
      pieces.back().trailing = w - word_w;
      break_before = r.text[end - 1] == ' ';
      i = end;
    }
  }
  y += b.top;
  if (b.runs.empty())
    y += res::sysFont()->height();
  for (size_t i = 0; i < pieces.size() && !b.runs.empty();) {
    size_t end = i;
    int w = 0, visible = 0;
    while (end < pieces.size() && (end == i || w + pieces[end].width - pieces[end].trailing <= width)) {
      w += pieces[end].width;
      visible = w - pieces[end].trailing;
      ++end;
    }
    // texts and pictures stand on one base line
    int ascent = 0, descent = 0;
    for (size_t k = i; k < end; ++k)
      for (const Drawn &d : pieces[k].parts) {
        const int a = d.run->font ? d.run->font->metrics().ascent : d.rect.height();
        ascent = std::max(ascent, a);
        descent = std::max(descent, d.rect.height() - a);
      }
    int px = x + (b.align == 1 ? (width - visible) / 2 : b.align == 2 ? width - visible : 0);
    for (size_t k = i; k < end; ++k)
      for (Drawn &d : pieces[k].parts) {
        const int a = d.run->font ? d.run->font->metrics().ascent : d.rect.height();
        d.rect = Rect::xywh(px, y + ascent - a, d.rect.width(), d.rect.height());
        px += d.rect.width();
        drawn_.push_back(d);
      }
    y += ascent + descent;
    i = end;
  }
  return y + b.bottom;
}

int HelpView::layoutBlocks(const std::vector<Block> &blocks, int x, int width, int y) {
  for (const Block &b : blocks) {
    if (b.rows.empty()) {
      y = layoutParagraph(b, x + b.left, std::max(20, width - b.left), y);
      continue;
    }
    for (const std::vector<Cell> &row : b.rows) {
      int cx = x + b.left, bottom = y;
      for (const Cell &cell : row) {
        const int w = cell.width ? cell.width : std::max(20, x + width - cx);
        bottom = std::max(bottom, layoutBlocks(cell.blocks, cx, w, y));
        cx += w + cell.padding;
      }
      y = bottom;
    }
  }
  return y;
}

Size HelpView::measure(int width) {
  drawn_.clear();
  height_ = layoutBlocks(blocks_, MARGIN, width - 2 * MARGIN, MARGIN) + MARGIN;
  int right = 0;
  for (const Drawn &d : drawn_)
    right = std::max(right, d.rect.right);
  return {right + MARGIN, height_};
}

void HelpView::relayout() {
  if (in_layout_)
    return;
  in_layout_ = true;
  // the scroll bar changes the width: a second round settles it
  for (int i = 0; i < 2; ++i) {
    measure(clientRect().width());
    if (style() & WS_VSCROLL) {
      ScrollInfo info;
      info.max = height_ - 1;
      info.page = std::max(1, clientRect().height());
      info.pos = scroll_;
      setScrollInfo(SB_VERT, info);
    }
  }
  in_layout_ = false;
  scrollTo(scroll_);
  update();
}

void HelpView::resized() {
  relayout();
  Control::resized();
}

void HelpView::scrollTo(int y) {
  scroll_ = std::clamp(y, 0, std::max(0, height_ - clientRect().height()));
  if (scrollBarShown(SB_VERT))
    setScrollPos(SB_VERT, scroll_);
  update();
}

void HelpView::scrolled(int, int code, int pos) {
  const int line = res::sysFont()->height(), page = std::max(line, clientRect().height() - line);
  switch (code) {
  case SB_LINEUP: scrollTo(scroll_ - line); break;
  case SB_LINEDOWN: scrollTo(scroll_ + line); break;
  case SB_PAGEUP: scrollTo(scroll_ - page); break;
  case SB_PAGEDOWN: scrollTo(scroll_ + page); break;
  case SB_THUMBTRACK:
  case SB_THUMBPOSITION: scrollTo(pos); break;
  case SB_TOP: scrollTo(0); break;
  case SB_BOTTOM: scrollTo(height_); break;
  }
}

void HelpView::paintClient(Canvas &c, const Rect &client) {
  themeMarble(c, client);
  for (const Drawn &d : drawn_) {
    const Rect r = d.rect.offset(0, -scroll_);
    if (r.bottom <= 0 || r.top >= client.bottom)
      continue;
    if (d.run->image) {
      // a symbol is centered on the capital letters
      c.blitAlpha(*d.run->image, r.left, r.top + (d.run->font ? d.run->font->metrics().ascent + 1 - d.run->image->height() : 0));
      continue;
    }
    c.text(*d.run->font, r.left, r.top, d.text, d.run->color);
    // hotspots are underlined
    if (!d.run->href.empty())
      c.hline(r.left, r.right, r.top + d.run->font->metrics().ascent + 1, d.run->color);
  }
}

const HelpView::Drawn *HelpView::linkAt(Point p) const {
  const Rect c = clientRect();
  for (const Drawn &d : drawn_)
    if (!d.run->href.empty() && c.contains(p) && d.rect.contains({p.x - c.left, p.y - c.top + scroll_}))
      return &d;
  return nullptr;
}

void HelpView::mouseDown(const MouseEvent &e) {
  if (focusable())
    setFocus();
  const Drawn *d = linkAt(e.pos);
  pressed_ = d ? d->run : nullptr;
}

void HelpView::mouseUp(const MouseEvent &e) {
  const Drawn *d = linkAt(e.pos);
  if (d && d->run == pressed_ && onLink) {
    const std::string href = d->run->href;
    onLink(href);
  } else if (!d && onClickText) {
    onClickText();
  }
}

void HelpView::mouseMove(const MouseEvent &e) { setCursor(linkAt(e.pos) ? Cursor::Hand : Cursor::Arrow); }

void HelpView::mouseWheel(Point, int delta) { scrollTo(scroll_ - delta * 3 * res::sysFont()->height() / 120); }

bool HelpView::keyDown(const KeyEvent &e) {
  switch (e.key) {
  case VK_UP: scrolled(SB_VERT, SB_LINEUP, 0); return true;
  case VK_DOWN: scrolled(SB_VERT, SB_LINEDOWN, 0); return true;
  case VK_PRIOR: scrolled(SB_VERT, SB_PAGEUP, 0); return true;
  case VK_NEXT: scrolled(SB_VERT, SB_PAGEDOWN, 0); return true;
  case VK_HOME: scrolled(SB_VERT, SB_TOP, 0); return true;
  case VK_END: scrolled(SB_VERT, SB_BOTTOM, 0); return true;
  default: return Control::keyDown(e);
  }
}

std::string HelpView::plainText() const {
  // the texts by lines
  std::string out;
  int last = drawn_.empty() ? 0 : drawn_.front().rect.bottom;
  for (const Drawn &d : drawn_) {
    if (d.text.empty())
      continue;
    if (d.rect.bottom != last)
      out += '\n';
    last = d.rect.bottom;
    out += d.text;
  }
  for (size_t i; (i = out.find(NBSP)) != std::string::npos;)
    out.replace(i, 2, " ");
  return out;
}
