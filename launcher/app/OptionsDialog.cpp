#include "OptionsDialog.h"

#include "ComboBox.h"
#include "Edit.h"
#include "ImageList.h"
#include "Launcher.h"
#include "OptionsPages.h"
#include "Res.h"
#include "Skin.h"
#include "Sound.h"
#include "TabControl.h"

using namespace ui;

namespace {
// the sheet in dialog units of the Clonk look (Scenario Properties, IDD 3027: the tab control
// 5 in, the buttons 5 below it, 14 high, 6 from the bottom, OK 64 and Cancel 66 wide)
constexpr int MARGIN = 5, BUTTON_GAP = 5, OK_W = 64, CANCEL_W = 66, BUTTON_H = 14, BUTTON_SPACING = 5, BOTTOM = 6;
constexpr int SOUND_TAB = 7009; // the tab sound of ScenarioPropertiesDlg

const Json &emptyTemplate() {
  static const Json t = Json::parse(R"({"w": 0, "h": 0, "title": "", "controls": [
    {"id": 1, "cls": "Button", "key": "OK", "x": 0, "y": 0, "w": 50, "h": 14, "style": 1342242817, "exstyle": 0},
    {"id": 2, "cls": "Button", "key": "CANCEL", "x": 0, "y": 0, "w": 50, "h": 14, "style": 1342242816, "exstyle": 0}]})");
  return t;
}
} // namespace

OptPage::OptPage(int idd, Widget *parent) : DialogPage(parent, res::dialog(idd), {6, 13}, res::sysFont()), idd_(idd) {
  // the texts of the template's string ids (the pages' OnInitDialog)
  for (const auto &[id, c] : items())
    if (res::control(idd, id).contains("text_id"))
      c->setText(res::controlText(idd, id));
  if (!skinned_pages) {
    // the plain look of the original's pages (comparisons with the screenshots)
    return;
  }
  skin::skinControls(this);
  // the labels were made for MS Sans Serif: in the frontend font they grow to its height, or
  // the descenders would be cut off
  const int template_line = res::sysFont()->height();
  for (const auto &[id, c] : items()) {
    // group boxes erase behind their title with the page's marble: the hollow brush of the
    // skinned dialogs would leave the frame line through the text
    if (Button *b = dynamic_cast<Button *>(c); b && b->type() == BS_GROUPBOX) {
      b->setBrush(Brush::tiled(&res::bitmap(skin::BMP_MARBLE), {-b->pos().x, -b->pos().y}));
      continue;
    }
    // the font list just as high as a line of text: the usual 13/8 of the frontend font would reach
    // into the labels below
    if (ComboBox *cb = dynamic_cast<ComboBox *>(c)) {
      cb->setItemHeight(cb->font().height());
      continue;
    }
    // check boxes and radio buttons as high as the font, around their old centre
    if (Button *b = dynamic_cast<Button *>(c); b && (b->isCheckBox() || b->isRadio()) && b->height() < b->font().height()) {
      const int grow = b->font().height() - b->height();
      const Rect g = b->geometry();
      b->setGeometry(Rect(g.left, g.top - grow / 2, g.right, g.bottom + grow - grow / 2));
      continue;
    }
    const uint32_t type = c->style() & SS_TYPEMASK;
    const bool text = type <= 2 || type == 0xB || type == SS_LEFTNOWORDWRAP; // left, center, right, simple
    if (!dynamic_cast<Static *>(c) || !text)
      continue;
    // the lines the template has room for, in the frontend font; a label without word wrap as
    // wide as its text
    const int lines = std::max(1, (c->height() + template_line / 2) / template_line);
    const int h = std::max(c->height(), lines * c->font().height());
    int w = c->width();
    if (type == SS_LEFTNOWORDWRAP || type == 0xB)
      w = std::max(w, c->font().textWidth(c->text()));
    c->resize({w, h});
  }
}

bool OptPage::skinned_pages = true;

void OptPage::paint(Canvas &c) {
  // the pages' OnEraseBkgnd: the light marble
  if (skinned_pages)
    skin::paintMarble(c, rect());
  else
    c.fill(rect(), sysColor(COLOR_BTNFACE));
}

int OptPage::cfgInt(const std::string &key, int def) {
  const std::string v = launcher::cfg(key);
  if (v.empty())
    return def;
  try {
    // registry DWORDs may be stored unsigned (4294967295 = -1)
    return (int)(unsigned)std::stoll(v);
  } catch (...) {
    return def;
  }
}

void OptPage::setCfgInt(const std::string &key, int value) { launcher::setCfg(key, std::to_string((unsigned)value)); }

bool OptPage::checked(int id) const {
  Button *b = button(id);
  return b && b->checkState() == 1;
}

void OptPage::setChecked(int id, bool on) {
  if (Button *b = button(id))
    b->setCheckState(on ? 1 : 0);
}

OptionsDialog::OptionsDialog(Window *owner, bool network_page) : ClonkDialog(emptyTemplate(), 0, true, owner) {
  setTitle(res::str(50520)); // "Options"
  // the dark marble around the tabs, the pages light (ScenarioPropertiesDlg::OnErasebkgnd)
  setBackground(skin::BMP_MARBLE_DARK);
  tabs_ = new TabControl(this, WS_CHILD | WS_VISIBLE | WS_TABSTOP | TCS_MULTILINE);
  skin::skinTabControl(tabs_);

  // FUN_0041ff00: the pages and their captions
  // the icons of the tabs: bitmap 1037, 16 pixels, mask color 0xff00ff
  icons_ = std::make_unique<ImageList>(16, 16);
  icons_->addMasked(res::bitmap(1037), rgb(255, 0, 255));
  tabs_->setImageList(icons_.get());
  struct Info {
    OptPage *page;
    int caption, icon;
  };
  std::vector<Info> infos = {
      {new OptProgramPage(this), 50523, 6},   // "Program"
      {new OptGraphicsPage(this), 50510, 2},  // "Graphics"
      {new OptSoundPage(this), 50526, 5},     // "Sound"
      {new OptKeyboardPage(this), 50512, 10}, // "Keyboard"
      {new OptGamepadPage(this), 50509, 12},  // "Game Pad"
      {new OptNetworkPage(this), 50518, 13},  // "Network"
  };
  if (launcher::developerMode()) { // app +0x4024 (Developer.Active)
    infos.push_back({new OptEditorPage(this), 50505, 14});    // "Extern"
    infos.push_back({new OptDeveloperPage(this), 50504, 14}); // "Developer"
  }
  Size page_size;
  for (const Info &i : infos) {
    tabs_->addItem(res::str(i.caption), i.icon);
    pages_.push_back(i.page);
    page_size.w = std::max(page_size.w, i.page->width());
    page_size.h = std::max(page_size.h, i.page->height());
  }

  // the tab control around the largest page (the page area is the display rectangle widened by
  // 2 to the left, right and bottom, as in Scenario Properties)
  const int margin_x = dluX(MARGIN), margin_y = dluY(MARGIN);
  tabs_->setGeometry(Rect::xywh(margin_x, margin_y, page_size.w + 4, 100));
  const int tabs_h = tabs_->paneTop() + 2 + page_size.h + 2;
  tabs_->setGeometry(Rect::xywh(margin_x, margin_y, page_size.w + 4, tabs_h));
  const Rect page_rect(margin_x + 2, margin_y + tabs_->paneTop() + 2, margin_x + 2 + page_size.w, margin_y + tabs_h - 2);
  for (OptPage *p : pages_) {
    p->setGeometry(page_rect);
    p->hide();
  }

  // OK and Cancel right aligned below
  const int width = tabs_->geometry().right + margin_x;
  const int buttons_y = tabs_->geometry().bottom + dluY(BUTTON_GAP);
  const int ok_w = dluX(OK_W), cancel_w = dluX(CANCEL_W), bh = dluY(BUTTON_H);
  button(IDCANCEL)->setGeometry(Rect::xywh(width - margin_x - cancel_w, buttons_y, cancel_w, bh));
  button(IDOK)->setGeometry(Rect::xywh(width - margin_x - cancel_w - dluX(BUTTON_SPACING) - ok_w, buttons_y, ok_w, bh));
  button(IDOK)->setText(res::str(50026));
  button(IDCANCEL)->setText(res::str(50006));
  setClientSize({width, buttons_y + bh + dluY(BOTTOM)});
  // the tab order: the tabs, the page, then OK and Cancel
  button(IDOK)->raise();
  button(IDCANCEL)->raise();

  tabs_->onSelChange = [this] {
    sound::playWave(SOUND_TAB);
    setActivePage(tabs_->curSel());
  };
  onOk = [this] { onOK(); };
  onCancel = [this] { endModal(IDCANCEL); };

  // SetActivePage(DAT_0048fea0 ? 5 : 0)
  setActivePage(network_page ? 5 : 0);
  setFocusWidget(tabs_);
}

OptionsDialog::~OptionsDialog() = default;

void OptionsDialog::setActivePage(int index) {
  if (index < 0 || index >= pageCount())
    return;
  tabs_->setCurSel(index);
  for (int i = 0; i < pageCount(); ++i)
    pages_[i]->setVisible(i == index);
  update();
}

int OptionsDialog::activePage() const { return tabs_->curSel(); }

bool OptionsDialog::keyDown(const KeyEvent &e) {
  // Ctrl+Tab, Ctrl+Shift+Tab, Ctrl+Page Down / Up: the next or previous page
  if ((e.mods & MOD_CONTROL) && (e.key == VK_TAB || e.key == VK_NEXT || e.key == VK_PRIOR)) {
    const bool back = e.key == VK_PRIOR || (e.key == VK_TAB && (e.mods & MOD_SHIFT));
    const int n = pageCount();
    tabs_->selectByUser((activePage() + (back ? n - 1 : 1)) % n);
    return true;
  }
  return ClonkDialog::keyDown(e);
}

void OptionsDialog::onOK() {
  // CPropertySheet OK: OnOK of the pages (the keyboard page stores the shown block), then the
  // values of all pages into the configuration (FUN_00420030)
  for (OptPage *p : pages_)
    p->onOK();
  for (OptPage *p : pages_)
    p->apply();
  endModal(IDOK);
}

bool clonkPrompt(Window *owner, const std::string &prompt, std::string &value, bool password) {
  ClonkDialog dlg(3004, owner);
  dlg.item(2332)->setText(prompt);
  Edit *edit = dlg.item<Edit>(2143);
  edit->setText(value);
  edit->selectAll();
  if (password)
    edit->setPasswordChar('*');
  dlg.button(IDOK)->setText(res::str(50026));
  dlg.button(IDCANCEL)->setText(res::str(50006));
  dlg.onOk = [&dlg] { dlg.endModal(IDOK); };
  dlg.onCancel = [&dlg] { dlg.endModal(IDCANCEL); };
  dlg.setFocusWidget(edit);
  if (dlg.exec() != IDOK)
    return false;
  value = edit->text();
  return true;
}
