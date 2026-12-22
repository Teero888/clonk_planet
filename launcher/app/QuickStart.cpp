#include "QuickStart.h"
#include "Theme.h"

#include "GroupEdit.h"
#include "GroupFile.h"
#include "Help.h"
#include "Launcher.h"
#include "Res.h"
#include "RichEdit.h"
#include "Skin.h"
#include "Sound.h"
#include "TextDoc.h"

#include <algorithm>

using namespace ui;

namespace {

constexpr int IDC_HELP = 9, IDC_UP = 2034, IDC_NEXT = 2061, IDC_PREV = 2053, IDC_DONTSHOW = 2081, IDC_DESC = 2221;
constexpr int BMP_BACKGROUND = 1021, BMP_LOGO = 1035, BMP_PICTURES = 1024;
constexpr int WAVE_CLICK = 7005, WAVE_HOVER = 7009;

// the pictures of the main page and the slots of a folder page (ctor 0x424e60)
const Rect MAIN_RECTS[3] = {{45, 60, 195, 175}, {200, 60, 350, 175}, {355, 60, 505, 175}};
const Rect SLOT_RECTS[3] = {{45, 25, 195, 140}, {200, 25, 350, 140}, {355, 25, 505, 140}};

// A BS_BITMAP push button: the black glyph of the bitmap on stone, with a white shadow
void drawBitmapButton(Canvas &c, const Button &b, int bitmap) {
  const Rect r = b.rect();
  const bool down = b.isPressed();
  ui::themeStone(c, r, down);
  const Image &img = res::bitmap(bitmap);
  const Point at((r.width() - img.width()) / 2 + down, (r.height() - img.height()) / 2 + down);
  const Canvas::State state = c.save();
  c.clip(r.inflated(-2, -2));
  for (int shadow = 1; shadow >= 0; shadow--)
    for (int y = 0; y < img.height(); y++)
      for (int x = 0; x < img.width(); x++)
        if ((img.pixel(x, y) & 0xFFFFFF) == 0)
          c.pixel(at.x + x + shadow, at.y + y + shadow, shadow ? rgb(255, 255, 255) : rgb(0, 0, 0));
  c.restore(state);
  if (b.hasFocus() && b.window()->focusCues())
    c.focusRect(r.inflated(-3, -3), rgb(0, 0, 0), sysColor(COLOR_BTNFACE));
}

bool isGerman() { return !res::english(); }

} // namespace

QuickStartDialog::QuickStartDialog(Window *owner) : ClonkDialog(3025, owner) {
  setTitle(res::str(50516));
  setBorderless(true);
  // OnInitDialog (0x4253c0): the size of the background, the controls at their pixels
  setClientSize(res::bitmap(BMP_BACKGROUND).size());
  const struct {
    int id, bitmap;
    Rect rect;
  } buttons[] = {{IDC_UP, 1001, Rect::xywh(22, 25, 18, 18)},     {IDC_PREV, 1004, Rect::xywh(22, 122, 18, 18)},
                 {IDC_NEXT, 1005, Rect::xywh(510, 122, 18, 18)}, {IDCANCEL, 1002, Rect::xywh(527, 7, 17, 14)},
                 {IDC_HELP, 1003, Rect::xywh(508, 7, 17, 14)}};
  for (const auto &b : buttons) {
    Button *btn = button(b.id);
    btn->setGeometry(b.rect);
    btn->onPress = nullptr;
    btn->onDraw = [bitmap = b.bitmap](Canvas &c, const Button &self) { drawBitmapButton(c, self, bitmap); };
  }
  button(IDC_PREV)->onClick = [this] { scroll(-1); };
  button(IDC_NEXT)->onClick = [this] { scroll(1); };
  button(IDC_UP)->onClick = [this] { back(); };
  button(IDC_HELP)->onClick = [this] { help::showContents(this); };
  button(IDC_DONTSHOW)->setText(res::str(50013));
  button(IDC_DONTSHOW)->setGeometry(Rect::xywh(144, 368, 325, 24));
  item(IDOK)->hide(); // "Menu system"
  for (int id : {2310, 2311, 2312})
    item(id)->hide(); // their pictures and frames are painted by the dialog
  desc_ = item<RichEdit>(IDC_DESC);
  desc_->setGeometry(Rect::xywh(45, 150, 460, 200));
  desc_->hide();
  updateButtons();
  hideFocusCues();
  setFocusWidget(button(IDC_DONTSHOW));
}

QuickStartDialog::~QuickStartDialog() {
  // OnDestroy (0x426c00)
  if (button(IDC_DONTSHOW)->isChecked()) {
    launcher::setCfg("Explorer\\ShowQuickStart", "0");
    launcher::saveConfig();
  }
}

bool QuickStartDialog::enabled() {
  return launcher::cfg("Explorer\\ShowQuickStart", "1") != "0" &&
         !(launcher::developerMode() && launcher::cfg("Explorer\\Mode", "0") == "1");
}

bool QuickStartDialog::dialogKey(const KeyEvent &e) {
  // Enter without a focused push button: the hidden "Menu system" button, IDOK
  if (e.key == VK_RETURN) {
    if (Button *b = dynamic_cast<Button *>(focusWidget()); b && b->isPush() && b->isVisible())
      b->click();
    else
      endModal(IDOK);
    return true;
  }
  return ClonkDialog::dialogKey(e);
}

void QuickStartDialog::paint(Canvas &c) {
  c.blit(res::bitmap(BMP_BACKGROUND), 0, 0);
  if (items_.empty()) {
    c.blit(res::bitmap(BMP_LOGO - isGerman()), 110, 10);
    for (int i = 0; i < 3; ++i)
      c.blit(res::bitmap(BMP_PICTURES + i * 2 + (hover_ == i + 1)), MAIN_RECTS[i].left, MAIN_RECTS[i].top);
    // Tutorial Mouse Control, Tutorial Keyboard Control, Easy Worlds
    static const int TEXTS[3] = {1033, 1031, 1023};
    if (hover_)
      c.blit(res::bitmap(TEXTS[hover_ - 1] - isGerman()), 110, 175);
  }
  // a folder without scenarios leaves the empty statics on the main page
  if (!statics_visible_)
    return;
  for (int i = 0; i < 3; ++i) {
    if (!items_.empty())
      c.blit(slot_images_[i], SLOT_RECTS[i].left, SLOT_RECTS[i].top);
    if (frames_[i] == 3) {
      // WS_EX_DLGMODALFRAME: a raised edge and a pixel of the button face
      c.edge(SLOT_RECTS[i], EDGE_RAISED, BF_RECT);
      c.frame(SLOT_RECTS[i].inflated(-2, -2), sysColor(COLOR_BTNFACE));
    } else if (frames_[i] == 2) {
      c.edge(SLOT_RECTS[i], EDGE_SUNKEN, BF_RECT);
    }
  }
}

const QuickStartDialog::Entry *QuickStartDialog::entryAt(int index) const {
  return index >= 0 && index < (int)items_.size() ? &items_[(size_t)index] : nullptr;
}

// what the dialog paints below a static: the background and the scenario's picture
Image QuickStartDialog::slotBase(int slot) const {
  const Rect &r = SLOT_RECTS[slot];
  Image img = res::bitmap(BMP_BACKGROUND).copy(r);
  if (const Entry *e = entryAt(first_ + slot))
    Canvas(img).stretch(e->info.picture, img.rect());
  return img;
}

void QuickStartDialog::repaintSlots() {
  for (int i = 0; i < 3; ++i)
    slot_images_[i] = slotBase(i);
  update();
}

// FUN_00425ec0: the static under the mouse gets WS_EX_DLGMODALFRAME (3 pixels), the others
// WS_EX_CLIENTEDGE (2 pixels). SetWindowPos moves the pixels of the client area along with its
// corner, so the picture stays a pixel off until the next repaint (as in the screenshots).
void QuickStartDialog::setFrames(int hover) {
  for (int i = 0; i < 3; ++i) {
    const int from = frames_[i], to = hover == i + 1 ? 3 : 2;
    frames_[i] = to;
    if (from == to || !statics_visible_)
      continue;
    const Image before = slot_images_[i];
    const Rect full = before.rect(), client = full.inflated(-to, -to);
    slot_images_[i] = slotBase(i);
    Canvas c(slot_images_[i]);
    c.clip(client);
    c.blit(before, client.left, client.top, full.inflated(-from, -from));
  }
}

// FUN_004257a0: the right and bottom edges count
int QuickStartDialog::hitTest(Point p) const {
  int hit = 0;
  for (int i = 0; i < 3; ++i) {
    const Rect &r = items_.empty() ? MAIN_RECTS[i] : SLOT_RECTS[i];
    if (p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom)
      hit = i + 1;
  }
  return hit;
}

void QuickStartDialog::mouseMove(const MouseEvent &e) {
  // OnMousemove (0x425700)
  const int hit = hitTest(e.pos);
  if (hit == hover_)
    return;
  hover_ = hit;
  setFrames(hover_);
  if (hover_)
    sound::playWave(WAVE_HOVER);
  updateDescription();
  update();
}

void QuickStartDialog::mouseUp(const MouseEvent &e) {
  // OnLbuttonup (0x425840)
  if (e.button != MouseButton::Left)
    return;
  sound::playWave(WAVE_CLICK);
  const int hit = hitTest(e.pos);
  if (!hit)
    return;
  if (items_.empty()) {
    static const char *const FOLDERS[3] = {"Tutorial.c4f/Mouse.c4f", "Tutorial.c4f/Keyboard.c4f", "Easy.c4f"};
    openFolder(FOLDERS[hit - 1]);
  } else if (const Entry *entry = entryAt(first_ + hit - 1); entry && onStart) {
    // the list may change during the game
    const ItemPath path = entry->item.path;
    onStart(path, entry->max_players);
  }
}

bool QuickStartDialog::openFolder(const std::string &folder) {
  // every scenario of the folder, in the order of the group
  ItemPath group(launcher::dataDir());
  for (size_t start = 0; start < folder.size();) {
    const size_t end = std::min(folder.find('/', start), folder.size());
    group = group.child(folder.substr(start, end - start));
    start = end + 1;
  }
  auto isScenario = [](const std::string &name) {
    return name.size() > 4 && equalsNoCase(name.substr(name.size() - 4), ".c4s");
  };
  std::vector<std::string> names;
  if (GroupEdit::isDirectory(group)) {
    names = GroupEdit::listDirectory(group.disk);
  } else {
    C4Group grp;
    if (!GroupEdit::open(group, grp))
      return false;
    for (const auto &e : grp.getEntries())
      names.push_back(e.name);
  }
  ExplorerContext ctx;
  ctx.data_dir = launcher::dataDir();
  ctx.registered = launcher::registered();
  ctx.language = launcher::language();
  items_.clear();
  first_ = 0;
  for (const std::string &n : names) {
    Entry e;
    if (!isScenario(n) || !initExplorerItem(e.item, group.child(n), ctx))
      continue;
    e.info = loadExplorerInfo(e.item, ctx);
    const std::vector<uint8_t> core = GroupEdit::readFile(e.item.path, "Scenario.txt");
    e.max_players = TextDoc(core).getInt("Head", "MaxPlayer", 0);
    items_.push_back(std::move(e));
  }
  statics_visible_ = true;
  updateButtons();
  updateDescription();
  repaintSlots();
  return true;
}

void QuickStartDialog::scroll(int delta) {
  if (items_.empty())
    return;
  first_ += delta;
  repaintSlots();
  updateButtons();
}

void QuickStartDialog::back() {
  items_.clear();
  first_ = 0;
  statics_visible_ = false;
  updateButtons();
  desc_->hide();
  update();
}

// FUN_00425fd0
void QuickStartDialog::updateButtons() {
  const int count = (int)items_.size();
  button(IDC_PREV)->setVisible(count && first_ > 0);
  button(IDC_NEXT)->setVisible(count && count - first_ > 3);
  button(IDC_UP)->setVisible(count > 0);
}

// FUN_004263e0, 0x4261f0: empty for an empty slot
void QuickStartDialog::updateDescription() {
  const bool shown = !items_.empty() && hover_;
  desc_->setVisible(shown);
  if (!shown)
    return;
  const Entry *e = entryAt(first_ + hover_ - 1);
  desc_->setRtf(e ? e->info.rtf : "");
  desc_->setFaceForAll(e && !e->info.frontend_font ? res::SYS_FACE : res::FE_FACE);
}
