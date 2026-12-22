#include "DefinitionDB.h"

#include "Font.h"
#include "Launcher.h"
#include "ScenData.h"
#include "TextDoc.h"

#include <filesystem>
#include <map>
#include <string.h>

using namespace ui;
namespace fs = std::filesystem;

namespace {

using DefPtr = std::shared_ptr<const Def>;

// The image list of the pictures is ILC_COLOR16: 5 bits per channel
Color color16(Color c) {
  auto five = [](int v) { return (v >> 3) << 3 | v >> 5; };
  return rgb(five(red(c)), five(green(c)), five(blue(c)));
}

// 0x40a440: 8 bit Graphics.bmp, palette index 0 made transparent, the picture rectangle stretched
// into 32x32 keeping the aspect ratio (0x434dd0 / 0x434ca0)
bool loadPicture(const std::vector<uint8_t> &bmp, int px, int py, int pw, int ph, Image &out) {
  auto u16 = [&](size_t o) { return o + 2 <= bmp.size() ? int(bmp[o] | bmp[o + 1] << 8) : 0; };
  auto u32 = [&](size_t o) {
    return o + 4 <= bmp.size() ? (int32_t)((uint32_t)bmp[o] | (uint32_t)bmp[o + 1] << 8 | (uint32_t)bmp[o + 2] << 16 | (uint32_t)bmp[o + 3] << 24) : 0;
  };
  if (bmp.size() < 14 + 40 + 1024 || bmp[0] != 'B' || bmp[1] != 'M')
    return false;
  const int bits_offset = u32(10), width = u32(18), height = u32(22);
  if (u16(28) != 8 || u32(30) != 0 || u32(34) == 0 || width <= 0 || width > 0x7FFF || height == 0 || height < -0x7FFF || height > 0x7FFF || bits_offset < 0)
    return false;
  Color palette[256];
  for (int i = 0; i < 256; ++i) {
    const size_t o = 54 + i * 4;
    palette[i] = color16(rgb(bmp[o + 2], bmp[o + 1], bmp[o]));
  }
  palette[0] = 0;
  const int stride = (width + 3) & ~3;
  const int abs_h = height < 0 ? -height : height;
  if (bits_offset + (size_t)stride * abs_h > bmp.size())
    return false;
  if (px < 0 || py < 0 || pw <= 0 || ph <= 0 || pw > width || ph > abs_h || px > width - pw || py > abs_h - ph)
    return false;
  int dx = 0, dy = 0, dw = 32, dh = 32;
  const int fx = dw * 100 / pw, fy = dh * 100 / ph;
  if (fx < fy) {
    const int h = ph * dw / pw;
    dy += (dh - h) / 2;
    dh = h;
  } else if (fy < fx) {
    const int w = pw * dh / ph;
    dx += (dw - w) / 2;
    dw = w;
  }
  out = Image(32, 32);
  for (int y = 0; y < dh; ++y) {
    const int sy = py + y * ph / dh;
    const size_t row = bits_offset + (size_t)(height > 0 ? abs_h - 1 - sy : sy) * stride;
    for (int x = 0; x < dw; ++x)
      out.setPixel(dx + x, dy + y, palette[bmp[row + px + x * pw / dw]]);
  }
  return true;
}

// 0x4056d0 with flags 0x28: DefCore, picture, Names.txt, Desc<lang>.txt
DefPtr loadDef(const C4Group &grp, const std::string &lang) {
  if (!grp.hasEntry("DefCore.txt"))
    return nullptr;
  const TextDoc core(grp.getFile("DefCore.txt"));
  auto d = std::make_shared<Def>();
  d->id = core.get("DefCore", "id").substr(0, 4);
  if (d->id.size() != 4)
    return nullptr;
  std::string name = core.get("DefCore", "Name", "Undefined").substr(0, 30);
  d->category = (uint32_t)core.getInt("DefCore", "Category", 0);
  d->maxUserSelect = core.getInt("DefCore", "MaxUserSelect", 0);
  d->value = core.getInt("DefCore", "Value", 0);
  if (core.getInt("DefCore", "CrewMember", 0))
    d->category |= C4D::CrewMember; // 0x405310
  std::vector<int> pic = core.getInts("DefCore", "Picture");
  pic.resize(4, 0);
  if (pic[2] == 0 || pic[3] == 0)
    pic = {0, 0, core.getInt("DefCore", "Width", 0), core.getInt("DefCore", "Height", 0)};
  if (!grp.hasEntry("Graphics.bmp") || !loadPicture(grp.getFile("Graphics.bmp"), pic[0], pic[1], pic[2], pic[3], d->picture))
    return nullptr;
  if (grp.hasEntry("Names.txt")) {
    const std::string n = Scen::localizedText(grp.getFile("Names.txt"), lang);
    if (!n.empty())
      name = n.substr(0, 30);
  }
  d->name = fromWindows1252(name);
  const std::vector<uint8_t> desc = grp.getFile("Desc" + lang + ".txt");
  std::string text(desc.begin(), desc.end());
  for (char &c : text)
    if (c == '\t' || c == '\r' || c == '\n')
      c = ' ';
  d->desc = fromWindows1252(text);
  return d;
}

// 0x405d10: the group's own definition, then all *.c4d children
void loadGroupDefs(const C4Group &grp, const std::string &lang, std::vector<DefPtr> &out) {
  if (DefPtr d = loadDef(grp, lang))
    out.push_back(d);
  for (const C4GroupEntry &e : grp.getEntries()) {
    C4Group child;
    if (endsWithNoCase(e.name, ".c4d") && child.loadFromMemory(grp.getFile(e.name)))
      loadGroupDefs(child, lang, out);
  }
}

} // namespace

bool DefinitionDB::add(const DefPtr &def) {
  // 0x4062a0 without overwrite: an existing id is kept, new definitions go to the list head
  if (!def || byId(def->id))
    return false;
  defs_.insert(defs_.begin(), def);
  return true;
}

int DefinitionDB::addAll(const std::vector<DefPtr> &defs) {
  int n = 0;
  for (const DefPtr &d : defs)
    n += add(d);
  return n;
}

std::string DefinitionDB::gameDir() { return launcher::dataDir(); }

ItemPath DefinitionDB::modulePath(const std::string &module) {
  std::string m = module;
  for (char &c : m)
    if (c == '\\')
      c = '/';
  std::vector<std::string> parts = splitString(m, '/');
  if (!toPath(m).is_absolute())
    return ItemPath(gameDir(), parts).normalized();
  // absolute path: everything that exists on disk is disk path
  std::string disk = m[0] == '/' ? "/" : "";
  while (!parts.empty()) {
    const std::string next = disk.empty() ? parts.front() + "/" : joinPath(disk, parts.front());
    if (!fileExists(next) && !isDirectoryPath(next))
      break;
    disk = next;
    parts.erase(parts.begin());
    if (!isDirectoryPath(disk))
      break;
  }
  return ItemPath(disk, parts);
}

std::vector<std::string> DefinitionDB::activatedModules() {
  std::vector<std::string> out = launcher::splitList(launcher::cfg("Explorer\\Definitions"));
  if (out.empty())
    for (const std::string &s : splitString(launcher::cfg("General\\Definitions", "Objects.c4d"), ';'))
      out.push_back(trimmed(s));
  return out;
}

int DefinitionDB::loadForScenario(const ItemPath &scenario_in, const Scen::Core &core) {
  // 0x406470
  const std::string lang = Scen::language();
  const ItemPath scenario = scenario_in.normalized();
  int n = 0;
  auto addGroup = [&](const C4Group &grp) {
    std::vector<DefPtr> defs;
    loadGroupDefs(grp, lang, defs);
    n += addAll(defs);
  };

  // modules: [Definitions] of the scenario (LocalOnly: none) or the activated definitions
  std::vector<std::string> modules;
  if (!core.getModules(modules))
    modules = activatedModules();
  for (const std::string &m : modules) {
    C4Group grp;
    if (GroupEdit::open(modulePath(m), grp))
      addGroup(grp);
  }

  // 0x405f40: definitions in the .c4f folders the scenario is in
  std::vector<ItemPath> folders;
  for (fs::path dir = toPath(scenario.disk).parent_path(); dir.has_filename() && dir != dir.root_path(); dir = dir.parent_path())
    if (endsWithNoCase(fromPath(dir.filename()), ".c4f"))
      folders.insert(folders.begin(), ItemPath(fromPath(dir)));
  if (!scenario.subs.empty()) {
    ItemPath p(scenario.disk);
    if (endsWithNoCase(p.disk, ".c4f"))
      folders.push_back(p);
    for (size_t i = 0; i + 1 < scenario.subs.size(); ++i) {
      p = p.child(scenario.subs[i]);
      if (endsWithNoCase(scenario.subs[i], ".c4f"))
        folders.push_back(p);
    }
  }
  for (const ItemPath &f : folders) {
    C4Group grp;
    if (!GroupEdit::open(f, grp))
      continue;
    // only the child definitions of the folder (the folder itself is no definition)
    for (const C4GroupEntry &e : grp.getEntries()) {
      C4Group child;
      if (endsWithNoCase(e.name, ".c4d") && GroupEdit::open(f.child(e.name), child))
        addGroup(child);
    }
  }

  // local definitions of the scenario
  C4Group grp;
  if (GroupEdit::open(scenario, grp))
    addGroup(grp);
  return n;
}

const Def *DefinitionDB::byId(const std::string &id) const {
  const int i = indexOf(id);
  return i < 0 ? nullptr : defs_[i].get();
}

int DefinitionDB::indexOf(const std::string &id) const {
  if (!id.empty())
    for (size_t i = 0; i < defs_.size(); ++i)
      if (defs_[i]->id == id)
        return (int)i;
  return -1;
}

const Def *DefinitionDB::get(int index, uint32_t category) const {
  int n = -1;
  for (const auto &d : defs_)
    if ((d->category & category) && ++n == index)
      return d.get();
  return nullptr;
}

int DefinitionDB::count(uint32_t category) const {
  int n = 0;
  for (const auto &d : defs_)
    n += (d->category & category) != 0;
  return n;
}
