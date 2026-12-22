#include "ClonkDialog.h"

#include "Edit.h"
#include "Help.h"
#include "Res.h"
#include "Skin.h"

#include <memory>

using namespace ui;

namespace {
constexpr int IDD_MESSAGE = 3008;
constexpr int IDC_MESSAGE_TEXT = 2358;
} // namespace

ClonkDialog::ClonkDialog(int idd, Window *owner) : ClonkDialog(res::dialog(idd), idd, true, owner) {}

ClonkDialog::ClonkDialog(const Json &tmpl, int idd, bool skinned, Window *owner)
    : Dialog(tmpl, {6, 13}, res::sysFont(), owner), idd_(idd), skinned_(skinned) {
  if (skinned_)
    skin::skinControls(this);
  // the classes with a WM_HELP handler (SharedDlg 0x423dd0)
  if (idd == 3009 || idd == 3023 || idd == 3027 || idd == 3028)
    onHelp = [this] { return help::contextHelp(this); };
}

void ClonkDialog::paint(Canvas &c) {
  if (skinned_)
    skin::paintMarble(c, rect(), background_);
  else
    c.fill(rect(), sysColor(COLOR_BTNFACE));
}

ClonkDialog *createMessageDialog(Window *owner, const std::string &text, MsgButtons buttons) {
  auto *dlg = new ClonkDialog(IDD_MESSAGE, owner);
  dlg->setTitle(res::str(50516)); // "Clonk Planet"
  dlg->item(IDC_MESSAGE_TEXT)->setText(text);
  // MessageDlg::OnInitDialog: OK / Cancel or Yes / No, no cancel button for plain messages
  const bool yes_no = buttons == MsgButtons::YesNo;
  dlg->button(IDOK)->setText(res::str(yes_no ? 50038 : 50026));
  dlg->button(IDCANCEL)->setText(res::str(yes_no ? 50024 : 50006));
  dlg->button(IDCANCEL)->setVisible(buttons != MsgButtons::OK);
  dlg->onOk = [dlg] { dlg->endModal(IDOK); };
  dlg->onCancel = [dlg] { dlg->endModal(IDCANCEL); };
  return dlg;
}

bool clonkMessage(Window *owner, const std::string &text, MsgButtons buttons) {
  std::unique_ptr<ClonkDialog> dlg(createMessageDialog(owner, text, buttons));
  return dlg->exec() == IDOK;
}
