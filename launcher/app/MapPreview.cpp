#include "MapPreview.h"

#include "DefinitionDB.h"
#include "Launcher.h"
#include "TextDoc.h"

#include <algorithm>
#include <math.h>
#include <string.h>

using namespace ui;

namespace {

Size screenResolution() {
  // C4ConfigGraphics::DetermineResolution (Graphics\\Resolution)
  switch (launcher::cfgInt("Graphics\\Resolution", 1)) {
  case 0: return {320, 240};
  case 2: return {800, 600};
  case 3: return {1024, 768};
  case 4: return {1280, 1024};
  default: return {640, 480};
  }
}

} // namespace

// ======================================================================================= texture map

bool ScenTextureMap::load(const ItemPath &scenario) {
  // 0x41d270
  entries_.fill({});
  palette.fill(rgb(0, 0, 0));
  C4Group scen, grp;
  local_ = GroupEdit::open(scenario, scen) && scen.hasEntry("Material.c4g") && GroupEdit::open(scenario.child("Material.c4g"), grp);
  if (!local_) {
    grp = C4Group();
    GroupEdit::open(ItemPath(joinPath(DefinitionDB::gameDir(), "Material.c4g")), grp);
  }
  // TexMap.txt: "index=Material-Texture"
  for (std::string line : splitString(grp.getFileAsString("TexMap.txt"), '\n')) {
    line.erase(std::remove(line.begin(), line.end(), '\r'), line.end());
    line = trimmed(line);
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos)
      continue;
    const int idx = toInt(line, -1);
    if (idx >= 0 && idx < 128)
      entries_[idx] = trimmed(line.substr(eq + 1));
  }
  // materials: name and first color
  std::vector<std::pair<std::string, Color>> mats;
  for (const C4GroupEntry &e : grp.getEntries()) {
    if (!endsWithNoCase(e.name, ".c4m"))
      continue;
    const TextDoc m(grp.getFile(e.name));
    std::vector<int> c = m.getInts("Material", "Color");
    c.resize(3, 0);
    mats.push_back({m.get("Material", "Name"), rgb(c[0] & 0xFF, c[1] & 0xFF, c[2] & 0xFF)});
  }
  for (int i = 0; i < 128; ++i) {
    const std::string mat = entries_[i].substr(0, entries_[i].find('-')); // SpanExcluding("-")
    const auto it = std::find_if(mats.begin(), mats.end(), [&](const auto &m) { return equalsNoCase(m.first, mat); });
    palette[i] = it == mats.end() ? rgb(i, i, i) : it->second;
    if (it != mats.end())
      palette[i + 128] = palette[i];
  }
  palette[0] = rgb(100, 100, 255);
  return !mats.empty();
}

int ScenTextureMap::getIndex(const std::string &name, bool add) {
  for (int i = 0; i < 128; ++i)
    if (!entries_[i].empty() && equalsNoCase(entries_[i], name))
      return i;
  if (add)
    for (int i = 1; i < 128; ++i)
      if (entries_[i].empty()) {
        entries_[i] = name;
        return i;
      }
  return 0;
}

// ======================================================================================= map creator

void ScenMapCreator::setPix(int x, int y, uint8_t col) {
  if (x < 0 || x >= wdt_ || y < 0 || y >= hgt_)
    return;
  if (exclusive_ > -1 && getPix(x, y) != exclusive_)
    return;
  buf_[pitch_ * y + x] = col;
}

uint8_t ScenMapCreator::getPix(int x, int y) const {
  if (x < 0 || x >= wdt_ || y < 0 || y >= hgt_)
    return 0;
  return buf_[pitch_ * y + x];
}

void ScenMapCreator::drawLayer(int x, int y, int size, uint8_t col) {
  for (int cnt = 0; cnt < size; ++cnt) {
    x += Scen::random(9) - 4;
    y += Scen::random(3) - 1;
    for (int cnt2 = Scen::random(3); cnt2 < 5; ++cnt2) {
      setPix(x + cnt2, y, col);
      setPix(x + cnt2 + 1, y + 1, col);
    }
  }
}

void ScenMapCreator::create(uint8_t *buf, int pitch, const Scen::Landscape &l, ScenTextureMap &tex, bool layers, int players) {
  // C4MapCreator::Create
  const double pi = 3.1415926535;
  const double fullperiod = 20.0 * pi;
  const int map_ift = 128;
  if (!buf)
    return;
  players = std::clamp(players, 1, 4);
  buf_ = buf;
  pitch_ = pitch;
  l.getMapSize(wdt_, hgt_, players);
  memset(buf_, 0, size_t(pitch_) * hgt_);

  // surface
  std::string earth = l.material.substr(0, 31);
  if (earth.find('-') == std::string::npos)
    earth += "-Smooth";
  uint8_t ccol = uint8_t(tex.getIndex(earth, true) + map_ift);
  const float amplitude = float(l.amplitude.evaluate());
  const float phase = float(l.phase.evaluate());
  float period = float(l.period.evaluate());
  if (l.mapPlayerExtend)
    period *= players;
  const float natural = float(l.random.evaluate());
  const int level0 = std::min(wdt_, hgt_) / 2;
  const int maxrange = level0 * 3 / 4;
  double rnd_cy = double(Scen::random(2000 + 1) - 1000) / 1000.0;
  double rnd_tend = double(Scen::random(200 + 1) - 100) / 20000.0;
  for (int cx = 0; cx < wdt_; ++cx) {
    rnd_cy += rnd_tend;
    rnd_tend += double(Scen::random(100 + 1) - 50) / 10000;
    if (rnd_tend > +0.05)
      rnd_tend = +0.05;
    if (rnd_tend < -0.05)
      rnd_tend = -0.05;
    if (rnd_cy < -0.5)
      rnd_tend += 0.01;
    if (rnd_cy > +0.5)
      rnd_tend -= 0.01;
    const double cy_natural = rnd_cy * natural / 100.0;
    const double cy_curve = sin(fullperiod * period / 100.0 * float(cx) / float(wdt_) + 2.0 * pi * phase / 100.0) *
                amplitude / 100.0;
    const int cy = level0 + std::clamp(int(float(maxrange) * (cy_curve + cy_natural)), -maxrange, +maxrange);
    setPix(cx, cy, ccol);
  }

  // raise bottom to surface
  ccol = uint8_t(tex.getIndex(earth, true) + map_ift);
  for (int cx = 0; cx < wdt_; ++cx)
    for (int cy = hgt_ - 1; cy >= 0 && !getPix(cx, cy); --cy)
      setPix(cx, cy, ccol);

  // raise liquid level
  exclusive_ = 0;
  std::string liquid = l.liquid.substr(0, 31);
  if (liquid.find('-') == std::string::npos)
    liquid += "-Smooth";
  ccol = uint8_t(tex.getIndex(liquid, true));
  const int wtr_level = l.liquidLevel.evaluate();
  for (int cx = 0; cx < wdt_; ++cx)
    for (int cy = hgt_ * (100 - wtr_level) / 100; cy < hgt_; ++cy)
      setPix(cx, cy, ccol);
  exclusive_ = -1;

  // layers
  if (layers) {
    exclusive_ = uint8_t(tex.getIndex(earth, true) + map_ift);
    for (int cl = 0; cl < Scen::NameList::Size; ++cl) {
      if (l.layers.names[cl].empty())
        continue;
      std::string layer = l.layers.names[cl].substr(0, 31);
      if (layer.find('-') == std::string::npos)
        layer += "-Rough";
      ccol = uint8_t(tex.getIndex(layer, true) + map_ift);
      const int layer_num = l.layers.counts[cl] * wdt_ * hgt_ / 15000;
      for (int cnt = 0; cnt < layer_num; ++cnt) {
        const int sptx = Scen::random(wdt_);
        int spty = 0;
        while (spty < hgt_ && getPix(sptx, spty) != exclusive_)
          ++spty;
        spty += 5 + Scen::random((hgt_ - spty) - 10);
        drawLayer(sptx, spty, Scen::random(15), ccol);
      }
    }
    exclusive_ = -1;
  }
}

// ======================================================================================= widget

bool MapPreview::load(const ItemPath &scenario) {
  // 0x41ce60 = 0x41d270 (texture map) + 0x41d190 (Landscape.bmp)
  const bool ok = tex_.load(scenario);
  map_ = Image::decode(GroupEdit::readFile(scenario, "Landscape.bmp"));
  static_map_ = !map_.empty();
  if (static_map_) {
    map_wdt_ = map_.width();
    map_hgt_ = map_.height();
  }
  return ok;
}

void MapPreview::render(const Scen::Landscape &l) {
  // 0x41ce80; the sky color from SkyFade (0x41d1e0: the last three values)
  const auto &f = l.skyDefFade;
  tex_.palette[0] = f[3] + f[4] + f[5] == 0 ? rgb(100, 100, 255) : rgb(f[3] & 0xFF, f[4] & 0xFF, f[5] & 0xFF);
  update();
  if (static_map_) {
    zoom_ = l.mapZoom.evaluate();
    return;
  }
  const int players = l.mapPlayerExtend ? players_ : 1;
  // the size is evaluated again by the creator (random deviations): room for the largest map
  const int pitch = (std::max(l.mapWdt.max, l.mapWdt.min) + 3) & ~3, rows = std::max(l.mapHgt.max, l.mapHgt.min);
  if (pitch <= 0 || rows <= 0 || pitch > 10000 || rows > 10000)
    return;
  // in the original's order, for the same random sequence
  l.getMapSize(map_wdt_, map_hgt_, players);
  zoom_ = l.mapZoom.evaluate();
  std::vector<uint8_t> buf((size_t)pitch * rows, 0);
  creator_.create(buf.data(), pitch, l, tex_, layers_, players);
  map_wdt_ = creator_.width();
  map_hgt_ = creator_.height();
  map_ = Image(map_wdt_, map_hgt_);
  for (int y = 0; y < map_hgt_; ++y)
    for (int x = 0; x < map_wdt_; ++x)
      map_.setPixel(x, y, tex_.palette[buf[(size_t)y * pitch + x]]);
}

void MapPreview::paint(Canvas &c) {
  const Rect r = c.edge(rect(), EDGE_SUNKEN, BF_RECT);
  c.fill(r, rgb(255, 255, 255));
  if (map_.empty())
    return;
  // 0x401be0: fit into the client rect
  const int bw = map_.width(), bh = map_.height();
  int dw = r.width(), dh = r.height();
  if (bh < bw)
    dh = std::min(dw * bh / bw, dh);
  else
    dw = std::min(dh * bw / bh, dw);
  c.stretch(map_, Rect::xywh(r.left, r.top, dw, dh));
  if (!screen_ || !map_wdt_ || !map_hgt_ || !zoom_)
    return;
  // 0x41d010: the part of the map on the screen, framed with a hatched brush (HS_BDIAGONAL, black
  // on white)
  const Size res = screenResolution();
  const int fw = std::min(res.w * dw / (zoom_ * map_wdt_), dw), fh = std::min(dh * res.h / (zoom_ * map_hgt_), dh);
  auto px = [&](int x, int y) { c.pixel(r.left + x, r.top + y, (x + y) % 8 == 7 ? rgb(0, 0, 0) : rgb(255, 255, 255)); };
  for (int x = 0; x < fw; ++x) {
    px(x, 0);
    px(x, fh - 1);
  }
  for (int y = 0; y < fh; ++y) {
    px(0, y);
    px(fw - 1, y);
  }
}
