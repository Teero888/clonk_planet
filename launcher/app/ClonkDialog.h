/* The launcher's dialogs from the original templates. The skinned ones (the original's dialog
   classes with a WM_ERASEBKGND handler) get the marble background, the frontend font and the
   textured push buttons; the others the plain dialog look with MS Sans Serif. */

#pragma once

#include "Dialog.h"

#include <string>

class ClonkDialog : public ui::Dialog {
public:
  ClonkDialog(int idd, ui::Window *owner);
  // A dialog without a template of the original (the options sheet): built from tmpl
  ClonkDialog(const ui::Json &tmpl, int idd, bool skinned, ui::Window *owner);

  // Dialogs of the original drawn with the Clonk skin
  bool skinned() const { return skinned_; }
  int idd() const { return idd_; }

  void paint(ui::Canvas &c) override;
  // The background bitmap of a skinned dialog (the light marble unless the class has its own)
  void setBackground(int bitmap) {
    background_ = bitmap;
    update();
  }

private:
  int background_ = 1019;
  int idd_;
  bool skinned_;
};

enum class MsgButtons { OK, OKCancel, YesNo };

// MessageDlg (IDD 3008): the text in the frame, OK alone, OK and Cancel, or Yes and No.
// Returns true for OK / Yes.
bool clonkMessage(ui::Window *owner, const std::string &text, MsgButtons buttons = MsgButtons::OK);
// The message dialog without running it (offscreen renders)
ClonkDialog *createMessageDialog(ui::Window *owner, const std::string &text, MsgButtons buttons);
