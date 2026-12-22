#include "Font.h"
#include "Image.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GASP_H
#include FT_MODULE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_WINFONTS_H

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ui {

namespace {

FT_Library library() {
  static FT_Library lib = [] {
    FT_Library l = nullptr;
    if (FT_Init_FreeType(&l)) {
      fprintf(stderr, "ui: FreeType could not be initialized\n");
      return (FT_Library) nullptr;
    }
    // The interpreter of FreeType 2.6 and earlier: hints like the TrueType rasterizer of Windows 9x
    FT_UInt version = 35;
    FT_Property_Set(l, "truetype", "interpreter-version", &version);
    return l;
  }();
  return lib;
}

// GDI rounding of font units scaled to 26.6 pixels
int roundPixels(FT_Long value_26_6) { return (int)((value_26_6 + 32) >> 6); }

bool smoothing_on = true;

/* Blending of smoothed text, fitted to Windows XP screenshots (black on white, white on the
   selection blue): the colors are mixed by coverage in gamma 2.321 space. Coverage 1/16 leaves
   the pixel alone. GDI's exact integer arithmetic is not known: no gamma gives all 14 levels of
   black on white (MainPage.png), the two that differ are set to the measured values. */
constexpr double TextGamma = 2.321;

struct GammaTables {
  uint8_t encode[256];
  uint8_t decode[255 * 16 + 1]; // by 16 times the mixed encoded value
  GammaTables() {
    for (int i = 0; i < 256; i++)
      encode[i] = (uint8_t)floor(255 * pow(i / 255.0, TextGamma) + 0.5);
    for (int m = 0; m <= 255 * 16; m++)
      decode[m] = (uint8_t)floor(255 * pow(m / (16.0 * 255), 1 / TextGamma) + 0.5);
    // black on white with coverage 2/16 and 9/16 (the model gives 241 and 179)
    decode[255 * 14] = 240;
    decode[255 * 7] = 178;
  }
};

const GammaTables &gammaTables() {
  static const GammaTables tables;
  return tables;
}

inline Color blendCoverage(Color dst, Color text, int k) {
  if (k >= 16)
    return text;
  if (k <= 1)
    return dst;
  const GammaTables &g = gammaTables();
  auto channel = [&](int d, int t) { return (int)g.decode[g.encode[t] * k + g.encode[d] * (16 - k)]; };
  return rgb(channel(red(dst), red(text)), channel(green(dst), green(text)), channel(blue(dst), blue(text)));
}

} // namespace

void Font::setSmoothing(bool on) { smoothing_on = on; }
bool Font::smoothing() { return smoothing_on; }

struct Font::FaceHolder {
  FT_Face face = nullptr;
  ~FaceHolder() {
    if (face)
      FT_Done_Face(face);
  }
};

Font::~Font() = default;

std::shared_ptr<Font> Font::load(const std::string &file, int height, int weight, bool underline, bool strikeout) {
  std::shared_ptr<Font> font(new Font());
  font->file_ = file;
  font->height_ = height ? height : -12;
  font->weight_ = weight;
  font->underline_ = underline;
  font->strikeout_ = strikeout;
  if (!font->open()) {
    fprintf(stderr, "ui: could not load the font %s\n", file.c_str());
    return nullptr;
  }
  return font;
}

std::shared_ptr<Font> Font::withStyle(int weight, bool underline, bool strikeout) const {
  return load(file_, height_, weight, underline, strikeout);
}

bool Font::open() {
  FT_Library lib = library();
  if (!lib)
    return false;
  face_ = std::make_unique<FaceHolder>();
  FT_Face face = nullptr;
  if (FT_New_Face(lib, file_.c_str(), 0, &face))
    return false;

  if (!FT_IS_SCALABLE(face)) {
    // Windows bitmap font: one face per size. GDI picks the one whose character height (negative
    // LOGFONT height) or cell height (positive) is closest.
    bitmap_font_ = true;
    const long faces = face->num_faces;
    int best = -1, best_diff = 1 << 30;
    for (long i = 0; i < faces; i++) {
      FT_Face f = nullptr;
      if (i == 0)
        f = face;
      else if (FT_New_Face(lib, file_.c_str(), i, &f))
        continue;
      FT_WinFNT_HeaderRec h;
      if (!FT_Get_WinFNT_Header(f, &h)) {
        const int size = height_ < 0 ? h.pixel_height - h.internal_leading : h.pixel_height;
        const int want = height_ < 0 ? -height_ : height_;
        // smaller sizes win over larger ones at the same distance, like GDI
        const int diff = size <= want ? 2 * (want - size) : 2 * (size - want) + 1;
        if (diff < best_diff)
          best_diff = diff, best = (int)i;
      }
      if (i != 0)
        FT_Done_Face(f);
    }
    if (best < 0) {
      FT_Done_Face(face);
      return false;
    }
    if (best != 0) {
      FT_Done_Face(face);
      if (FT_New_Face(lib, file_.c_str(), best, &face))
        return false;
    }
    face_index_ = best;
    face_->face = face;
    if (face->num_charmaps > 0)
      FT_Set_Charmap(face, face->charmaps[0]);
    if (face->num_fixed_sizes > 0)
      FT_Select_Size(face, 0);
    FT_WinFNT_HeaderRec h;
    FT_Get_WinFNT_Header(face, &h);
    simulate_bold_ = weight_ >= 600 && h.weight < 600;
    metrics_.height = h.pixel_height;
    metrics_.ascent = h.ascent;
    metrics_.descent = h.pixel_height - h.ascent;
    metrics_.internal_leading = h.internal_leading;
    metrics_.external_leading = h.external_leading;
    metrics_.avg_char_width = h.avg_width + (simulate_bold_ ? 1 : 0);
    metrics_.max_char_width = h.max_width + (simulate_bold_ ? 1 : 0);
    metrics_.overhang = simulate_bold_ ? 1 : 0;
    underline_pos_ = h.ascent + 1;
    underline_thickness_ = 1;
    strikeout_pos_ = h.ascent - (h.ascent - h.internal_leading) * 2 / 5;
    return true;
  }

  // TrueType: the em size from the LOGFONT height, the metrics from the OS/2 table like GDI
  face_->face = face;
  FT_Select_Charmap(face, FT_ENCODING_UNICODE);
  const TT_OS2 *os2 = (const TT_OS2 *)FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
  const TT_Postscript *post = (const TT_Postscript *)FT_Get_Sfnt_Table(face, FT_SFNT_POST);
  const long win_ascent = os2 ? os2->usWinAscent : face->ascender, win_descent = os2 ? os2->usWinDescent : -face->descender;
  int ppem = height_ < 0 ? -height_ : (int)((long)height_ * face->units_per_EM / std::max(1L, win_ascent + win_descent));
  if (ppem < 1)
    ppem = 1;
  if (FT_Set_Pixel_Sizes(face, 0, ppem))
    return false;
  // Without a gasp table GDI smooths at every size
  FT_Int gasp = FT_Get_Gasp(face, (FT_UInt)ppem);
  if (gasp == FT_GASP_NO_TABLE)
    gasp = FT_GASP_DO_GRIDFIT | FT_GASP_DO_GRAY;
  gray_ = smoothing_on && (gasp & FT_GASP_DO_GRAY);
  gridfit_ = !gray_ || (gasp & FT_GASP_DO_GRIDFIT);
  const FT_Fixed y_scale = face->size->metrics.y_scale, x_scale = face->size->metrics.x_scale;
  metrics_.ascent = roundPixels(FT_MulFix(win_ascent, y_scale));
  metrics_.descent = roundPixels(FT_MulFix(win_descent, y_scale));
  metrics_.height = metrics_.ascent + metrics_.descent;
  metrics_.internal_leading = metrics_.height - ppem;
  if (const TT_HoriHeader *hhea = (const TT_HoriHeader *)FT_Get_Sfnt_Table(face, FT_SFNT_HHEA)) {
    const long ext = (long)hhea->Line_Gap - ((win_ascent + win_descent) - (hhea->Ascender - hhea->Descender));
    metrics_.external_leading = std::max(0, roundPixels(FT_MulFix(ext, y_scale)));
  }
  const bool face_bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0 || (os2 && os2->usWeightClass >= 600);
  simulate_bold_ = weight_ >= 600 && !face_bold;
  metrics_.avg_char_width = os2 ? roundPixels(FT_MulFix(os2->xAvgCharWidth, x_scale)) : ppem / 2;
  metrics_.max_char_width = roundPixels(FT_MulFix(face->bbox.xMax - face->bbox.xMin, x_scale));
  metrics_.overhang = simulate_bold_ ? 1 : 0;
  if (simulate_bold_)
    metrics_.avg_char_width++, metrics_.max_char_width++;
  if (post) {
    underline_pos_ = metrics_.ascent - roundPixels(FT_MulFix(post->underlinePosition, y_scale));
    underline_thickness_ = std::max(1, roundPixels(FT_MulFix(post->underlineThickness, y_scale)));
  } else {
    underline_pos_ = metrics_.ascent + 1;
  }
  strikeout_pos_ = os2 ? metrics_.ascent - roundPixels(FT_MulFix(os2->yStrikeoutPosition, y_scale)) : metrics_.ascent * 2 / 3;
  return true;
}

namespace {

// Pixels where FreeType's black and white scan conversion differs from GDI's, found in the
// screenshots: family, style, pixels per em, character, the pixel in the glyph bitmap, set or not
struct GlyphFix {
  const char *family, *style;
  int ppem;
  uint32_t cp;
  int x, y;
  bool on;
};
const GlyphFix glyph_fixes[] = {
    // Comic Sans 'V' at 12 pixels: GDI leaves out the right pixel of the row above the tip
    // (MainPage.png "Funnel Valley", DeveloperView.png "View:")
    {"Comic Sans MS", "Regular", 12, 'V', 4, 7, false},
};

} // namespace

const Font::Glyph &Font::glyph(uint32_t cp) const {
  auto it = glyphs_.find(cp);
  if (it != glyphs_.end())
    return it->second;
  Glyph g;
  FT_Face face = face_->face;
  FT_UInt index;
  if (bitmap_font_) {
    FT_WinFNT_HeaderRec h;
    int byte = toWindows1252(cp);
    if (!FT_Get_WinFNT_Header(face, &h) && (byte < h.first_char || byte > h.last_char))
      byte = h.first_char + h.default_char;
    index = FT_Get_Char_Index(face, (FT_ULong)byte);
  } else
    index = FT_Get_Char_Index(face, cp);
  if (gray_) {
    // The hinted outline at 4x4 scan converted in black and white, 16 samples per pixel
    if (!FT_Load_Glyph(face, index, FT_LOAD_NO_BITMAP | (gridfit_ ? FT_LOAD_TARGET_MONO : FT_LOAD_NO_HINTING))) {
      FT_Outline *outline = &face->glyph->outline;
      g.advance = (int)((face->glyph->advance.x + 32) >> 6);
      for (int i = 0; i < outline->n_points; i++)
        outline->points[i].x *= 4, outline->points[i].y *= 4;
      FT_BBox box;
      FT_Outline_Get_CBox(outline, &box);
      // pixels covered, in whole pixels of the unscaled grid
      const int px0 = (int)floor((box.xMin >> 6) / 4.0), px1 = (int)ceil(((box.xMax + 63) >> 6) / 4.0);
      const int py0 = (int)floor((box.yMin >> 6) / 4.0), py1 = (int)ceil(((box.yMax + 63) >> 6) / 4.0);
      if (px1 > px0 && py1 > py0) {
        FT_Bitmap bm;
        memset(&bm, 0, sizeof bm);
        bm.width = (unsigned)(px1 - px0) * 4;
        bm.rows = (unsigned)(py1 - py0) * 4;
        bm.pitch = (int)(bm.width + 7) / 8;
        bm.pixel_mode = FT_PIXEL_MODE_MONO;
        bm.num_grays = 2;
        std::vector<uint8_t> buffer((size_t)bm.pitch * bm.rows, 0);
        bm.buffer = buffer.data();
        FT_Outline_Translate(outline, -px0 * 4 * 64, -py0 * 4 * 64);
        FT_Outline_Get_Bitmap(library(), outline, &bm);
        g.left = px0;
        g.top = py1;
        g.width = px1 - px0;
        g.height = py1 - py0;
        g.bits.assign((size_t)g.width * g.height, 0);
        for (unsigned y = 0; y < bm.rows; y++) {
          const uint8_t *src = bm.buffer + (size_t)y * bm.pitch;
          uint8_t *dst = g.bits.data() + (size_t)(y / 4) * g.width;
          for (unsigned x = 0; x < bm.width; x++)
            if (src[x >> 3] >> (7 - (x & 7)) & 1)
              dst[x / 4]++;
        }
      }
    }
  } else if (!FT_Load_Glyph(face, index, FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME)) {
    const FT_GlyphSlot slot = face->glyph;
    const FT_Bitmap &bm = slot->bitmap;
    g.left = slot->bitmap_left;
    g.top = slot->bitmap_top;
    g.width = (int)bm.width;
    g.height = (int)bm.rows;
    g.advance = (int)((slot->advance.x + 32) >> 6);
    g.bits.assign((size_t)g.width * g.height, 0);
    for (int y = 0; y < g.height; y++) {
      const uint8_t *src = bm.buffer + (bm.pitch >= 0 ? y * bm.pitch : (g.height - 1 - y) * -bm.pitch);
      for (int x = 0; x < g.width; x++) {
        const bool on = bm.pixel_mode == FT_PIXEL_MODE_MONO ? (src[x >> 3] >> (7 - (x & 7)) & 1) : src[x] >= 128;
        g.bits[(size_t)y * g.width + x] = on ? 16 : 0;
      }
    }
    if (!bitmap_font_ && face->family_name && face->style_name)
      for (const GlyphFix &f : glyph_fixes)
        if (f.cp == cp && f.ppem == face->size->metrics.y_ppem && !strcmp(f.family, face->family_name) &&
            !strcmp(f.style, face->style_name) && f.x < g.width && f.y < g.height)
          g.bits[(size_t)f.y * g.width + f.x] = f.on ? 16 : 0;
  }
  if (simulate_bold_)
    g.advance++;
  return glyphs_.emplace(cp, std::move(g)).first->second;
}

int Font::advance(uint32_t cp) const { return glyph(cp).advance; }

int Font::textWidth(std::string_view s) const {
  int w = 0;
  for (size_t i = 0; i < s.size();)
    w += glyph(decodeUtf8(s, i)).advance;
  return w;
}

void Font::draw(Image &target, const Rect &clip_in, int x, int y, std::string_view s, Color color) const {
  const Rect clip = clip_in.intersected(target.rect());
  if (clip.empty())
    return;
  const int baseline = y + metrics_.ascent;
  int pen = x;
  for (size_t i = 0; i < s.size();) {
    const Glyph &g = glyph(decodeUtf8(s, i));
    const int gx = pen + g.left, gy = baseline - g.top;
    for (int row = 0; row < g.height; row++) {
      const int py = gy + row;
      if (py < clip.top || py >= clip.bottom)
        continue;
      Color *dst = target.row(py);
      const uint8_t *bits = g.bits.data() + (size_t)row * g.width;
      for (int col = 0; col < g.width; col++) {
        const int k = bits[col];
        if (k <= 1)
          continue;
        for (int dx = 0; dx <= (simulate_bold_ ? 1 : 0); dx++) {
          const int px = gx + col + dx;
          if (px >= clip.left && px < clip.right)
            dst[px] = blendCoverage(dst[px], color, k);
        }
      }
    }
    pen += g.advance;
  }
  auto line = [&](int ly, int thickness) {
    for (int t = 0; t < thickness; t++) {
      const int py = ly + t;
      if (py < clip.top || py >= clip.bottom)
        continue;
      for (int px = std::max(x, clip.left); px < std::min(pen, clip.right); px++)
        target.row(py)[px] = color;
    }
  };
  if (underline_)
    line(y + underline_pos_, underline_thickness_);
  if (strikeout_)
    line(y + strikeout_pos_, underline_thickness_);
}

// Text encodings -------------------------------------------------------------------------------

namespace {
// Windows-1252 0x80-0x9F (0: undefined)
const uint16_t cp1252_high[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                  0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                  0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};
} // namespace

uint32_t decodeUtf8(std::string_view s, size_t &i) {
  const uint8_t c = (uint8_t)s[i];
  auto cont = [&](size_t k) { return i + k < s.size() && ((uint8_t)s[i + k] & 0xC0) == 0x80; };
  if (c < 0x80) {
    i++;
    return c;
  }
  if (c >= 0xC2 && c < 0xE0 && cont(1)) {
    const uint32_t cp = (c & 0x1Fu) << 6 | ((uint8_t)s[i + 1] & 0x3F);
    i += 2;
    return cp;
  }
  if (c >= 0xE0 && c < 0xF0 && cont(1) && cont(2)) {
    const uint32_t cp = (c & 0x0Fu) << 12 | ((uint8_t)s[i + 1] & 0x3Fu) << 6 | ((uint8_t)s[i + 2] & 0x3F);
    if (cp >= 0x800) {
      i += 3;
      return cp;
    }
  }
  if (c >= 0xF0 && c < 0xF5 && cont(1) && cont(2) && cont(3)) {
    const uint32_t cp = (c & 0x07u) << 18 | ((uint8_t)s[i + 1] & 0x3Fu) << 12 | ((uint8_t)s[i + 2] & 0x3Fu) << 6 | ((uint8_t)s[i + 3] & 0x3F);
    if (cp >= 0x10000 && cp < 0x110000) {
      i += 4;
      return cp;
    }
  }
  // Not UTF-8: a Windows-1252 byte
  i++;
  return c >= 0x80 && c < 0xA0 && cp1252_high[c - 0x80] ? cp1252_high[c - 0x80] : c;
}

int toWindows1252(uint32_t cp) {
  if (cp < 0x80 || (cp >= 0xA0 && cp < 0x100))
    return (int)cp;
  for (int i = 0; i < 32; i++)
    if (cp1252_high[i] == cp)
      return 0x80 + i;
  return '?';
}

std::string fromWindows1252(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (unsigned char c : s) {
    uint32_t cp = c >= 0x80 && c < 0xA0 && cp1252_high[c - 0x80] ? cp1252_high[c - 0x80] : c;
    if (cp < 0x80)
      out += (char)cp;
    else if (cp < 0x800)
      out += (char)(0xC0 | cp >> 6), out += (char)(0x80 | (cp & 0x3F));
    else
      out += (char)(0xE0 | cp >> 12), out += (char)(0x80 | (cp >> 6 & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
  }
  return out;
}

} // namespace ui
