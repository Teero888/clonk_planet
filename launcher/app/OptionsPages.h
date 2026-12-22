/* The pages of the options (OptionsDialog.h), in the order of the sheet: Program, Graphics,
   Sound, Keyboard, Game Pad, Network, and in developer mode Extern and Developer. Config keys
   are those of engine/src/C4Config.cpp. */

#pragma once

#include "OptionsDialog.h"

#include <array>
#include <memory>

class Joystick;

namespace ui {
class HotKey;
}

// PageProgram (IDD 3020)
class OptProgramPage : public OptPage {
public:
  explicit OptProgramPage(ui::Widget *parent);
  void apply() override;

private:
  void onDeveloperClicked();
};

// PageGraphics (IDD 3015)
class OptGraphicsPage : public OptPage {
public:
  explicit OptGraphicsPage(ui::Widget *parent);
  void apply() override;
};

// PageSound (IDD 3021)
class OptSoundPage : public OptPage {
public:
  explicit OptSoundPage(ui::Widget *parent);
  void apply() override;
};

// PageKeyboard (IDD 3016)
class OptKeyboardPage : public OptPage {
public:
  explicit OptKeyboardPage(ui::Widget *parent);
  void onOK() override;
  void apply() override;
  // BLOCK1..BLOCK4 (1..4)
  void selectBlock(int block);
  void paint(ui::Canvas &c) override;

private:
  void onBlockClicked(int block);
  void onResetClicked();
  void storeBlock();
  void showBlock();
  std::array<std::array<int, 12>, 4> keys_{}; // Config.Keyboard
  std::array<ui::HotKey *, 12> hotkeys_{};
  int block_ = 1;
  bool loading_ = true; // +0x90: no storing of the controls on the first block switch
};

// PageGamepad (IDD 3014)
class OptGamepadPage : public OptPage {
public:
  explicit OptGamepadPage(ui::Widget *parent);
  ~OptGamepadPage() override;
  void apply() override;
  void paint(ui::Canvas &c) override;

private:
  void poll();
  void onJoystick(unsigned pos, unsigned buttons);
  void setState(int ctrl, bool on);
  void assign(int ctrl, int button_id);
  std::array<int, 12> buttons_{}; // Config.Gamepad.Button
  std::array<int, 12> state_{};   // highlighted icons
  std::unique_ptr<Joystick> joystick_;
  int timer_ = 0, wait_timer_ = 0;
  unsigned last_pos_ = 0, last_buttons_ = 0;
  int assigning_ = -1, assign_button_ = 0;
};

// PageNetwork (IDD 3018)
class OptNetworkPage : public OptPage {
public:
  explicit OptNetworkPage(ui::Widget *parent);
  void apply() override;

private:
  void enableControls(bool enable);
  void onNew();
  void onEdit();
  void onDelete();
};

// PageEditor (IDD 3011, the tab "Extern")
class OptEditorPage : public OptPage {
public:
  explicit OptEditorPage(ui::Widget *parent);
  void apply() override;

private:
  void enableEditors(bool enable);
};

// PageDeveloper (IDD 3010)
class OptDeveloperPage : public OptPage {
public:
  explicit OptDeveloperPage(ui::Widget *parent);
  void apply() override;
};

// LicenseDlg (IDD 3006): the developer mode license; true if accepted
bool showLicense(ui::Window *owner);
