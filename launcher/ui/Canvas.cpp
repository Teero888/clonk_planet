#include "Canvas.h"

#include <stdlib.h>
#include <vector>

namespace ui {

Canvas::Canvas(Image &target) : target_(&target), clip_(target.rect()) {}

void Canvas::fill(const Rect &r, Color c) {
  const Rect d = r.offset(origin_).intersected(clip_);
  for (int y = d.top; y < d.bottom; y++)
    std::fill(target_->row(y) + d.left, target_->row(y) + d.right, c);
}

void Canvas::pixel(int x, int y, Color c) {
  x += origin_.x, y += origin_.y;
  if (clip_.contains({x, y}))
    target_->row(y)[x] = c;
}

Color Canvas::pixelAt(int x, int y) const { return target_->pixel(x + origin_.x, y + origin_.y); }

void Canvas::line(Point from, Point to, Color c) {
  if (from.y == to.y) {
    if (from.x < to.x)
      hline(from.x, to.x, from.y, c);
    else if (from.x > to.x)
      hline(to.x + 1, from.x + 1, from.y, c);
    return;
  }
  if (from.x == to.x) {
    if (from.y < to.y)
      vline(from.x, from.y, to.y, c);
    else
      vline(from.x, to.y + 1, from.y + 1, c);
    return;
  }
  // Bresenham, without the last point
  int dx = abs(to.x - from.x), dy = -abs(to.y - from.y), sx = from.x < to.x ? 1 : -1, sy = from.y < to.y ? 1 : -1, err = dx + dy;
  for (Point p = from; p != to;) {
    pixel(p.x, p.y, c);
    const int e2 = 2 * err;
    if (e2 >= dy)
      err += dy, p.x += sx;
    if (e2 <= dx)
      err += dx, p.y += sy;
  }
}

void Canvas::frame(const Rect &r, Color c) {
  if (r.empty())
    return;
  hline(r.left, r.right, r.top, c);
  hline(r.left, r.right, r.bottom - 1, c);
  vline(r.left, r.top, r.bottom, c);
  vline(r.right - 1, r.top, r.bottom, c);
}

void Canvas::frame3d(const Rect &r, Color tl, Color br) {
  if (r.empty())
    return;
  // CDC::Draw3dRect: FillSolidRect of top (w-1), left (h-1), right (from top), bottom (from left)
  fill(Rect::xywh(r.left, r.top, r.width() - 1, 1), tl);
  fill(Rect::xywh(r.left, r.top, 1, r.height() - 1), tl);
  fill(Rect::xywh(r.right - 1, r.top, 1, r.height()), br);
  fill(Rect::xywh(r.left, r.bottom - 1, r.width(), 1), br);
}

Rect Canvas::edge(const Rect &rc, unsigned type, unsigned flags) {
  // Colors of the edges by inner and outer border style, as user32 draws them
  static const signed char lt_inner_normal[16] = {-1, -1, -1, -1, -1, COLOR_BTNHIGHLIGHT, COLOR_BTNHIGHLIGHT, -1,
                                                  -1, COLOR_3DDKSHADOW, COLOR_3DDKSHADOW, -1, -1, -1, -1, -1};
  static const signed char lt_outer_normal[16] = {-1, COLOR_3DLIGHT, COLOR_BTNSHADOW, -1, COLOR_BTNHIGHLIGHT, COLOR_3DLIGHT, COLOR_BTNSHADOW, -1,
                                                  COLOR_3DDKSHADOW, COLOR_3DLIGHT, COLOR_BTNSHADOW, -1, -1, COLOR_3DLIGHT, COLOR_BTNSHADOW, -1};
  static const signed char rb_inner_normal[16] = {-1, -1, -1, -1, -1, COLOR_BTNSHADOW, COLOR_BTNSHADOW, -1,
                                                  -1, COLOR_3DLIGHT, COLOR_3DLIGHT, -1, -1, -1, -1, -1};
  static const signed char rb_outer_normal[16] = {-1, COLOR_3DDKSHADOW, COLOR_BTNHIGHLIGHT, -1, COLOR_BTNSHADOW, COLOR_3DDKSHADOW, COLOR_BTNHIGHLIGHT, -1,
                                                  COLOR_3DLIGHT, COLOR_3DDKSHADOW, COLOR_BTNHIGHLIGHT, -1, -1, COLOR_3DDKSHADOW, COLOR_BTNHIGHLIGHT, -1};
  static const signed char lt_inner_soft[16] = {-1, -1, -1, -1, -1, COLOR_3DLIGHT, COLOR_3DLIGHT, -1,
                                                -1, COLOR_BTNSHADOW, COLOR_BTNSHADOW, -1, -1, -1, -1, -1};
  static const signed char lt_outer_soft[16] = {-1, COLOR_BTNHIGHLIGHT, COLOR_3DDKSHADOW, -1, COLOR_3DLIGHT, COLOR_BTNHIGHLIGHT, COLOR_3DDKSHADOW, -1,
                                                COLOR_BTNSHADOW, COLOR_BTNHIGHLIGHT, COLOR_3DDKSHADOW, -1, -1, COLOR_BTNHIGHLIGHT, COLOR_3DDKSHADOW, -1};
  const unsigned i = type & 0xF;
  int lt_inner, lt_outer, rb_inner, rb_outer;
  if (flags & BF_MONO) {
    lt_inner = rb_inner = -1;
    lt_outer = rb_outer = i ? COLOR_WINDOWFRAME : -1;
  } else if (flags & BF_FLAT) {
    lt_outer = rb_outer = i ? COLOR_BTNSHADOW : -1;
    lt_inner = rb_inner = (i & 0xC) && (i & 0x3) ? COLOR_BTNFACE : -1;
  } else if (flags & BF_SOFT) {
    lt_inner = lt_inner_soft[i], lt_outer = lt_outer_soft[i], rb_inner = rb_inner_normal[i], rb_outer = rb_outer_normal[i];
  } else {
    lt_inner = lt_inner_normal[i], lt_outer = lt_outer_normal[i], rb_inner = rb_inner_normal[i], rb_outer = rb_outer_normal[i];
  }

  Rect r = rc;
  auto draw = [&](int lt, int rb) {
    if (lt >= 0) {
      if (flags & BF_LEFT)
        vline(r.left, r.top, r.bottom, sysColor(lt));
      if (flags & BF_TOP)
        hline(r.left, r.right, r.top, sysColor(lt));
    }
    if (rb >= 0) {
      if (flags & BF_BOTTOM)
        hline(r.left, r.right, r.bottom - 1, sysColor(rb));
      if (flags & BF_RIGHT)
        vline(r.right - 1, r.top, r.bottom, sysColor(rb));
    }
    if (lt >= 0 || rb >= 0)
      r = r.inflated(flags & BF_LEFT ? -1 : 0, flags & BF_TOP ? -1 : 0, flags & BF_RIGHT ? -1 : 0, flags & BF_BOTTOM ? -1 : 0);
  };
  draw(lt_outer, rb_outer);
  draw(lt_inner, rb_inner);
  if (flags & BF_MIDDLE)
    fill(r, sysColor(flags & (BF_MONO | BF_FLAT) ? COLOR_WINDOW : COLOR_BTNFACE));
  return r;
}

void Canvas::scrollButton(const Rect &r, unsigned state) {
  const bool pushed = state & DFCS_PUSHED;
  if (state & DFCS_FLAT)
    edge(r, pushed ? BDR_SUNKENOUTER : BDR_RAISEDINNER, BF_RECT | BF_MIDDLE | BF_FLAT);
  else
    edge(r, pushed ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT | BF_MIDDLE);
  // The glyph of Marlett ('5' up, '6' down, '3' left, '4' right) at the height of the centred
  // square inside the edge, as TextOut at its top left. Measured at 6 px (the up-down buttons of
  // StartNetworkGame.png and OptionsProgram.png) and 13 px (PlayerProperties.png): a triangle of
  // (n + 2) / 4 rows with its base on the cell's centre line.
  Rect sq = r;
  const int w = r.width(), h = r.height();
  if (w < h)
    sq.top += (h - w) / 2, sq.bottom = sq.top + w;
  else if (w > h)
    sq.left += (w - h) / 2, sq.right = sq.left + h;
  sq = sq.inflated(-1, -1);
  if (pushed)
    sq = sq.offset(1, 1);
  const int n = sq.height(), depth = (n + 2) / 4, c = n / 2;
  if (depth < 1)
    return;
  const unsigned kind = state & 0xff;
  auto glyph = [&](Point o, Color col) {
    for (int i = 0; i < depth; ++i) {
      // row i from the apex: 2i + 1 pixels across, centred on c
      const int along = c - (depth - 1) + i;
      for (int j = -i; j <= i; ++j) {
        int x, y;
        switch (kind) {
        case DFCS_SCROLLUP: x = c + j, y = along; break;
        case DFCS_SCROLLLEFT: x = along, y = c + j; break;
        case DFCS_SCROLLRIGHT: x = n - 1 - along, y = c + j; break;
        default: x = c + j, y = n - 1 - along; break; // down, combo box
        }
        pixel(o.x + x, o.y + y, col);
      }
    }
  };
  if (state & DFCS_INACTIVE) {
    glyph({sq.left + 1, sq.top + 1}, sysColor(COLOR_BTNHIGHLIGHT));
    glyph({sq.left, sq.top}, sysColor(COLOR_BTNSHADOW));
  } else {
    glyph({sq.left, sq.top}, sysColor(COLOR_BTNTEXT));
  }
}

void Canvas::focusRect(const Rect &r, Color text, Color bk) {
  // PatBlt(PATINVERT) of the 50% brush on the four sides. The monochrome brush takes the text
  // color for its even pixels and the background color for the odd ones, aligned to the device
  // context (the local coordinates): black on white leaves the even pixels and inverts the odd.
  const Color x_even = text & 0xFFFFFF, x_odd = bk & 0xFFFFFF;
  auto dot = [&](int x, int y) {
    const int ax = x + origin_.x, ay = y + origin_.y;
    if (clip_.contains({ax, ay}))
      target_->row(ay)[ax] ^= ((x + y) & 1) ? x_odd : x_even;
  };
  if (r.empty())
    return;
  for (int x = r.left; x < r.right; x++) {
    dot(x, r.top);
    if (r.bottom - 1 != r.top)
      dot(x, r.bottom - 1);
  }
  for (int y = r.top + 1; y < r.bottom - 1; y++) {
    dot(r.left, y);
    if (r.right - 1 != r.left)
      dot(r.right - 1, y);
  }
}

void Canvas::invert(const Rect &r) {
  const Rect d = r.offset(origin_).intersected(clip_);
  for (int y = d.top; y < d.bottom; y++)
    for (Color *p = target_->row(y) + d.left, *end = target_->row(y) + d.right; p != end; p++)
      *p ^= 0xFFFFFF;
}

void Canvas::checker(const Rect &r, Color a, Color b) {
  const Rect d = r.offset(origin_).intersected(clip_);
  for (int y = d.top; y < d.bottom; y++)
    for (int x = d.left; x < d.right; x++)
      target_->row(y)[x] = ((x - origin_.x + y - origin_.y) & 1) ? b : a;
}

void Canvas::blit(const Image &img, int x, int y, const Rect &src) {
  const Rect s = src.intersected(img.rect());
  const Rect d = Rect::xywh(x + s.left - src.left + origin_.x, y + s.top - src.top + origin_.y, s.width(), s.height()).intersected(clip_);
  const int sx = s.left + (d.left - (x + s.left - src.left + origin_.x)), sy = s.top + (d.top - (y + s.top - src.top + origin_.y));
  for (int row = 0; row < d.height(); row++)
    std::copy(img.row(sy + row) + sx, img.row(sy + row) + sx + d.width(), target_->row(d.top + row) + d.left);
}

void Canvas::blitKeyed(const Image &img, int x, int y, const Rect &src, Color key) {
  const Rect s = src.intersected(img.rect());
  const int ox = x - src.left + origin_.x, oy = y - src.top + origin_.y;
  const Rect d = s.offset(ox, oy).intersected(clip_);
  key &= 0xFFFFFF;
  for (int ty = d.top; ty < d.bottom; ty++) {
    const Color *in = img.row(ty - oy);
    Color *out = target_->row(ty);
    for (int tx = d.left; tx < d.right; tx++)
      if ((in[tx - ox] & 0xFFFFFF) != key)
        out[tx] = in[tx - ox] | 0xFF000000;
  }
}

void Canvas::blitAlpha(const Image &img, int x, int y, const Rect &src) {
  const Rect s = src.intersected(img.rect());
  const int ox = x - src.left + origin_.x, oy = y - src.top + origin_.y;
  const Rect d = s.offset(ox, oy).intersected(clip_);
  for (int ty = d.top; ty < d.bottom; ty++) {
    const Color *in = img.row(ty - oy);
    Color *out = target_->row(ty);
    for (int tx = d.left; tx < d.right; tx++) {
      const Color c = in[tx - ox];
      const int a = alpha(c);
      if (a == 255)
        out[tx] = c;
      else if (a) {
        const Color o = out[tx];
        out[tx] = rgb((red(c) * a + red(o) * (255 - a) + 127) / 255, (green(c) * a + green(o) * (255 - a) + 127) / 255,
                      (blue(c) * a + blue(o) * (255 - a) + 127) / 255);
      }
    }
  }
}

void Canvas::stretch(const Image &img, const Rect &dst) {
  if (img.empty() || dst.width() <= 0 || dst.height() <= 0)
    return;
  const Rect full = dst.offset(origin_);
  const Rect d = full.intersected(clip_);
  const int sw = img.width(), sh = img.height(), dw = full.width(), dh = full.height();
  for (int ty = d.top; ty < d.bottom; ty++) {
    // the source pixel under the center of the target pixel (MainPage.png, NetworkOn.png)
    const Color *in = img.row((int)((int64_t)(2 * (ty - full.top) + 1) * sh / (2 * dh)));
    Color *out = target_->row(ty);
    for (int tx = d.left; tx < d.right; tx++) {
      const Color c = in[(int64_t)(2 * (tx - full.left) + 1) * sw / (2 * dw)];
      if (alpha(c))
        out[tx] = c | 0xFF000000;
    }
  }
}

void Canvas::tile(const Image &img, const Rect &r, Point org) {
  if (img.empty())
    return;
  const Rect d = r.offset(origin_).intersected(clip_);
  const int w = img.width(), h = img.height();
  for (int y = d.top; y < d.bottom; y++) {
    const int sy = (((y - origin_.y - org.y) % h) + h) % h;
    const Color *in = img.row(sy);
    Color *out = target_->row(y);
    for (int x = d.left; x < d.right; x++)
      out[x] = in[(((x - origin_.x - org.x) % w) + w) % w];
  }
}

void Canvas::fill(const Rect &r, const Brush &b) {
  if (b.kind == Brush::Solid)
    fill(r, b.color);
  else if (b.kind == Brush::Pattern && b.pattern)
    tile(*b.pattern, r, b.origin - origin_);
}

void Canvas::text(const Font &font, int x, int y, std::string_view s, Color c) { font.draw(*target_, clip_, x + origin_.x, y + origin_.y, s, c); }

// DrawText -------------------------------------------------------------------------------------

namespace {

struct TextLine {
  std::string text;
  int underline = -1; // byte offset of the mnemonic character
  int width = 0;
};

void appendCodepoint(std::string &out, uint32_t cp) {
  if (cp < 0x80)
    out += (char)cp;
  else if (cp < 0x800)
    out += (char)(0xC0 | cp >> 6), out += (char)(0x80 | (cp & 0x3F));
  else if (cp < 0x10000)
    out += (char)(0xE0 | cp >> 12), out += (char)(0x80 | (cp >> 6 & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
  else
    out += (char)(0xF0 | cp >> 18), out += (char)(0x80 | (cp >> 12 & 0x3F)), out += (char)(0x80 | (cp >> 6 & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
}

} // namespace

std::string stripMnemonic(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '&') {
      if (i + 1 < s.size() && s[i + 1] == '&')
        out += '&', i++;
      continue;
    }
    out += s[i];
  }
  return out;
}

uint32_t mnemonicOf(std::string_view s) {
  for (size_t i = 0; i + 1 < s.size(); i++) {
    if (s[i] != '&')
      continue;
    if (s[i + 1] == '&') {
      i++;
      continue;
    }
    size_t j = i + 1;
    uint32_t cp = decodeUtf8(s, j);
    if (cp < 0x80)
      cp = (uint32_t)tolower((int)cp);
    else if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7))
      cp += 0x20;
    return cp;
  }
  return 0;
}

int Canvas::drawText(const Font &font, std::string_view s, Rect &r, unsigned format, Color c) {
  const bool single = format & DT_SINGLELINE, prefix = !(format & DT_NOPREFIX), wrap = (format & DT_WORDBREAK) && !single;
  const int line_height = font.height() + (format & DT_EXTERNALLEADING ? font.metrics().external_leading : 0);
  const int tab_width = 8 * font.metrics().avg_char_width;

  // Paragraphs with the prefixes resolved
  std::vector<TextLine> paragraphs(1);
  for (size_t i = 0; i < s.size();) {
    const size_t start = i;
    uint32_t cp = decodeUtf8(s, i);
    TextLine &line = paragraphs.back();
    if (!single && (cp == '\r' || cp == '\n')) {
      if (cp == '\r' && i < s.size() && s[i] == '\n')
        i++;
      paragraphs.emplace_back();
      continue;
    }
    if (prefix && cp == '&') {
      if (i < s.size() && s[i] == '&') {
        line.text += '&';
        i++;
      } else if (i < s.size() && line.underline < 0 && !(format & DT_HIDEPREFIX))
        line.underline = (int)line.text.size();
      continue;
    }
    if (cp == '\t' && (format & DT_EXPANDTABS)) {
      line.text += '\t';
      continue;
    }
    line.text.append(s.substr(start, i - start));
  }

  auto measure = [&](const std::string &text) {
    int w = 0;
    for (size_t i = 0; i < text.size();) {
      const uint32_t cp = decodeUtf8(text, i);
      if (cp == '\t' && (format & DT_EXPANDTABS) && tab_width > 0)
        w = (w / tab_width + 1) * tab_width;
      else
        w += font.advance(cp);
    }
    return w;
  };

  // Lines: paragraphs broken at spaces to fit the width
  std::vector<TextLine> lines;
  const int max_width = r.width();
  for (TextLine &p : paragraphs) {
    if (!wrap || measure(p.text) <= max_width) {
      p.width = measure(p.text);
      lines.push_back(std::move(p));
      continue;
    }
    size_t pos = 0;
    while (pos < p.text.size() || lines.empty()) {
      // the longest run of whole words that fits; a word longer than the width stays whole
      size_t end = pos, best = std::string::npos;
      while (end < p.text.size()) {
        size_t word_end = p.text.find(' ', end);
        if (word_end == std::string::npos)
          word_end = p.text.size();
        if (measure(p.text.substr(pos, word_end - pos)) > max_width && best != std::string::npos)
          break;
        best = word_end;
        end = word_end;
        if (best != std::string::npos && measure(p.text.substr(pos, best - pos)) > max_width)
          break;
        while (end < p.text.size() && p.text[end] == ' ')
          end++;
      }
      if (best == std::string::npos)
        best = p.text.size();
      TextLine l;
      l.text = p.text.substr(pos, best - pos);
      if (p.underline >= (int)pos && p.underline < (int)best)
        l.underline = p.underline - (int)pos;
      l.width = measure(l.text);
      lines.push_back(std::move(l));
      pos = best;
      while (pos < p.text.size() && p.text[pos] == ' ')
        pos++;
      if (pos >= p.text.size())
        break;
    }
  }

  // Ellipsis at the end of a line that doesn't fit
  if ((format & DT_END_ELLIPSIS) && !lines.empty())
    for (TextLine &l : lines) {
      if (l.width <= max_width)
        continue;
      const int dots = measure("...");
      std::string t = l.text;
      while (!t.empty() && measure(t) + dots > max_width) {
        size_t k = t.size() - 1;
        while (k > 0 && ((uint8_t)t[k] & 0xC0) == 0x80)
          k--;
        t.erase(k);
      }
      l.text = t + "...";
      l.width = measure(l.text);
      if (l.underline >= (int)t.size())
        l.underline = -1;
    }

  int text_height = (int)lines.size() * line_height;
  if (format & DT_CALCRECT) {
    int widest = 0;
    for (const TextLine &l : lines)
      widest = std::max(widest, l.width);
    r.right = r.left + widest;
    r.bottom = r.top + text_height;
    return text_height;
  }

  int y = r.top;
  if (single) {
    if (format & DT_VCENTER)
      y = r.top + ((r.height() - line_height) >> 1); // rounded down (ScenarioPropertiesGame.png)
    else if (format & DT_BOTTOM)
      y = r.bottom - line_height;
  }
  const State state = save();
  if (!(format & DT_NOCLIP))
    clip(r);
  for (const TextLine &l : lines) {
    int x = r.left;
    if (format & DT_CENTER)
      x = r.left + (r.width() - l.width) / 2;
    else if (format & DT_RIGHT)
      x = r.right - l.width;
    if (l.text.find('\t') != std::string::npos) {
      // tab stops: draw the runs between tabs
      int pen = 0;
      size_t run = 0;
      for (size_t i = 0; i <= l.text.size(); i++) {
        if (i == l.text.size() || l.text[i] == '\t') {
          const std::string part = l.text.substr(run, i - run);
          text(font, x + pen, y, part, c);
          pen += measure(part);
          if (i < l.text.size() && tab_width > 0)
            pen = (pen / tab_width + 1) * tab_width;
          run = i + 1;
        }
      }
    } else
      text(font, x, y, l.text, c);
    if (l.underline >= 0) {
      size_t i = (size_t)l.underline;
      const uint32_t cp = decodeUtf8(l.text, i);
      const int ux = x + measure(l.text.substr(0, (size_t)l.underline));
      hline(ux, ux + font.advance(cp) - 1, y + font.ascent() + 1, c);
    }
    y += line_height;
  }
  restore(state);
  (void)appendCodepoint;
  return text_height;
}

} // namespace ui
