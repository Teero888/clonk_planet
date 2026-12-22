#include "PlayerProperties.h"

#include "Res.h"
#include "TextDoc.h"
#include "UpDown.h"

#include <algorithm>

using namespace ui;

namespace {
constexpr int COLORS = 6, CONTROLS = 5, GAMEPAD = 4;
}

PlayerPropertiesDialog::PlayerPropertiesDialog(Window *owner, const std::string &player_name) : ClonkDialog(3023, owner) {
  setTitle(res::format(50521, {player_name})); // "Player Properties - %s"
  button(IDOK)->setText(res::str(50026));
  button(IDCANCEL)->setText(res::str(50006));
  item(2273)->setText(res::controlText(3023, 2273));
  item(2275)->setText(res::controlText(3023, 2275));
  UpDown *color = item<UpDown>(IDC_COLOR_SPIN), *control = item<UpDown>(IDC_CONTROL_SPIN);
  color->setRange(0, COLORS - 1);
  control->setRange(0, CONTROLS - 1);
  color->onScroll = [this](int pos) {
    color_ = pos;
    update();
  };
  control->onScroll = [this](int pos) {
    control_ = pos;
    update();
  };
  button(IDC_MOUSE_BUTTON)->onClick = [this] { toggleMouse(); };
}

void PlayerPropertiesDialog::setValues(int color, int control, int mouse) {
  color_ = std::clamp(color, 0, COLORS - 1);
  control_ = std::clamp(control, 0, CONTROLS - 1);
  mouse_ = mouse != 0;
  item<UpDown>(IDC_COLOR_SPIN)->setPos(color_);
  item<UpDown>(IDC_CONTROL_SPIN)->setPos(control_);
  update();
}

void PlayerPropertiesDialog::toggleMouse() {
  mouse_ = !mouse_;
  update();
}

void PlayerPropertiesDialog::mouseDown(const MouseEvent &e) {
  if (e.button == MouseButton::Left && item(IDC_MOUSE)->geometry().contains(e.pos))
    toggleMouse();
  else
    ClonkDialog::mouseDown(e);
}

void PlayerPropertiesDialog::paintOverlay(Canvas &c) {
  // the pictures stretched over the frames, inside their edges (PlayerProperties.png)
  auto picture = [&](int id, int bitmap, int width, int index) {
    const Image &strip = res::bitmap(bitmap);
    const Rect r = item(id)->geometry();
    const auto state = c.save();
    c.clip(r.inflated(-2, -2));
    c.stretch(strip.copy(Rect::xywh(index * width, 0, width, strip.height())), r);
    c.restore(state);
  };
  picture(IDC_COLOR, 1007, 100, color_);
  picture(IDC_CONTROL, 1009, 132, control_);
  // no mouse control together with the game pad
  picture(IDC_MOUSE, 1017, 90, mouse_ && control_ != GAMEPAD ? 0 : 1);
}

bool editPlayerProperties(Window *owner, const ItemPath &player, const std::string &name) {
  // ExplorerDlg::OnPropertiesClicked (0x414150)
  C4Group grp;
  if (!GroupEdit::open(player, grp))
    return false;
  TextDoc doc(grp.getFile("Player.txt"));
  PlayerPropertiesDialog dlg(owner, name);
  dlg.setValues(doc.getInt("Preferences", "Color"), doc.getInt("Preferences", "Control", 1), doc.getInt("Preferences", "Mouse", 1));
  if (dlg.exec() != IDOK)
    return false;
  doc.setInt("Preferences", "Color", dlg.color());
  doc.setInt("Preferences", "Control", dlg.control());
  doc.setInt("Preferences", "Mouse", dlg.mouse());
  if (GroupEdit::writeFile(player, "Player.txt", doc.toBytes()))
    return true;
  clonkMessage(owner, res::str(50606)); // "File modification failure."
  return false;
}
