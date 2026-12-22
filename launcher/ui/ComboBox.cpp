#include "ComboBox.h"
#include "Theme.h"

#include "Canvas.h"
#include "Edit.h"
#include "ScrollBar.h"
#include "Window.h"

#include <algorithm>

namespace ui {

namespace {
constexpr int BORDER = 2;  // COMBO_YBORDERSIZE, COMBO_XBORDERSIZE
constexpr int PADDING = 1; // EDIT_CONTROL_PADDING

// The edit of a CBS_DROPDOWN combo box: the combo's keys first
class ComboEdit : public Edit {
public:
  ComboEdit(ComboBox *combo, uint32_t style) : Edit(combo, style, 0), combo_(combo) {}
  bool keyDown(const KeyEvent &e) override { return combo_->comboKey(e) || Edit::keyDown(e); }
  unsigned wantedKeys() const override { return Edit::wantedKeys() | combo_->comboWantedKeys(); }
  void mouseWheel(Point p, int delta) override { combo_->mouseWheel(p, delta); }
  void focusIn() override {
    Edit::focusIn();
    combo_->update();
    combo_->notify(CBN_SETFOCUS);
  }
  void focusOut() override {
    Edit::focusOut();
    combo_->focusOut();
  }

private:
  ComboBox *combo_;
};
} // namespace

ComboBox::ComboBox(Widget *parent, uint32_t style, uint32_t exstyle) : Control(parent, style, exstyle) {
  // the list: LBS_NOTIFY | LBS_COMBOBOX | WS_BORDER with the combo's scroll and owner draw styles
  uint32_t lb = WS_CHILD | WS_BORDER | LBS_NOTIFY | (style & (WS_VSCROLL | CBS_SORT | CBS_DISABLENOSCROLL));
  if (style & CBS_OWNERDRAWFIXED)
    lb |= LBS_OWNERDRAWFIXED;
  if (style & CBS_SORT)
    lb |= LBS_SORT;
  list_ = new ListBox(nullptr, lb, 0);
  list_->hide();
  list_->setComboList(true);
  list_->setFocusable(false);
  list_->onPick = [this](int index) {
    if (index >= 0)
      select(index, true);
    closeUp(index >= 0);
  };
  list_->onDrawItem = [this](Canvas &c, const Rect &r, int index, bool selected, bool focus) {
    if (onDrawItem)
      onDrawItem(c, r, index, selected, focus, false);
  };
  if (type() == CBS_DROPDOWN) {
    edit_ = new ComboEdit(this, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ((style & CBS_AUTOHSCROLL) ? uint32_t(ES_AUTOHSCROLL) : 0u));
    edit_->onCommand = [this](Control *, int code) {
      if (code == EN_CHANGE)
        notify(CBN_EDITCHANGE);
      else if (code == EN_UPDATE)
        notify(CBN_EDITUPDATE);
    };
    // the edit takes the focus and the place in the tab order
    edit_->setTabStop(tabStop());
    setTabStop(false);
    setFocusable(false);
  }
}

ComboBox::~ComboBox() {
  *alive_ = false;
  if (dropped_)
    if (Window *w = window())
      w->closePopup(list_);
  list_->setParent(nullptr);
  delete list_;
}

int ComboBox::textHeight() const {
  // CBGetTextAreaHeight: 13/8 of the font height for the whole control, less the borders
  // CB_SETITEMHEIGHT(-1): the item with the padding
  return item_height_ > 0 ? item_height_ + 2 * PADDING : 13 * font().height() / 8 - 2 * BORDER;
}

void ComboBox::setItemHeight(int height) {
  item_height_ = height;
  list_->setItemHeight(height);
  relayout();
}

int ComboBox::controlHeight() const { return textHeight() + 2 * BORDER; }

void ComboBox::relayout() {
  const int dropped = dropped_height_;
  if (height() != controlHeight())
    resize({width(), controlHeight()});
  else
    resized();
  dropped_height_ = dropped;
}

void ComboBox::resized() {
  const int h = controlHeight();
  if (height() != h) {
    // a height other than the control's is the dropped height (the template's)
    if (height() > h || dropped_height_ == 0)
      dropped_height_ = height();
    resize({width(), h});
    return;
  }
  if (edit_) {
    const Rect t = textRect();
    edit_->setGeometry(Rect(t.left + PADDING, t.top + PADDING, t.right - PADDING, t.bottom - PADDING));
  }
  Control::resized();
}

Rect ComboBox::buttonRect() const {
  const int sb = scrollBarSize();
  const int right = width() - BORDER;
  return Rect(right - sb, BORDER, right, BORDER + textHeight());
}

Rect ComboBox::textRect() const { return Rect(BORDER, BORDER, buttonRect().left, BORDER + textHeight()); }

bool ComboBox::deleteString(int index) { return list_->deleteString(index); }

void ComboBox::resetContent() {
  list_->resetContent();
  if (edit_)
    edit_->setText("");
  update();
}

void ComboBox::setCurSel(int index) {
  list_->setCurSel(index);
  updateEditFromList();
  update();
}

void ComboBox::updateEditFromList() {
  if (!edit_)
    return;
  const int i = list_->curSel();
  edit_->setText(i >= 0 ? list_->itemText(i) : std::string());
  if (edit_->hasFocus())
    edit_->selectAll();
}

void ComboBox::setText(const std::string &text) {
  if (edit_) {
    edit_->setText(text);
  } else {
    // CBS_DROPDOWNLIST: the item with that text
    list_->setCurSel(list_->findStringExact(text));
    update();
  }
}

std::string ComboBox::currentText() const { return edit_ ? edit_->text() : list_->itemText(list_->curSel()); }

void ComboBox::setLimitText(int chars) {
  if (edit_)
    edit_->setLimitText(chars);
}

void ComboBox::select(int index, bool notify_change) {
  if (index < 0 || index >= count())
    return;
  const bool changed = index != list_->curSel();
  list_->setCurSel(index);
  updateEditFromList();
  update();
  if (notify_change && (changed || edit_))
    notify(CBN_SELCHANGE);
}

void ComboBox::showDropDown(bool show) {
  Window *w = window();
  if (!w || show == dropped_ || (show && !isEnabled()))
    return;
  if (!show) {
    closeUp(false);
    return;
  }
  // CBDropDown
  notify(CBN_DROPDOWN);
  if (edit_) {
    // CBUpdateLBox: the first item beginning with the edit's text
    const int i = edit_->text().empty() ? -1 : list_->findString(edit_->text());
    list_->setCurSel(i);
    list_->setTopIndex(i < 0 ? 0 : i);
  }
  list_->setFont(fontPtr());
  // the height: the items, at most the dropped height, with room for at least a few
  const int item_h = list_->itemHeight();
  const int n = count();
  int h = std::max(dropped_height_ - height(), 0);
  if (n > 0) {
    const int items_h = item_h * n;
    if (items_h < h - BORDER)
      h = items_h + BORDER;
    if (h < items_h) {
      if (n < 5)
        h = (n + 1) * item_h;
      else if (h < 6 * item_h)
        h = 6 * item_h;
    }
  } else {
    h = item_h + BORDER;
  }
  // below the control, above where it would leave the window
  Point p = mapToWindow({0, height()});
  if (p.y + h > w->height() && mapToWindow({0, 0}).y - h >= 0)
    p.y = mapToWindow({0, 0}).y - h;
  h = std::min(h, std::max(item_h + BORDER, w->height() - p.y));
  dropped_ = true;
  w->openPopup(list_, [this] {
    // the list belongs to the combo box again (the window deletes its children)
    App::post([list = list_, alive = alive_] {
      if (*alive && list->parent() && !list->isVisibleFlag())
        list->setParent(nullptr);
    });
    if (dropped_) {
      dropped_ = false;
      update();
      notify(CBN_SELENDCANCEL);
      notify(CBN_CLOSEUP);
    }
  }, this, false);
  list_->setGeometry(Rect::at(p, {width(), h}));
  if (list_->curSel() >= 0)
    list_->setCurSel(list_->curSel()); // scrolled into view in the final size
  update();
}

void ComboBox::closeUp(bool ok) {
  if (!dropped_)
    return;
  dropped_ = false;
  button_down_ = false;
  if (Window *w = window()) {
    if (w->captureWidget() == list_ || w->captureWidget() == this)
      w->setCapture(nullptr);
    w->closePopup(list_);
  }
  update();
  notify(ok ? CBN_SELENDOK : CBN_SELENDCANCEL);
  notify(CBN_CLOSEUP);
  if (edit_ && edit_->hasFocus())
    edit_->selectAll();
}

void ComboBox::paintClient(Canvas &c, const Rect &client) {
  const bool enabled = isEnabled();
  // the background of the text area (WM_CTLCOLOREDIT / LISTBOX, BTNFACE when disabled)
  if (themed() && !enabled)
    themeMarble(c, client);
  else
    c.fill(client, sysColor(enabled ? COLOR_WINDOW : COLOR_BTNFACE));
  c.edge(client, EDGE_SUNKEN, BF_RECT);
  drawScrollButton(c, buttonRect(), 1, button_down_ && button_hot_, !enabled);
  if (edit_)
    return;
  // CBS_DROPDOWNLIST: the selected item, highlighted with the focus while not dropped
  const Rect r = textRect().inflated(-1, -1);
  const bool focus = hasFocus() && !dropped_;
  const int sel = list_->curSel();
  if (onDrawItem && (style() & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE))) {
    const auto state = c.save();
    c.clip(r);
    onDrawItem(c, r, sel, focus, focus, true);
    c.restore(state);
    return;
  }
  Color fg = sysColor(enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT);
  if (focus) {
    c.fill(r, sysColor(COLOR_HIGHLIGHT));
    fg = sysColor(COLOR_HIGHLIGHTTEXT);
  }
  if (sel >= 0) {
    const auto state = c.save();
    c.clip(r);
    c.text(font(), r.left + 1, r.top + 1, list_->itemText(sel), fg);
    c.restore(state);
  }
  if (focus)
    c.focusRect(r, sysColor(COLOR_HIGHLIGHTTEXT), sysColor(COLOR_HIGHLIGHT));
}

void ComboBox::mouseDown(const MouseEvent &e) {
  if (e.button != MouseButton::Left || !isEnabled())
    return;
  if (edit_)
    edit_->setFocus();
  else
    setFocus();
  const bool on_button = buttonRect().contains(e.pos);
  if (!edit_ || on_button) {
    if (on_button)
      button_down_ = button_hot_ = true;
    if (dropped_) {
      // a click to cancel the list
      button_down_ = false;
      closeUp(true);
    } else {
      tracking_ = true;
      showDropDown(true);
    }
    update();
  }
}

void ComboBox::mouseMove(const MouseEvent &e) {
  if (button_down_ && !buttonRect().contains(e.pos)) {
    // the button comes up for good once the mouse leaves it
    button_down_ = false;
    update();
  }
  if (tracking_ && dropped_) {
    // over the list: it takes the mouse
    const Point lp = list_->mapFromWindow(mapToWindow(e.pos));
    if (list_->rect().contains(lp)) {
      tracking_ = false;
      if (Window *w = window()) {
        w->setCapture(list_);
        list_->beginTracking();
        MouseEvent le = e;
        le.pos = lp;
        list_->mouseMove(le);
      }
    }
  }
}

void ComboBox::mouseUp(const MouseEvent &e) {
  if (e.button != MouseButton::Left)
    return;
  if (tracking_) {
    tracking_ = false;
    // the list stays dropped and follows the mouse
    if (edit_ && dropped_) {
      const int i = edit_->text().empty() ? -1 : list_->findString(edit_->text());
      if (i >= 0)
        list_->setCurSel(i);
    }
  }
  if (button_down_) {
    button_down_ = false;
    update();
  }
}

void ComboBox::captureLost() {
  tracking_ = false;
  if (button_down_) {
    button_down_ = false;
    update();
  }
}

void ComboBox::mouseWheel(Point, int delta) {
  if (dropped_) {
    list_->mouseWheel({}, delta);
    return;
  }
  // a notch selects the previous or next item
  const int i = list_->curSel();
  const int next = delta > 0 ? std::max(0, i - 1) : std::min(count() - 1, i + 1);
  if (next >= 0 && next != i)
    select(next, true);
}

unsigned ComboBox::comboWantedKeys() const { return WANT_ARROWS | (dropped_ ? WANT_RETURN | WANT_ESCAPE : 0); }

unsigned ComboBox::wantedKeys() const { return comboWantedKeys() | WANT_CHARS; }

bool ComboBox::comboKey(const KeyEvent &e) {
  // F4 and Alt+Up / Alt+Down open and close the list
  if (e.key == 0x73 /*VK_F4*/ || ((e.mods & MOD_ALT) && (e.key == VK_UP || e.key == VK_DOWN))) {
    if (dropped_)
      closeUp(true);
    else
      showDropDown(true);
    return true;
  }
  if (dropped_ && (e.key == VK_RETURN || e.key == VK_ESCAPE)) {
    closeUp(e.key == VK_RETURN);
    return true;
  }
  int i = list_->curSel();
  int next;
  switch (e.key) {
  case VK_UP: next = i < 0 ? 0 : i - 1; break;
  case VK_DOWN: next = i < 0 ? 0 : i + 1; break;
  case VK_PRIOR: next = i - std::max(1, list_->visibleCount() - 1); break;
  case VK_NEXT: next = i + std::max(1, list_->visibleCount() - 1); break;
  case VK_HOME:
  case VK_END:
    // the edit moves its caret
    if (edit_)
      return false;
    next = e.key == VK_HOME ? 0 : count() - 1;
    break;
  case VK_LEFT:
  case VK_RIGHT:
    if (edit_)
      return false;
    next = e.key == VK_LEFT ? i - 1 : i + 1;
    break;
  default: return false;
  }
  if (count() > 0)
    select(std::clamp(next, 0, count() - 1), true);
  return true;
}

bool ComboBox::keyDown(const KeyEvent &e) { return comboKey(e); }

bool ComboBox::charInput(uint32_t c) {
  if (edit_ || c < 0x20 || c >= 0x80)
    return false;
  // CBS_DROPDOWNLIST: the next item beginning with the character
  const int i = list_->findString(std::string(1, (char)c), list_->curSel());
  if (i >= 0)
    select(i, true);
  return true;
}

void ComboBox::focusIn() {
  if (edit_) {
    edit_->setFocus();
    return;
  }
  update();
  notify(CBN_SETFOCUS);
}

void ComboBox::focusOut() {
  if (dropped_)
    closeUp(false);
  update();
  notify(CBN_KILLFOCUS);
}

void ComboBox::enabledChanged() {
  if (!isEnabled() && dropped_)
    closeUp(false);
  Control::enabledChanged();
}

} // namespace ui
