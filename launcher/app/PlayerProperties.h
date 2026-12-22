/* PlayerPropertiesDlg (IDD 3023): color, control and mouse of a player (Player.txt [Preferences]). */

#pragma once

#include "ClonkDialog.h"
#include "GroupEdit.h"

class PlayerPropertiesDialog : public ClonkDialog {
public:
  PlayerPropertiesDialog(ui::Window *owner, const std::string &player_name);

  // Color 0-5, Control 0-3 keyboard blocks and 4 game pad, Mouse 0 or 1
  void setValues(int color, int control, int mouse);
  int color() const { return color_; }
  int control() const { return control_; }
  int mouse() const { return mouse_; }

  void paintOverlay(ui::Canvas &c) override;
  void mouseDown(const ui::MouseEvent &e) override;

private:
  enum { IDC_COLOR = 2187, IDC_CONTROL = 2188, IDC_MOUSE = 2190, IDC_COLOR_SPIN = 2258, IDC_CONTROL_SPIN = 2259, IDC_MOUSE_BUTTON = 2054 };
  void toggleMouse();
  int color_ = 0, control_ = 1, mouse_ = 1;
};

// Shows the properties and stores them. True if the player was changed.
bool editPlayerProperties(ui::Window *owner, const ItemPath &player, const std::string &name);
