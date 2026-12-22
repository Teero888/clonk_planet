/* AboutDlg (IDD 3000: bitmap 1000 with the version) and CreditsDlg (IDD 3001: bitmap 1010):
   pictures without a window frame, closed by a click or a key. */

#pragma once

#include "Window.h"

class PictureDialog : public ui::Window {
public:
  PictureDialog(ui::Window *owner, int bitmap, const std::string &text);
  void paint(ui::Canvas &c) override;
  void mouseDown(const ui::MouseEvent &) override { endModal(ui::IDOK); }
  bool dialogKey(const ui::KeyEvent &) override {
    endModal(ui::IDOK);
    return true;
  }

private:
  int bitmap_;
  std::string text_;
};

std::string aboutText();
void showAbout(ui::Window *owner);
void showCredits(ui::Window *owner);
