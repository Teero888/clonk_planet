/* Object definitions as the launcher's scenario dialogs know them (Planet.exe C4DefList at
   0x406470 / 0x40f9f0): id, localised name, category, value, MaxUserSelect, description and the
   32x32 picture (DefCore Picture rect of Graphics.bmp, palette index 0 transparent).

   Definitions come from the modules the scenario uses (its [Definitions] or the activated
   definition packs), from the .c4f folders around the scenario and from the scenario itself. The
   first definition of an id wins, like C4DefList::Add without overwrite. Texts are UTF-8. */

#pragma once

#include "GroupEdit.h"
#include "Image.h"

#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

namespace Scen {
struct Core;
}

// C4D_ categories (engine/inc/C4Def.h)
namespace C4D {
constexpr uint32_t Goal = 1 << 5, Environment = 1 << 6, SelectBuilding = 1 << 7, SelectVehicle = 1 << 8,
                   SelectMaterial = 1 << 9, SelectKnowledge = 1 << 10, SelectHomebase = 1 << 11, SelectAnimal = 1 << 12,
                   SelectNest = 1 << 13, SelectInEarth = 1 << 14, SelectVegetation = 1 << 15, Magic = 1 << 17,
                   CrewMember = 1 << 18, Rule = 1 << 19;
}

struct Def {
  std::string id;
  std::string name;
  uint32_t category = 0;
  int value = 0;
  int maxUserSelect = 0;
  std::string desc;
  ui::Image picture; // 32x32, transparent where the palette index is 0
};

class DefinitionDB {
public:
  // Loads the definitions available to a scenario (0x406470). Returns their number.
  int loadForScenario(const ItemPath &scenario, const Scen::Core &core);

  void clear() { defs_.clear(); }

  const Def *byId(const std::string &id) const;       // 0x406390
  int indexOf(const std::string &id) const;           // 0x4063c0 (image list index)
  const Def *get(int index, uint32_t category) const; // 0x406420
  int count(uint32_t category) const;                 // 0x4063f0
  int size() const { return (int)defs_.size(); }
  const Def &at(int i) const { return *defs_[i]; }

  // Module names of the activated definitions
  static std::vector<std::string> activatedModules();
  // Game directory (the original's working directory)
  static std::string gameDir();
  // Module path of a scenario definition entry ("Objects.c4d")
  static ItemPath modulePath(const std::string &module);

private:
  std::vector<std::shared_ptr<const Def>> defs_; // list order: last added first (linked list head)
  bool add(const std::shared_ptr<const Def> &def);
  int addAll(const std::vector<std::shared_ptr<const Def>> &defs);
};
