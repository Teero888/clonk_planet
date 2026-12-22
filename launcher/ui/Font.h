/* Fonts rendered like GDI: TrueType hinted by FreeType's v35 bytecode interpreter (the glyphs of the
   Windows rasterizer), Windows bitmap fonts (.fon), GDI's simulated bold for faces without one, and
   the "standard" font smoothing of Windows 2000/XP: where a font's gasp table asks for grayscale,
   the hinted outline is scan converted at 4x4 and each pixel gets one of 17 coverage levels,
   blended with gamma 2.3. Sizes are LOGFONT heights: negative for the character height (the em
   size in pixels), positive for the cell height. */

#pragma once

#include "Color.h"
#include "Geometry.h"

#include <memory>
#include <stdint.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ui {

class Image;

// TEXTMETRIC
struct FontMetrics {
  int height = 0;  // tmHeight: ascent + descent
  int ascent = 0;  // baseline below the top of the cell
  int descent = 0;
  int internal_leading = 0;
  int external_leading = 0;
  int avg_char_width = 0;
  int max_char_width = 0;
  int overhang = 0; // simulated bold
};

class Font {
public:
  // file: .ttf, .otf or .fon. weight: 400 regular, 700 bold (simulated if the face is not bold).
  static std::shared_ptr<Font> load(const std::string &file, int height, int weight = 400, bool underline = false, bool strikeout = false);
  // The same face in a different style
  std::shared_ptr<Font> withStyle(int weight, bool underline, bool strikeout = false) const;
  ~Font();
  Font(const Font &) = delete;
  Font &operator=(const Font &) = delete;

  const FontMetrics &metrics() const { return metrics_; }
  int height() const { return metrics_.height; }
  int ascent() const { return metrics_.ascent; }
  bool bold() const { return weight_ >= 600; }
  bool underline() const { return underline_; }
  const std::string &file() const { return file_; }
  // A raster font (.fon: MS Sans Serif), not a scalable one
  bool isBitmap() const { return bitmap_font_; }
  int logicalHeight() const { return height_; }
  int weight() const { return weight_; }

  // Advance of a character (GetCharWidth32)
  int advance(uint32_t codepoint) const;
  // GetTextExtentPoint32: the advances plus the overhang of simulated bold
  int textWidth(std::string_view utf8) const;
  // Draws text with the top of its cell at y (TA_TOP | TA_LEFT), clipped to clip (target coordinates)
  void draw(Image &target, const Rect &clip, int x, int y, std::string_view utf8, Color color) const;

  // Standard font smoothing (the default of Windows XP, which the reference screenshots show).
  // Off: every glyph black and white, as on Windows 98. Applies to fonts loaded afterwards.
  static void setSmoothing(bool on);
  static bool smoothing();

private:
  struct Glyph {
    int left = 0, top = 0, width = 0, height = 0; // bitmap position relative to the pen at the baseline
    int advance = 0;
    std::vector<uint8_t> bits; // coverage per pixel, 0..16
  };
  Font() = default;
  const Glyph &glyph(uint32_t codepoint) const;
  bool open();

  std::string file_;
  int height_ = 0, weight_ = 400;
  bool underline_ = false, strikeout_ = false;
  bool bitmap_font_ = false, simulate_bold_ = false;
  bool gray_ = false, gridfit_ = true; // from the gasp table at this size
  int face_index_ = 0;
  struct FaceHolder;
  std::unique_ptr<FaceHolder> face_;
  FontMetrics metrics_;
  int underline_pos_ = 0, underline_thickness_ = 1, strikeout_pos_ = 0;
  mutable std::unordered_map<uint32_t, Glyph> glyphs_;
};

// Next code point of UTF-8 text (invalid bytes as Windows-1252), advancing i
uint32_t decodeUtf8(std::string_view s, size_t &i);
// Windows-1252 byte of a code point, '?' if it has none
int toWindows1252(uint32_t cp);
std::string fromWindows1252(std::string_view s);

} // namespace ui
