#include "ScenPages.h"

#include "ClonkDialog.h"
#include "ComboBox.h"
#include "Edit.h"
#include "IDListCtrl.h"
#include "MapPreview.h"
#include "Res.h"
#include "Skin.h"
#include "UpDown.h"

using namespace ui;

namespace {
constexpr Color MASK = rgb(255, 0, 255);
}

// ======================================================================================= ScenPage

ScenPage::ScenPage(int idd, ScenContext *ctx, Widget *parent) : DialogPage(parent, res::dialog(idd), {6, 13}, res::sysFont()), ctx_(ctx) {
  skin::skinControls(this);
}

void ScenPage::paint(Canvas &c) { skin::paintMarble(c, rect()); }

Control *ScenPage::control(int id) const {
  auto it = replaced_.find(id);
  return it != replaced_.end() ? it->second : item(id);
}

void ScenPage::setText(int id, int str_id) { item(id)->setText(res::str(str_id)); }

ScenSlider *ScenPage::slider(int id) {
  auto *s = new ScenSlider(item(id));
  replaced_[id] = s;
  return s;
}

IDListBox *ScenPage::list(int list_id, int buttons_id, int scroll_id, uint32_t category, int caption_id) {
  auto *lb = new IDListBox(item(list_id));
  replaced_[list_id] = lb;
  auto *buttons = new IDListButtons(item(buttons_id));
  replaced_[buttons_id] = buttons;
  lb->init(category, caption_id, &ctx_->defs, buttons, slider(scroll_id));
  return lb;
}

void ScenPage::enable(int id, bool on) { control(id)->setEnabled(on); }

void ScenPage::show(int id, bool on) { control(id)->setVisible(on); }

void ScenPage::drawIcon(Canvas &c, const ImageList &strip, int index, int ctrl_id) {
  const Point p = item(ctrl_id)->pos();
  strip.draw(c, index, p.x, p.y);
}

// ======================================================================================= Game

namespace {
enum GameIds {
  G_LOCK = 2109, G_ACCESS_LABEL = 2264, G_ACCESS = 2074, G_MAXPLAYER_LABEL = 2319, G_MAXPLAYER = 2146,
  G_ICON_LABEL = 2307, G_ICON = 2106, G_GOALS_LABEL = 2300, G_GOALS = 2196, G_GOALS_BUTTONS = 2065,
  G_GOALS_SCROLL = 2229, G_RULES_LABEL = 2341, G_RULES = 2201, G_RULES_BUTTONS = 2069, G_RULES_SCROLL = 2245,
};
}

ScenPageGame::ScenPageGame(ScenContext *ctx, Widget *parent) : ScenPage(3013, ctx, parent) {
  goals_ = list(G_GOALS, G_GOALS_BUTTONS, G_GOALS_SCROLL, C4D::Goal, 51704);
  rules_ = list(G_RULES, G_RULES_BUTTONS, G_RULES_SCROLL, C4D::Rule, 51712);
  rules_->setShowCounts(false);
  max_players_ = item<UpDown>(2261);
  max_players_->setRange(1, 12); // UDM_SETRANGE 0x1000c
  // 0x4184f0
  setText(G_GOALS_LABEL, 50187);
  setText(G_RULES_LABEL, 50295);
  setText(G_MAXPLAYER_LABEL, 50228);
  setText(G_ICON_LABEL, 50203);
  setText(G_ACCESS_LABEL, 50100);
  setText(G_ACCESS, 50171);
  // 0x402360(1013, 16, 16, ...): owner drawn combo box with the scenario icons
  icons_.addMasked(res::bitmap(1013), MASK);
  lock_.addMasked(res::bitmap(1011), MASK);
  icon_ = item<ComboBox>(G_ICON);
  icon_->setItemHeight(16);
  icon_->onDrawItem = [this](Canvas &c, const Rect &r, int index, bool selected, bool, bool) {
    c.fill(r, sysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    if (index >= 0 && index < icons_.count())
      icons_.draw(c, index, r.left, r.top);
  };
  for (int i = 0; i < icons_.count(); ++i)
    icon_->addString("");
}

void ScenPageGame::load(const Scen::Core &core) {
  // 0x4186a0 and OnInitDialog
  goals_->setList(core.goals);
  rules_->setList(core.rules);
  button(G_ACCESS)->setChecked(core.roundOptions != 0);
  icon_value_ = core.icon;
  icon_->setCurSel(core.icon >= 0 && core.icon < icon_->count() ? core.icon : -1);
  max_players_->setPos(core.maxPlayer);
  if (core.noInitialize)
    for (int id : {G_GOALS_LABEL, G_GOALS, G_GOALS_BUTTONS, G_GOALS_SCROLL, G_RULES_LABEL, G_RULES, G_RULES_BUTTONS, G_RULES_SCROLL})
      enable(id, false);
}

void ScenPageGame::store(Scen::Core &core) {
  // 0x418710
  core.goals = goals_->list();
  core.rules = rules_->list();
  core.roundOptions = checked(G_ACCESS) ? 1 : 0;
  core.icon = icon_->curSel() >= 0 ? icon_->curSel() : icon_value_;
  core.maxPlayer = max_players_->pos();
}

void ScenPageGame::paint(Canvas &c) {
  ScenPage::paint(c);
  drawIcon(c, lock_, 5, G_LOCK);
}

// ======================================================================================= Environment

namespace {
enum EnvIds {
  E_ANIMALS_LABEL = 2266, E_ANIMALS = 2192, E_ANIMALS_BUTTONS = 2062, E_ANIMALS_SCROLL = 2223,
  E_VEG_LABEL = 2367, E_VEG = 2204, E_VEG_BUTTONS = 2071, E_VEG_SCROLL = 2250,
  E_VEG_AMOUNT_LABEL = 2366, E_VEG_AMOUNT = 2251,
  E_NESTS_LABEL = 2326, E_NESTS = 2200, E_NESTS_BUTTONS = 2068, E_NESTS_SCROLL = 2240,
  E_INEARTH_LABEL = 2309, E_INEARTH = 2198, E_INEARTH_BUTTONS = 2066, E_INEARTH_SCROLL = 2234,
  E_INEARTH_AMOUNT_LABEL = 2308, E_INEARTH_AMOUNT = 2235,
  E_ENV_LABEL = 2295, E_ENV = 2195, E_ENV_BUTTONS = 2064, E_ENV_SCROLL = 2228,
};
}

ScenPageEnvironment::ScenPageEnvironment(ScenContext *ctx, Widget *parent)
  : ScenPage(3012, ctx, parent) {
  // ScenPageEnvironment::OnInitDialog
  setText(E_ANIMALS_LABEL, 50105);
  setText(E_NESTS_LABEL, 50243);
  setText(E_VEG_LABEL, 50356);
  setText(E_VEG_AMOUNT_LABEL, 50355);
  setText(E_INEARTH_LABEL, 50207);
  setText(E_INEARTH_AMOUNT_LABEL, 50206);
  setText(E_ENV_LABEL, 50174);
  animals_ = list(E_ANIMALS, E_ANIMALS_BUTTONS, E_ANIMALS_SCROLL, C4D::SelectAnimal, 51700);
  nests_ = list(E_NESTS, E_NESTS_BUTTONS, E_NESTS_SCROLL, C4D::SelectNest, 51710);
  vegetation_ = list(E_VEG, E_VEG_BUTTONS, E_VEG_SCROLL, C4D::SelectVegetation, 51714);
  in_earth_ = list(E_INEARTH, E_INEARTH_BUTTONS, E_INEARTH_SCROLL, C4D::SelectInEarth, 51706);
  environment_ = list(E_ENV, E_ENV_BUTTONS, E_ENV_SCROLL, C4D::Environment, 51703);
  veg_level_ = slider(E_VEG_AMOUNT);
  in_earth_level_ = slider(E_INEARTH_AMOUNT);
}

void ScenPageEnvironment::load(const Scen::Core &core) {
  // 0x420b40 + OnInitDialog
  animals_->setList(core.animals);
  nests_->setList(core.nests);
  vegetation_->setList(core.landscape.vegetation);
  in_earth_->setList(core.landscape.inEarth);
  veg_level_->setSVal(core.landscape.vegLevel);
  in_earth_level_->setSVal(core.landscape.inEarthLevel);
  environment_->setList(core.environment);
  veg_level_->applyColor(0);
  in_earth_level_->applyColor(0);
  if (core.noInitialize) {
    for (int id : {E_VEG_LABEL, E_VEG_AMOUNT_LABEL, E_NESTS_LABEL, E_INEARTH_LABEL, E_INEARTH_AMOUNT_LABEL,
                       E_ANIMALS_LABEL, E_ENV_LABEL, E_VEG_AMOUNT, E_INEARTH_AMOUNT, E_VEG, E_NESTS, E_INEARTH, E_ANIMALS,
                       E_ENV, E_VEG_SCROLL, E_NESTS_SCROLL, E_INEARTH_SCROLL, E_ANIMALS_SCROLL, E_ENV_SCROLL, E_VEG_BUTTONS,
                       E_NESTS_BUTTONS, E_INEARTH_BUTTONS, E_ANIMALS_BUTTONS, E_ENV_BUTTONS})
      enable(id, false);
  }
  // no environment definitions: the environment objects are hidden
  if (ctx_->defs.count(C4D::Environment) == 0) {
    show(E_ENV_LABEL, false);
    show(E_ENV_BUTTONS, false);
    show(E_ENV, false);
    show(E_ENV_SCROLL, false);
  }
}

void ScenPageEnvironment::store(Scen::Core &core) {
  // 0x420be0
  core.animals = animals_->list();
  core.nests = nests_->list();
  core.landscape.vegetation = vegetation_->list();
  core.landscape.inEarth = in_earth_->list();
  core.landscape.vegLevel = veg_level_->sval();
  core.landscape.inEarthLevel = in_earth_level_->sval();
  core.environment = environment_->list();
}

// ======================================================================================= Weather

namespace {
enum WeatherIds {
  W_CLIMATE = 2225, W_SEASON = 2246, W_TIME = 2249, W_RAIN = 2243, W_THUNDER = 2248, W_WIND = 2256,
  W_EARTHQUAKE = 2227, W_VOLCANO = 2253, W_METEORITE = 2239, W_GRAVITY = 2230,
};
}

ScenPageWeather::ScenPageWeather(ScenContext *ctx, Widget *parent) : ScenPage(3022, ctx, parent) {
  // 0x433bf0
  const std::pair<int, int> texts[] = {
    {2270, 50133}, {2271, 50134}, {2272, 50135}, {2344, 50298}, {2345, 50299}, {2346, 50300}, {2362, 50344},
    {2363, 50345}, {2364, 50346}, {2334, 50281}, {2359, 50341}, {2375, 50371}, {2335, 50282}, {2360, 50342},
    {2376, 50372}, {2336, 50283}, {2361, 50343}, {2377, 50373}, {2291, 50164}, {2292, 50165}, {2293, 50166},
    {2369, 50363}, {2370, 50364}, {2371, 50365}, {2321, 50234}, {2322, 50235}, {2323, 50236}, {2301, 50194},
    {2302, 50195}, {2303, 50196}};
  for (const auto &t : texts)
    setText(t.first, t.second);
  icons_.addMasked(res::bitmap(1012), MASK);
  climate_ = slider(W_CLIMATE);
  season_ = slider(W_SEASON);
  time_ = slider(W_TIME);
  rain_ = slider(W_RAIN);
  thunder_ = slider(W_THUNDER);
  wind_ = slider(W_WIND);
  earthquake_ = slider(W_EARTHQUAKE);
  volcano_ = slider(W_VOLCANO);
  meteorite_ = slider(W_METEORITE);
  gravity_ = slider(W_GRAVITY);
}

void ScenPageWeather::load(const Scen::Core &core) {
  // 0x433eb0 + OnInitDialog
  climate_->setSVal(core.climate);
  season_->setSVal(core.startSeason);
  time_->setSVal(core.yearSpeed);
  rain_->setSVal(core.rain);
  thunder_->setSVal(core.lightning);
  wind_->setSVal(core.wind);
  earthquake_->setSVal(core.earthquake);
  volcano_->setSVal(core.volcano);
  meteorite_->setSVal(core.meteorite);
  gravity_->setSVal(core.landscape.gravity);
  climate_->applyColor(0x50a0c8);
  season_->applyColor(0x2878a0);
  time_->applyColor(0x5078);
  rain_->applyColor(0x822828);
  thunder_->applyColor(0xc85a5a);
  wind_->applyColor(0xfa8c8c);
  earthquake_->applyColor(0x3250ff);
  volcano_->applyColor(0x1e3cdc);
  meteorite_->applyColor(0x1ec8);
  gravity_->applyColor(0x505050);
}

void ScenPageWeather::store(Scen::Core &core) {
  // 0x433de0
  core.climate = climate_->sval();
  core.startSeason = season_->sval();
  core.yearSpeed = time_->sval();
  core.rain = rain_->sval();
  core.lightning = thunder_->sval();
  core.wind = wind_->sval();
  core.earthquake = earthquake_->sval();
  core.volcano = volcano_->sval();
  core.meteorite = meteorite_->sval();
  core.landscape.gravity = gravity_->sval();
}

void ScenPageWeather::paint(Canvas &c) {
  // icons of bitmap 1012
  ScenPage::paint(c);
  const std::pair<int, int> icons[] = {{2001, 0}, {2020, 1}, {2022, 2}, {2019, 3}, {2021, 4}, {2024, 5}, {2017, 6}, {2023, 7}, {2018, 8}};
  for (const auto &i : icons)
    drawIcon(c, icons_, i.second, i.first);
}
