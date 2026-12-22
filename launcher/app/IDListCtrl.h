/* Custom controls of the scenario property pages (Planet.exe 0x402d30.. and 0x419040..0x41a660):

    ScenSlider    - value slider with a random range bar (C4SVal: thumb = Std, bar = Rnd, the right
                    mouse button drags the range), colored per page; also used as the thin scroll
                    bar below the object lists (class at 0x402d30, vtable 0x466cb8)
    IDListBox     - owner drawn multi column list box showing a C4IDList: definition picture with
                    "1x" count below (class at 0x419450, vtable 0x468010)
    IDListButtons - the "+", "-" and object selection buttons next to a list (bitmap 1014, class at
                    0x4190b0, vtable 0x467eb8)

   Each replaces a control of the dialog template: same parent, place, id and font. */

#pragma once

#include "Control.h"
#include "ScenData.h"

#include <functional>
#include <string>
#include <vector>

class DefinitionDB;
class IDListBox;
class IDListButtons;

// 0x42b450: linear mapping with rounding (0x42b4a0)
int mapRange(int v, int a0, int a1, int b0, int b1);

class ScenSlider : public ui::Control {
public:
  // Keeps the position of the template control; the height is 2 * thumb half width
  explicit ScenSlider(ui::Control *placeholder);

  // 0x403550 / 0x403570: C4SVal in / out (Min/Max are the value range)
  void setSVal(const Scen::SVal &v);
  Scen::SVal sval() const { return Scen::SVal(value(), rnd(), min_, max_); }

  void setValue(int v); // 0x402eb0
  int value() const;    // 0x402e30
  void setRnd(int r);   // 0x402f50
  int rnd() const;      // 0x402e70

  // 0x4035b0: apply value and range; color (COLORREF) != 0 sets both thumb colors and a white
  // background
  void applyColor(uint32_t color);
  void setRndDrag(bool on) { rnd_drag_ = on; } // 0x403600
  // 0x403690: scroll bar of an object list
  void attachList(IDListBox *list);

  std::function<void()> onChanged; // WM_COMMAND code 7

  void paintClient(ui::Canvas &c, const ui::Rect &client) override;
  void mouseDown(const ui::MouseEvent &e) override;
  void mouseUp(const ui::MouseEvent &e) override;
  void mouseMove(const ui::MouseEvent &e) override;
  bool keyDown(const ui::KeyEvent &e) override;
  unsigned wantedKeys() const override { return WANT_ARROWS; }
  void resized() override;

private:
  void track(bool left, bool right, int x); // 0x403170
  void notifyChanged();

  int value_ = 0, rnd_value_ = 0;
  int min_ = 0, max_ = 100, rnd_min_ = 0, rnd_max_ = 100;
  int half_ = 5;  // thumb half width
  int thumb_ = 5; // thumb center (pixels)
  int span_ = 0;  // random range (pixels on each side)
  bool sound_ = true, rnd_drag_ = true;
  ui::Color color_, color_focus_, bg_ = 0xFFFFFFFF;
  IDListBox *list_ = nullptr;
};

class IDListBox : public ui::Control {
public:
  explicit IDListBox(ui::Control *placeholder);

  // 0x4199d0
  void init(uint32_t category, int caption_id, const DefinitionDB *defs, IDListButtons *buttons, ScenSlider *scroll);
  void setShowCounts(bool on) { // 0x419a70
    show_counts_ = on;
    update();
  }
  void setScroll(ScenSlider *scroll); // 0x41a530

  void setList(const Scen::IDList &list); // 0x419970
  const Scen::IDList &list() const { return list_; }

  // key actions of 0x4198a0 (the buttons and the context menu send them as keys)
  enum Action { Plus, Minus, Insert, Delete, MoveLeft, MoveRight };
  void action(Action a);
  void showContextMenu(ui::Point local); // 0x419ff0

  int itemCount() const { return (int)sel_.size(); }
  void select(int index);

  void updateScroll(); // 0x41a5f0
  void scrolledTo();   // slider notification (0x41a4a0)

  void paintClient(ui::Canvas &c, const ui::Rect &client) override;
  void mouseDown(const ui::MouseEvent &e) override;
  void mouseUp(const ui::MouseEvent &e) override;
  void mouseMove(const ui::MouseEvent &e) override;
  bool keyDown(const ui::KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override { return WANT_ARROWS | WANT_CHARS; }
  void visibilityChanged() override { updateScroll(); }

private:
  void refill();            // 0x419820
  int visibleCount() const; // 0x41a5b0
  int itemAt(ui::Point local) const;
  void setCaret(int index, bool ensure_visible = true);
  void selChanged();          // LBN_SELCHANGE (0x41a550)
  void increase();            // 0x419b20
  void decrease();            // 0x419c20
  void insert();              // 0x419d40
  void removeSelected();      // 0x419ef0
  void moveSelected(int dir); // 0x41a260 / 0x41a3c0
  std::vector<int> selection() const;
  void selectRange(int a, int b);
  void clampTop();

  Scen::IDList list_;
  const DefinitionDB *defs_ = nullptr;
  uint32_t category_ = 0;
  std::string caption_;
  bool show_counts_ = true, dragging_ = false;
  ScenSlider *scroll_ = nullptr;
  int top_ = 0, caret_ = 0, anchor_ = 0;
  std::vector<bool> sel_;
  static constexpr int COLUMN_W = 32, ITEM_H = 48;
};

class IDListButtons : public ui::Control {
public:
  explicit IDListButtons(ui::Control *placeholder);
  void setList(IDListBox *list) { list_ = list; } // 0x4192b0

  void paintClient(ui::Canvas &c, const ui::Rect &client) override;
  void mouseDown(const ui::MouseEvent &e) override; // 0x4191d0

private:
  IDListBox *list_ = nullptr;
};
