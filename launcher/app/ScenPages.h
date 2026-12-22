/* Pages of Scenario Properties (Planet.exe): Game (3013), Equipment (3019), Landscape (3017),
   Weather (3022), Environment (3012). */

#pragma once

#include "DefinitionDB.h"
#include "Dialog.h"
#include "GroupEdit.h"
#include "ImageList.h"
#include "ScenData.h"

#include <array>
#include <map>
#include <memory>

class IDListBox;
class ScenSlider;
class MapPreview;
namespace ui {
class ComboBox;
class UpDown;
}

struct ScenContext {
  ItemPath scenario;
  DefinitionDB defs;
};

class ScenPage : public ui::DialogPage {
public:
  ScenPage(int idd, ScenContext *ctx, ui::Widget *parent);

  virtual void load(const Scen::Core &core) = 0; // data in and OnInitDialog
  virtual void store(Scen::Core &core) = 0;      // data out

  void paint(ui::Canvas &c) override; // marble (0x420f90)
  // the control of the page: the replacement if there is one, else the template's
  ui::Control *control(int id) const;

protected:
  void setText(int id, int str_id);
  ScenSlider *slider(int id);
  IDListBox *list(int list_id, int buttons_id, int scroll_id, uint32_t category, int caption_id);
  void enable(int id, bool on);
  void show(int id, bool on);
  bool checked(int id) const { return button(id)->isChecked(); }
  // 0x42b3c0: ImageList_Draw at the place of the control
  void drawIcon(ui::Canvas &c, const ui::ImageList &strip, int index, int ctrl_id);

  ScenContext *ctx_;
  std::map<int, ui::Control *> replaced_;
};

class ScenPageGame : public ScenPage {
public:
  ScenPageGame(ScenContext *ctx, ui::Widget *parent);
  void load(const Scen::Core &core) override;
  void store(Scen::Core &core) override;
  void paint(ui::Canvas &c) override;

private:
  IDListBox *goals_, *rules_;
  ui::ComboBox *icon_;
  ui::UpDown *max_players_;
  int icon_value_ = -1; // kept if it is none of the list
  ui::ImageList icons_{16, 16}, lock_{16, 16};
};

class ScenPageEquipment : public ScenPage {
public:
  ScenPageEquipment(ScenContext *ctx, ui::Widget *parent);
  void load(const Scen::Core &core) override;
  void store(Scen::Core &core) override;

  bool selectPlayer(int player); // 0x422d20
  void setExtended(bool on);     // 0x423440

private:
  void loadPlayer(int player);       // 0x4230f0
  void savePlayer(int player);       // 0x4231c0
  void checkPlayerRadio(int player); // 0x422d00

  std::array<Scen::PlrStart, 4> players_;
  int current_ = 0;
  bool extended_ = false;
  ui::UpDown *wealth_;
  IDListBox *crew_, *base_, *vehic_, *material_, *knowledge_, *hb_material_, *hb_production_, *magic_;
};

class ScenPageLandscape : public ScenPage {
public:
  ScenPageLandscape(ScenContext *ctx, ui::Widget *parent);
  void load(const Scen::Core &core) override;
  void store(Scen::Core &core) override;
  // no materials were found
  bool materialsMissing() const { return materials_missing_; }

private:
  void storeControls(); // 0x421cc0
  void redraw();        // 0x421dc0
  void updateEnable();  // 0x421e00

  Scen::Landscape l_;
  MapPreview *preview_;
  ScenSlider *width_, *height_, *zoom_, *amplitude_, *phase_, *period_, *random_, *water_;
  int map_type_ = 0; // 0 dynamic, 1 static, 2 exact
  int players_ = 0;  // radio index of "Preview for"
  bool materials_missing_ = false;
};

class ScenPageEnvironment : public ScenPage {
public:
  ScenPageEnvironment(ScenContext *ctx, ui::Widget *parent);
  void load(const Scen::Core &core) override;
  void store(Scen::Core &core) override;

private:
  IDListBox *animals_, *nests_, *vegetation_, *in_earth_, *environment_;
  ScenSlider *veg_level_, *in_earth_level_;
};

class ScenPageWeather : public ScenPage {
public:
  ScenPageWeather(ScenContext *ctx, ui::Widget *parent);
  void load(const Scen::Core &core) override;
  void store(Scen::Core &core) override;
  void paint(ui::Canvas &c) override;

private:
  ScenSlider *climate_, *season_, *time_, *rain_, *thunder_, *wind_, *earthquake_, *volcano_, *meteorite_, *gravity_;
  ui::ImageList icons_{32, 32};
};
