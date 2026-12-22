/* Dialogs built from the original Win32 dialog templates (launcher/data/dialogs.json): the
   controls are created from their window class, style bits and rectangle in dialog units, as
   CreateDialog does. */

#pragma once

#include "Control.h"
#include "Json.h"
#include "Window.h"

#include <functional>
#include <map>
#include <string>

namespace ui {

class Dialog : public Window {
public:
  // tmpl: one dialog of dialogs.json. base: the dialog base units of the dialog font (MS Sans
  // Serif 8: 6 x 13).
  Dialog(const Json &tmpl, Size base, std::shared_ptr<Font> font, Window *owner = nullptr);

  // Dialog units to pixels (MapDialogRect)
  Rect mapDialogRect(int x, int y, int w, int h) const;
  int dluX(int x) const;
  int dluY(int y) const;

  // The control created for a template item
  Control *item(int id) const;
  template <class T> T *item(int id) const { return dynamic_cast<T *>(item(id)); }
  Button *button(int id) const { return item<Button>(id); }

  // WM_COMMAND from the controls
  std::function<void(int id, int code, Control *)> onCommand;

  // Creates a control for a window class; registered by the controls not in this file
  using Factory = std::function<Control *(Widget *parent, const Json &item, uint32_t style, uint32_t exstyle)>;
  static void registerClass(const std::string &cls, Factory f);

  // IDOK / IDCANCEL by default end the dialog
  std::function<void()> onOk, onCancel;

  bool dialogKey(const KeyEvent &e) override;
  void setFocusWidget(Widget *w);

protected:
  Size base_;
  std::map<int, Control *> items_;

private:
  // WM_COMMAND: onCommand, then IDOK / IDCANCEL
  void command(Control *ctl, int code);
};

// A dialog template as a child (DS_CONTROL | WS_CHILD): the pages of property sheets and tab
// dialogs. Its size is the template's; the owner places it.
class DialogPage : public Widget {
public:
  DialogPage(Widget *parent, const Json &tmpl, Size base, std::shared_ptr<Font> font);

  Control *item(int id) const;
  template <class T> T *item(int id) const { return dynamic_cast<T *>(item(id)); }
  Button *button(int id) const { return item<Button>(id); }
  const std::map<int, Control *> &items() const { return items_; }

  // WM_COMMAND from the controls
  std::function<void(int id, int code, Control *)> onCommand;

private:
  Size base_;
  std::map<int, Control *> items_;
};

} // namespace ui
