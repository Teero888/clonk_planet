/* Landscape preview of the scenario properties (Planet.exe class at 0x41cd10): the dynamic map of
   C4MapCreator (engine/src/C4Map.cpp, launcher copy at 0x40bdf0) drawn with the material colors
   of the texture map, or the scenario's Landscape.bmp. Optionally the part that fits on the
   screen (Graphics\\Resolution) is framed. */

#pragma once

#include "GroupEdit.h"
#include "Image.h"
#include "ScenData.h"
#include "Widget.h"

#include <array>
#include <string>

// Texture map (TexMap.txt) and material colors of Material.c4g
class ScenTextureMap {
public:
  // 0x41d270: the scenario's Material.c4g, else the global one. False without materials.
  bool load(const ItemPath &scenario);
  bool localMaterials() const { return local_; }
  // C4TextureMap::GetIndex (0x40f3e0); adds unknown textures to the first free index
  int getIndex(const std::string &name, bool add);
  // palette of the map (index 0 sky, +128 underground)
  std::array<ui::Color, 256> palette{};

private:
  std::array<std::string, 128> entries_;
  bool local_ = false;
};

// C4MapCreator (0x40bdf0)
class ScenMapCreator {
public:
  void create(uint8_t *buf, int pitch, const Scen::Landscape &l, ScenTextureMap &tex, bool layers, int players);
  // the size of the created map
  int width() const { return wdt_; }
  int height() const { return hgt_; }

private:
  void setPix(int x, int y, uint8_t col);
  uint8_t getPix(int x, int y) const;
  void drawLayer(int x, int y, int size, uint8_t col);
  uint8_t *buf_ = nullptr;
  int pitch_ = 0, wdt_ = 0, hgt_ = 0;
  int exclusive_ = -1;
};

class MapPreview : public ui::Widget {
public:
  explicit MapPreview(ui::Widget *parent) : Widget(parent) {}

  // 0x41ce60: texture map and a static map (Landscape.bmp) of the scenario. False without
  // materials.
  bool load(const ItemPath &scenario);
  bool hasStaticMap() const { return static_map_; }             // 0x41d260
  bool localMaterials() const { return tex_.localMaterials(); } // 0x41d450

  // 0x41d240
  void setOptions(bool screen, bool layers, int players) {
    screen_ = screen;
    layers_ = layers;
    players_ = players;
  }
  // 0x41ce80: creates the map for the landscape settings
  void render(const Scen::Landscape &l);

  void paint(ui::Canvas &c) override; // 0x41d010

private:
  ScenTextureMap tex_;
  ScenMapCreator creator_;
  ui::Image map_;
  bool static_map_ = false;
  bool screen_ = true, layers_ = true;
  int players_ = 1;
  int map_wdt_ = 0, map_hgt_ = 0, zoom_ = 0;
};
