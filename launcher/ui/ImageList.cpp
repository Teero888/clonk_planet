#include "ImageList.h"

namespace ui {

ImageList::ImageList(int cx, int cy, bool color16) : cx_(cx), cy_(cy), color16_(color16) {}

Color ImageList::store(Color c) const {
  if (!color16_)
    return c | 0xFF000000;
  // 5 bits per channel, expanded like a 16 bit DIB is read back (v << 3 | v >> 2)
  auto q = [](int v) { return ((v >> 3) << 3) | (v >> 5); };
  return rgb(q(red(c)), q(green(c)), q(blue(c)));
}

int ImageList::addMasked(const Image &bitmap, Color mask) {
  if (bitmap.empty() || cx_ <= 0)
    return -1;
  const int n = bitmap.width() / cx_;
  if (n <= 0)
    return -1;
  const int first = count();
  for (int i = 0; i < n; i++) {
    Image img(cx_, cy_, 0);
    for (int y = 0; y < cy_ && y < bitmap.height(); y++)
      for (int x = 0; x < cx_; x++) {
        const Color p = bitmap.pixel(i * cx_ + x, y);
        img.row(y)[x] = (p & 0xFFFFFF) == (mask & 0xFFFFFF) ? 0 : store(p);
      }
    images_.push_back(std::move(img));
  }
  return first;
}

int ImageList::add(const Image &image) {
  if (image.empty())
    return -1;
  const int first = count();
  const int n = std::max(1, image.width() / cx_);
  for (int i = 0; i < n; i++) {
    Image img(cx_, cy_, 0);
    for (int y = 0; y < cy_ && y < image.height(); y++)
      for (int x = 0; x < cx_ && i * cx_ + x < image.width(); x++) {
        const Color p = image.pixel(i * cx_ + x, y);
        img.row(y)[x] = alpha(p) ? store(p) : 0;
      }
    images_.push_back(std::move(img));
  }
  return first;
}

void ImageList::remove(int index) {
  if (index >= 0 && index < count())
    images_.erase(images_.begin() + index);
}

void ImageList::draw(Canvas &c, int index, int x, int y) const {
  if (index < 0 || index >= count())
    return;
  const Image &img = images_[index];
  for (int row = 0; row < cy_; row++)
    for (int col = 0; col < cx_; col++) {
      const Color p = img.row(row)[col];
      if (alpha(p))
        c.pixel(x + col, y + row, p);
    }
}

void ImageList::drawBlended(Canvas &c, int index, int x, int y, Color blend) const {
  if (index < 0 || index >= count())
    return;
  const Image &img = images_[index];
  for (int row = 0; row < cy_; row++)
    for (int col = 0; col < cx_; col++) {
      const Color p = img.row(row)[col];
      if (!alpha(p))
        continue;
      // ILD_BLEND50 on Windows XP: the average in the list's color depth
      // (ObjectSelectionSymbols.png)
      const int s = color16_ ? 3 : 0;
      auto mix = [s](int a, int b) { return ((a >> s >> 1) + (b >> s >> 1)) << s; };
      c.pixel(x + col, y + row, store(rgb(mix(red(p), red(blend)), mix(green(p), green(blend)), mix(blue(p), blue(blend)))));
    }
}

} // namespace ui
