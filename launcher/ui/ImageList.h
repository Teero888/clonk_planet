/* Image lists of comctl32: equally sized images with a mask, drawn transparently. The original
   creates its lists with ILC_COLOR16 | ILC_MASK, which stores the images with 5 bits per channel. */

#pragma once

#include "Canvas.h"

#include <vector>

namespace ui {

class ImageList {
public:
  // color16: store the images like an ILC_COLOR16 list (RGB555)
  ImageList(int cx, int cy, bool color16 = true);

  int width() const { return cx_; }
  int height() const { return cy_; }
  int count() const { return (int)images_.size(); }

  // ImageList_AddMasked: cuts the bitmap into images of the list's width, pixels of the mask
  // color are transparent. Returns the index of the first new image, -1 if none fit.
  int addMasked(const Image &bitmap, Color mask);
  // ImageList_Add without a mask (alpha 0 is transparent)
  int add(const Image &image);
  void remove(int index);
  void clear() { images_.clear(); }
  const Image &image(int index) const { return images_[index]; }

  // ImageList_Draw(ILD_NORMAL)
  void draw(Canvas &c, int index, int x, int y) const;
  // ILD_SELECTED / ILD_FOCUS: the image blended half with a color, like selected list items
  void drawBlended(Canvas &c, int index, int x, int y, Color blend) const;

private:
  Color store(Color c) const;
  int cx_, cy_;
  bool color16_;
  std::vector<Image> images_; // alpha 0 where the mask is set
};

} // namespace ui
