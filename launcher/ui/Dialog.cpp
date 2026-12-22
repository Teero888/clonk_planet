#include "Dialog.h"
#include "TabControl.h"
#include "Trackbar.h"
#include "HotKey.h"
#include "ComboBox.h"
#include "ListBox.h"
#include "ListView.h"
#include "UpDown.h"
#include "Animate.h"
#include "Edit.h"
#include "RichEdit.h"
#include "ScrollBar.h"
#include "TreeView.h"

#include <ctype.h>
#include <stdio.h>

namespace ui {

namespace {

std::map<std::string, Dialog::Factory> &factories() {
  static std::map<std::string, Dialog::Factory> f;
  return f;
}

std::string lowerAscii(std::string s) {
  for (char &c : s)
    c = (char)tolower((unsigned char)c);
  return s;
}

int mulDiv(int a, int b, int c) {
  const long long p = (long long)a * b;
  return (int)((p >= 0 ? p + c / 2 : p - c / 2) / c);
}

} // namespace

void Dialog::registerClass(const std::string &cls, Factory f) { factories()[lowerAscii(cls)] = std::move(f); }

static void buildDialogControls(Widget *parent, const Json &tmpl, Size base, const std::shared_ptr<Font> &font, std::map<int, Control *> &items,
                         const std::function<void(Control *, int)> &notify, Button **default_button) {
  auto map_rect = [&](int x, int y, int w, int h) { return Rect::xywh(mulDiv(x, base.w, 4), mulDiv(y, base.h, 8), mulDiv(w, base.w, 4), mulDiv(h, base.h, 8)); };
  for (const Json &it : tmpl["controls"].items()) {
    uint32_t style = (uint32_t)it["style"].toInt64();
    uint32_t exstyle = (uint32_t)it["exstyle"].toInt64();
    // dialogs of Windows 95 and later: a border is a sunken client edge
    if (style & WS_BORDER) {
      style &= ~WS_BORDER;
      exstyle |= WS_EX_CLIENTEDGE;
    }
    const std::string cls = lowerAscii(it["cls"].toString());
    std::string text = it["text"].toString(it["key"].toString());
    Control *c = nullptr;
    auto f = factories().find(cls);
    if (f != factories().end())
      c = f->second(parent, it, style, exstyle);
    else if (cls == "button")
      c = new Button(parent, text, style, exstyle);
    else if (cls == "static")
      c = new Static(parent, text, style, exstyle);
    else if (cls == "edit") {
      Edit *e = new Edit(parent, style, exstyle);
      e->setText(text == it["key"].toString() ? std::string() : text);
      c = e;
    } else if (cls == "richedit" || cls == "richedit20a" || cls == "richedit20w") {
      RichEdit *r = new RichEdit(parent, style, exstyle);
      if (text != it["key"].toString())
        r->setText(text);
      c = r;
    } else if (cls == "systreeview32")
      c = new TreeView(parent, style, exstyle);
    else if (cls == "scrollbar")
      c = new ScrollBar(parent, style);
    else if (cls == "sysanimate32")
      c = new Animate(parent, style, exstyle);
    else if (cls == "msctls_updown32")
      c = new UpDown(parent, style, exstyle);
    else if (cls == "systabcontrol32")
      c = new TabControl(parent, style, exstyle);
    else if (cls == "syslistview32")
      c = new ListView(parent, style, exstyle);
    else if (cls == "listbox")
      c = new ListBox(parent, style, exstyle);
    else if (cls == "combobox")
      c = new ComboBox(parent, style, exstyle);
    else if (cls == "msctls_hotkey32")
      c = new HotKey(parent, style, exstyle);
    else if (cls == "msctls_trackbar32")
      c = new Trackbar(parent, style, exstyle);
    else {
      fprintf(stderr, "ui: dialog control class %s not implemented yet\n", cls.c_str());
      c = new Control(parent, style, exstyle);
    }
    c->setId(it["id"].toInt());
    c->setGeometry(map_rect(it["x"].toInt(), it["y"].toInt(), it["w"].toInt(), it["h"].toInt()));
    if (UpDown *u = dynamic_cast<UpDown *>(c))
      u->autoBuddy(); // WM_CREATE: aligns to the control before it
    c->setFont(font);
    if (ComboBox *cb = dynamic_cast<ComboBox *>(c))
      cb->relayout(); // the height of the font's text area
    c->onCommand = notify;
    items[c->id()] = c;
    if (Button *b = dynamic_cast<Button *>(c); b && b->type() == BS_DEFPUSHBUTTON && default_button)
      *default_button = b;
  }
}

Dialog::Dialog(const Json &tmpl, Size base, std::shared_ptr<Font> font, Window *owner)
    : Window({mulDiv(tmpl["w"].toInt(), base.w, 4), mulDiv(tmpl["h"].toInt(), base.h, 8)}, tmpl["title"].toString(), owner), base_(base) {
  Control::setDefaultFont(Control::defaultFont() ? Control::defaultFont() : font);
  Button *def = nullptr;
  buildDialogControls(this, tmpl, base, font, items_, [this](Control *ctl, int code) { command(ctl, code); }, &def);
  if (def)
    setDefaultButton(def);
}

void Dialog::command(Control *ctl, int code) {
  if (onCommand)
    onCommand(ctl->id(), code, ctl);
  if (code == Button::BN_CLICKED && dynamic_cast<Button *>(ctl)) {
    if (ctl->id() == IDOK || ctl->id() == IDCANCEL) {
      // CDialog::OnOK and OnCancel end the dialog unless they are overridden
      const auto &handler = ctl->id() == IDOK ? onOk : onCancel;
      if (handler)
        handler();
      else if (inModalLoop())
        endModal(ctl->id());
    }
  }
}

DialogPage::DialogPage(Widget *parent, const Json &tmpl, Size base, std::shared_ptr<Font> font) : Widget(parent), base_(base) {
  setGeometry(Rect::xywh(0, 0, mulDiv(tmpl["w"].toInt(), base.w, 4), mulDiv(tmpl["h"].toInt(), base.h, 8)));
  buildDialogControls(this, tmpl, base, font, items_, [this](Control *ctl, int code) {
    if (onCommand)
      onCommand(ctl->id(), code, ctl);
  }, nullptr);
}

Control *DialogPage::item(int id) const {
  auto it = items_.find(id);
  return it == items_.end() ? nullptr : it->second;
}

int Dialog::dluX(int x) const { return mulDiv(x, base_.w, 4); }
int Dialog::dluY(int y) const { return mulDiv(y, base_.h, 8); }

Rect Dialog::mapDialogRect(int x, int y, int w, int h) const { return Rect::xywh(dluX(x), dluY(y), dluX(w), dluY(h)); }

Control *Dialog::item(int id) const {
  auto it = items_.find(id);
  return it == items_.end() ? nullptr : it->second;
}

bool Dialog::dialogKey(const KeyEvent &e) {
  if (e.key == VK_ESCAPE) {
    Button *cancel = button(IDCANCEL);
    if (cancel && !(cancel->isVisible() && cancel->isEnabled()))
      return true;
    if (cancel)
      cancel->click();
    else if (onCancel)
      onCancel();
    else
      requestClose();
    return true;
  }
  if (e.key == VK_RETURN) {
    // a focused push button, else the default button
    if (Button *b = dynamic_cast<Button *>(focusWidget()); b && b->isPush()) {
      b->click();
      return true;
    }
    return Window::dialogKey(e);
  }
  return false;
}

void Dialog::setFocusWidget(Widget *w) { Window::setFocusWidget(w); }

} // namespace ui
