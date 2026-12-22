/* 32-bit images (0xAARRGGBB): the resources (BMP, PNG), the windows' contents, offscreen renders. */

#pragma once

#include "Color.h"
#include "Geometry.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace ui {

class Image {
public:
  Image() = default;
  Image(int width, int height, Color fill = 0);

  int width() const { return width_; }
  int height() const { return height_; }
  Size size() const { return {width_, height_}; }
  Rect rect() const { return {0, 0, width_, height_}; }
  bool empty() const { return width_ <= 0 || height_ <= 0; }

  Color *row(int y) { return pixels_.data() + (size_t)y * width_; }
  const Color *row(int y) const { return pixels_.data() + (size_t)y * width_; }
  Color pixel(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_ ? row(y)[x] : 0; }
  void setPixel(int x, int y, Color c) {
    if (x >= 0 && y >= 0 && x < width_ && y < height_)
      row(y)[x] = c;
  }
  Color *data() { return pixels_.data(); }
  const Color *data() const { return pixels_.data(); }

  void fill(Color c);
  Image copy(const Rect &r) const;
  // Pixels of the color key become transparent (alpha 0)
  void makeTransparent(Color key);

  // BMP (1, 4, 8, 16, 24, 32 bit, RLE4/8) or PNG, by content. Empty if it can't be decoded.
  static Image decode(const uint8_t *data, size_t size);
  static Image decode(const std::vector<uint8_t> &data) { return decode(data.data(), data.size()); }
  static Image load(const std::string &path);
  // The tEXt chunks of a PNG (keyword, text)
  static std::vector<std::pair<std::string, std::string>> pngText(const std::vector<uint8_t> &data);
  // RGBA PNG
  std::vector<uint8_t> encodePng() const;
  bool savePng(const std::string &path) const;

private:
  int width_ = 0, height_ = 0;
  std::vector<Color> pixels_;
};

// Whole file, empty if it can't be read
std::vector<uint8_t> readFile(const std::string &path);

} // namespace ui
