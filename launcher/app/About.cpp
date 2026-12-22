#include "About.h"

#include "Res.h"

using namespace ui;

namespace {
constexpr int BMP_ABOUT = 1000, BMP_CREDITS = 1010;
}

PictureDialog::PictureDialog(Window *owner, int bitmap, const std::string &text)
    : Window(res::bitmap(bitmap).size(), res::str(50516), owner), bitmap_(bitmap), text_(text) {
  setBorderless(true);
}

void PictureDialog::paint(Canvas &c) {
  c.blit(res::bitmap(bitmap_), 0, 0);
  // AboutDlg::OnPaint: the version centered in the bottom 30 pixels, white with a black shadow
  const Rect r(0, height() - 30, width(), height());
  const std::shared_ptr<Font> font = res::sysFont(true);
  c.drawText(*font, text_, r.offset(2, 2), DT_CENTER | DT_NOPREFIX, rgb(0, 0, 0));
  c.drawText(*font, text_, r, DT_CENTER | DT_NOPREFIX, rgb(255, 255, 255));
}

// AboutDlg::OnInitDialog: the file versions of the launcher and of the engine
std::string aboutText() { return res::format(50360, {"4.65", "4.65"}); }

void showAbout(Window *owner) { PictureDialog(owner, BMP_ABOUT, aboutText()).exec(); }
void showCredits(Window *owner) { PictureDialog(owner, BMP_CREDITS, "").exec(); }
