#include "ScenPages.h"

#include "IDListCtrl.h"
#include "MapPreview.h"
#include "Res.h"

using namespace ui;

namespace {
enum LandscapeIds {
  L_WIDTH_LABEL = 2374, L_WIDTH = 2255, L_HEIGHT_LABEL = 2304, L_HEIGHT = 2231, L_ZOOM_LABEL = 2379,
  L_ZOOM = 2257, L_ZOOM_EDIT = 2158, L_AMPLITUDE_LABEL = 2265, L_AMPLITUDE = 2222, L_PHASE_LABEL = 2328,
  L_PHASE = 2242, L_PERIOD_LABEL = 2327, L_PERIOD = 2241, L_RANDOM_LABEL = 2337, L_RANDOM = 2244,
  L_WATER_LABEL = 2373, L_WATER = 2254, L_OPEN_TOP = 2093, L_OPEN_BOTTOM = 2092, L_PLAYER_EXTEND = 2088,
  L_MAP_TYPE = 2318, L_PREVIEW = 2107, L_SHOW = 2349, L_SHOW_SCREEN = 2099, L_SHOW_LAYERS = 2097,
  L_PREVIEW_FOR = 2330, L_PLAYERS1 = 2210,
};
}

ScenPageLandscape::ScenPageLandscape(ScenContext *ctx, Widget *parent)
  : ScenPage(3017, ctx, parent) {
  width_ = slider(L_WIDTH);
  height_ = slider(L_HEIGHT);
  zoom_ = slider(L_ZOOM);
  amplitude_ = slider(L_AMPLITUDE);
  phase_ = slider(L_PHASE);
  period_ = slider(L_PERIOD);
  random_ = slider(L_RANDOM);
  water_ = slider(L_WATER);
  preview_ = new MapPreview(this);
  preview_->setGeometry(item(L_PREVIEW)->geometry());
  item(L_PREVIEW)->hide();
  // 0x421590 ctor: screen size and layers shown, preview for 1 player
  button(L_SHOW_SCREEN)->setChecked(true);
  button(L_SHOW_LAYERS)->setChecked(true);
  button(L_PLAYERS1)->setChecked(true);

  // message map: every slider (code 7) redraws the map and shows the zoom factor
  for (ScenSlider *s : {width_, height_, zoom_, amplitude_, phase_, period_, random_, water_})
    s->onChanged = [this] {
      // ScenPageLandscape::On22550x7
      redraw();
      item(L_ZOOM_EDIT)->setText(std::to_string(zoom_->value())); // 0x421f80
    };
  // ScenPageLandscape::OnMapPlayerExtendClicked
  button(L_PLAYER_EXTEND)->onClick = [this] {
    redraw();
    updateEnable();
  };
  // ScenPageLandscape::OnOpenBottomClicked (the other check boxes and radios)
  for (int id : std::initializer_list<int>{L_OPEN_BOTTOM, L_OPEN_TOP, L_SHOW_LAYERS, L_SHOW_SCREEN, L_PLAYERS1, L_PLAYERS1 + 1, L_PLAYERS1 + 2,
                   L_PLAYERS1 + 3})
    button(id)->onClick = [this] { redraw(); };
}

void ScenPageLandscape::load(const Scen::Core &core) {
  // 0x421960 / 0x421bc0
  l_ = core.landscape;
  width_->setSVal(l_.mapWdt);
  height_->setSVal(l_.mapHgt);
  zoom_->setSVal(l_.mapZoom);
  amplitude_->setSVal(l_.amplitude);
  phase_->setSVal(l_.phase);
  period_->setSVal(l_.period);
  random_->setSVal(l_.random);
  water_->setSVal(l_.liquidLevel);
  item(L_ZOOM_EDIT)->setText(std::to_string(l_.mapZoom.evaluate()));
  button(L_PLAYER_EXTEND)->setChecked(l_.mapPlayerExtend && !preview_->hasStaticMap());
  button(L_OPEN_BOTTOM)->setChecked(l_.bottomOpen);
  button(L_OPEN_TOP)->setChecked(l_.topOpen);

  // OnInitDialog
  width_->applyColor(0xff);
  height_->applyColor(0xd7);
  zoom_->applyColor(0xc3);
  amplitude_->applyColor(0xd700);
  period_->applyColor(0xaf00);
  phase_->applyColor(0xc300);
  random_->applyColor(0x9b00);
  water_->applyColor(0xff0000);
  height_->setRndDrag(false);
  zoom_->setRndDrag(false);
  width_->setRndDrag(false);
  materials_missing_ = !preview_->load(ctx_->scenario);
  preview_->setOptions(checked(L_SHOW_SCREEN), checked(L_SHOW_LAYERS),
                         players_ + 1);
  preview_->render(l_);
  map_type_ = 0;
  if (preview_->hasStaticMap())
    map_type_ = 1;
  if (l_.exactLandscape)
    map_type_ = 2;
  updateEnable();
  // 0x4219c0
  setText(L_WIDTH_LABEL, 50370);
  setText(L_WATER_LABEL, 50367);
  setText(L_SHOW, 50317);
  setText(L_RANDOM_LABEL, 50284);
  setText(L_PREVIEW_FOR, 50276);
  setText(L_PHASE_LABEL, 50262);
  setText(L_PERIOD_LABEL, 50261);
  setText(L_ZOOM_LABEL, 50375);
  setText(L_HEIGHT_LABEL, 50198);
  setText(L_AMPLITUDE_LABEL, 50104);
  for (int p = 0; p < 4; ++p)
    setText(L_PLAYERS1 + p, 50271 + p);
  setText(L_SHOW_SCREEN, 50320);
  setText(L_SHOW_LAYERS, 50318);
  setText(L_OPEN_TOP, 50258);
  setText(L_OPEN_BOTTOM, 50256);
  setText(L_PLAYER_EXTEND, 50225);
  std::string type = res::str(map_type_ == 0 ? 50163 : map_type_ == 1 ? 50335 : 50176);
  if (preview_->localMaterials())
    type += res::str(50218);
  type += ":";
  item(L_MAP_TYPE)->setText(type);
}

void ScenPageLandscape::storeControls() {
  // 0x421cc0 (UpdateData(TRUE) and the sliders)
  l_.mapWdt = width_->sval();
  l_.mapHgt = height_->sval();
  l_.mapZoom = zoom_->sval();
  l_.amplitude = amplitude_->sval();
  l_.phase = phase_->sval();
  l_.period = period_->sval();
  l_.random = random_->sval();
  l_.liquidLevel = water_->sval();
  l_.mapPlayerExtend = checked(L_PLAYER_EXTEND) ? 1 : 0;
  l_.topOpen = checked(L_OPEN_TOP) ? 1 : 0;
  l_.bottomOpen = checked(L_OPEN_BOTTOM) ? 1 : 0;
  players_ = 0;
  for (int p = 0; p < 4; ++p)
    if (checked(L_PLAYERS1 + p))
      players_ = p;
}

void ScenPageLandscape::redraw() {
  // 0x421dc0
  storeControls();
  preview_->setOptions(checked(L_SHOW_SCREEN), checked(L_SHOW_LAYERS),
                         players_ + 1);
  preview_->render(l_);
}

void ScenPageLandscape::updateEnable() {
  // 0x421e00
  const bool extend = checked(L_PLAYER_EXTEND);
  enable(L_PREVIEW_FOR, extend);
  for (int p = 0; p < 4; ++p)
    enable(L_PLAYERS1 + p, extend);
  const bool dynamic = map_type_ == 0;
  enable(L_WIDTH, dynamic);
  enable(L_HEIGHT, dynamic);
  enable(L_ZOOM, map_type_ != 2);
  enable(L_AMPLITUDE, dynamic);
  enable(L_PHASE, dynamic);
  enable(L_PERIOD, dynamic);
  enable(L_RANDOM, dynamic);
  enable(L_WATER, dynamic);
  enable(L_SHOW_LAYERS, dynamic);
  enable(L_PLAYER_EXTEND, dynamic);
}

void ScenPageLandscape::store(Scen::Core &core) {
  // 0x421990
  storeControls();
  core.landscape.mapWdt = l_.mapWdt;
  core.landscape.mapHgt = l_.mapHgt;
  core.landscape.mapZoom = l_.mapZoom;
  core.landscape.amplitude = l_.amplitude;
  core.landscape.phase = l_.phase;
  core.landscape.period = l_.period;
  core.landscape.random = l_.random;
  core.landscape.liquidLevel = l_.liquidLevel;
  core.landscape.mapPlayerExtend = l_.mapPlayerExtend;
  core.landscape.topOpen = l_.topOpen;
  core.landscape.bottomOpen = l_.bottomOpen;
}
