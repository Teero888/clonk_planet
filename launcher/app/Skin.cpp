#include "Skin.h"

#include "Edit.h"
#include "ImageList.h"
#include "Trackbar.h"
#include "Res.h"
#include "Sound.h"

namespace skin {

using namespace ui;

void paintMarble(Canvas &c, const Rect &r, int bitmap) { c.tile(res::bitmap(bitmap), r, {0, 0}); }

void skinControls(Widget *parent) {
  for (Widget *w : parent->children()) {
    Control *c = dynamic_cast<Control *>(w);
    if (!c)
      continue;
    Button *b = dynamic_cast<Button *>(c);
    // everything in the frontend font but the group frames, whose line is half the template
    // font's height down (PopupOriginalFileDeletion.png)
    if (!b || b->type() != BS_GROUPBOX)
      c->setFont(res::feFont());
    if (b) {
      if (b->isPush()) {
        skinButton(b);
      } else {
        b->setTransparent();
        skinCheckSounds(b);
      }
    } else if (dynamic_cast<Static *>(c) || dynamic_cast<Trackbar *>(c)) {
      // the hollow brush of WM_CTLCOLORSTATIC (the trackbar asks for it too)
      c->setTransparent();
    } else if (auto *t = dynamic_cast<TabControl *>(c)) {
      skinTabControl(t);
    }
  }
}

void skinTabControl(TabControl *t) {
  if (!t)
    return;
  t->setFont(res::feFont());
  t->setTransparent();
  t->setStyle(t->style() | TCS_OWNERDRAWFIXED);
  t->onDrawItem = [t](Canvas &c, const Rect &r, int index, bool selected) {
    // the whole marble stretched over the item (ScenarioPropertiesGame.png)
    c.stretch(res::bitmap(BMP_MARBLE), r);
    // centred, a white copy one pixel to the lower right
    const Rect tr = selected ? Rect(r.left, r.top + 1, r.right, t->paneTop() + 1) : Rect(r.left, r.top + 2, r.right, r.bottom + 1);
    const unsigned format = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    const std::string &text = t->item(index).text;
    const ImageList *images = t->imageList();
    const int image = t->item(index).image;
    if (images && image >= 0 && image < images->count()) {
      // the icon and the text centred together, 3 pixels apart (the item width of the tab control)
      const int tw = t->font().textWidth(text);
      const int x = tr.left + (tr.width() - (images->width() + 3 + tw)) / 2;
      images->draw(c, image, x, tr.top + (tr.height() - images->height()) / 2);
      const Rect text_rect(x + images->width() + 3, tr.top, tr.right, tr.bottom);
      const unsigned left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
      c.drawText(t->font(), text, text_rect.offset(1, 1), left, rgb(255, 255, 255));
      c.drawText(t->font(), text, text_rect, left, rgb(0, 0, 0));
      return;
    }
    c.drawText(t->font(), text, tr.offset(1, 1), format, rgb(255, 255, 255));
    c.drawText(t->font(), text, tr, format, rgb(0, 0, 0));
  };
}

void drawButton(Canvas &c, const Button &b) {
  // the skinned button's DrawItem (0x401060)
  const Rect r = b.rect();
  const bool down = b.isPressed();
  // the texture centered on the button (C division, toward zero)
  const Image &tex = res::bitmap(BMP_BUTTON);
  c.tile(tex, r, {(r.width() - tex.width()) / 2, (r.height() - tex.height()) / 2});
  c.edge(r, down ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT);
  // a white shadow one pixel to the lower right; pressed, both move one pixel
  const Rect tr = down ? r.offset(1, 1) : r;
  const unsigned format = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
  c.drawText(b.font(), b.text(), tr.offset(1, 1), format, rgb(255, 255, 255));
  c.drawText(b.font(), b.text(), tr, format, b.isEnabled() ? rgb(0, 0, 0) : rgb(0x88, 0x88, 0x88));
  if (b.hasFocus())
    // the DC's background color is the button face (PopupOriginalFileDeletion.png)
    c.focusRect(r.inflated(-3, -3), rgb(0, 0, 0), sysColor(COLOR_BTNFACE));
}

void skinButton(Button *b) {
  if (!b)
    return;
  b->setStyle((b->style() & ~BS_TYPEMASK) | BS_OWNERDRAW);
  b->setFont(res::feFont());
  b->onDraw = [](Canvas &c, const Button &btn) { drawButton(c, btn); };
  // the class loads wave 7002 (0x401060) and plays it when pressed
  b->onPress = [] { sound::playWave(7002); };
}

void skinCheckSounds(Button *b) {
  if (!b)
    return;
  // check box class 0x402a00: 7000 checked, 7001 unchecked; radio button class 0x402bc0: 7005
  if (b->type() == BS_AUTORADIOBUTTON || b->type() == BS_RADIOBUTTON)
    b->onFeedback = [] { sound::playWave(7005); };
  else if (b->type() == BS_AUTOCHECKBOX || b->type() == BS_CHECKBOX || b->type() == BS_AUTO3STATE)
    b->onFeedback = [b] { sound::playWave(b->checkState() ? 7000 : 7001); };
}

} // namespace skin
