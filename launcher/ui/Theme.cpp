#include "Theme.h"

#include "Color.h"
#include "Font.h"

namespace ui {

namespace {
const Image *stone_ = nullptr, *marble_ = nullptr, *dark_marble_ = nullptr;
}

void setTheme(const Image *stone, const Image *marble, const Image *dark_marble) {
  stone_ = stone;
  marble_ = marble;
  dark_marble_ = dark_marble;
  setColorScheme(themed() ? ColorScheme::Clonk : ColorScheme::WindowsXP);
}

bool themed() { return stone_ && marble_ && dark_marble_; }

void themeStone(Canvas &c, const Rect &r, bool pushed) {
  if (r.empty())
    return;
  c.tile(*stone_, r, {r.left + (r.width() - stone_->width()) / 2, r.top + (r.height() - stone_->height()) / 2});
  c.edge(r, pushed ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT);
}

void themeMarble(Canvas &c, const Rect &r) { c.tile(*marble_, r, {0, 0}); }

void themeDarkMarble(Canvas &c, const Rect &r, Point origin) { c.tile(*dark_marble_, r, origin); }

void themeText(Canvas &c, const Font &f, const std::string &text, const Rect &r, unsigned format, bool enabled) {
  c.drawText(f, text, r.offset(1, 1), format, rgb(255, 255, 255));
  c.drawText(f, text, r, format, enabled ? rgb(0, 0, 0) : rgb(0x88, 0x88, 0x88));
}

} // namespace ui
