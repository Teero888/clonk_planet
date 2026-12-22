#include "Res.h"
#include "Theme.h"
#include "ScrollBar.h"

#include <algorithm>
#include <ctype.h>

#include <filesystem>
#include <map>
#include <stdio.h>

namespace fs = std::filesystem;

namespace res {

namespace {
bool equalsNoCase(const std::string &a, const std::string &b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  return true;
}
} // namespace

namespace {

constexpr int LANG_OFFSET = 5000;
// Dialog base units of MS Sans Serif 8 at 96 dpi
constexpr int BASE_UNIT_X = 6;
constexpr int BASE_UNIT_Y = 13;

std::string data_dir, planet_dir;
ui::Json strings, dialogs, menus;
bool is_english = true;
int fe_points = 9;
const ui::Json null_json;

std::string join(const std::string &dir, const std::string &name) { return (fs::path(dir) / name).string(); }

} // namespace

int mulDiv(int a, int b, int c) {
  const long long p = (long long)a * b;
  return (int)((p >= 0 ? p + c / 2 : p - c / 2) / c);
}

bool load(const std::string &data, const std::string &planet) {
  data_dir = data;
  planet_dir = planet;
  std::string error;
  strings = ui::Json::load(join(data_dir, "strings.json"), &error);
  if (!error.empty())
    fprintf(stderr, "res: %s\n", error.c_str());
  dialogs = ui::Json::load(join(data_dir, "dialogs.json"), &error);
  if (!error.empty())
    fprintf(stderr, "res: %s\n", error.c_str());
  menus = ui::Json::load(join(data_dir, "menu.json"), &error);
  if (!error.empty())
    fprintf(stderr, "res: %s\n", error.c_str());
  // the standard controls in the Clonk look (the original had the system's)
  ui::setTheme(&bitmap(1006), &bitmap(1019), &bitmap(1020));
  return strings.isObject() && dialogs.isObject();
}

const std::string &dataDir() { return data_dir; }
const std::string &planetDir() { return planet_dir; }

void setLanguage(const std::string &lang) { is_english = lang != "DE"; }
bool english() { return is_english; }

std::string str(int id) {
  if (id >= 50000 + LANG_OFFSET)
    id -= LANG_OFFSET;
  const std::string key = std::to_string(id);
  const ui::Json &primary = strings[is_english ? "US" : "DE"], &fallback = strings[is_english ? "DE" : "US"];
  if (primary.contains(key))
    return primary[key].toString();
  return fallback[key].toString();
}

std::string format(int id, const std::vector<std::string> &args) {
  std::string s = str(id);
  size_t from = 0;
  for (const std::string &a : args) {
    const size_t i = s.find("%s", from);
    if (i == std::string::npos)
      break;
    s.replace(i, 2, a);
    from = i + a.size();
  }
  return s;
}

const ui::Json &dialog(int idd) { return dialogs[std::to_string(idd)]; }

const ui::Json &menu() { return menus; }

const ui::Json &control(int idd, int ctrl_id) {
  for (const ui::Json &c : dialog(idd)["controls"].items())
    if (c["id"].toInt() == ctrl_id)
      return c;
  return null_json;
}

int dluX(int x) { return mulDiv(x, BASE_UNIT_X, 4); }
int dluY(int y) { return mulDiv(y, BASE_UNIT_Y, 8); }

ui::Size dialogSize(int idd) {
  const ui::Json &d = dialog(idd);
  return {dluX(d["w"].toInt()), dluY(d["h"].toInt())};
}

ui::Rect controlRect(int idd, int ctrl_id) {
  const ui::Json &c = control(idd, ctrl_id);
  if (c.isNull()) {
    fprintf(stderr, "res: dialog %d has no control %d\n", idd, ctrl_id);
    return {};
  }
  return ui::Rect::xywh(dluX(c["x"].toInt()), dluY(c["y"].toInt()), dluX(c["w"].toInt()), dluY(c["h"].toInt()));
}

std::string controlText(int idd, int ctrl_id) {
  const ui::Json &c = control(idd, ctrl_id);
  if (c.contains("text_id"))
    return str(c["text_id"].toInt());
  return c["key"].toString();
}

std::string path(const std::string &type, int id) {
  std::error_code ec;
  const fs::path dir = fs::path(data_dir) / "res" / type;
  const std::string prefix = std::to_string(id) + ".";
  for (const auto &e : fs::directory_iterator(dir, ec))
    if (e.path().filename().string().rfind(prefix, 0) == 0)
      return e.path().string();
  return {};
}

ui::AnimationClip animation(int id) {
  ui::AnimationClip clip;
  std::vector<uint8_t> data;
  if (FILE *f = fopen(path("avi", id).c_str(), "rb")) {
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
      data.insert(data.end(), buf, buf + n);
    fclose(f);
  }
  clip.strip = ui::Image::decode(data);
  for (const auto &[key, value] : ui::Image::pngText(data)) {
    if (key == "frames")
      clip.frames = std::max(1, atoi(value.c_str()));
    else if (key == "frame_delay_ms")
      clip.delay_ms = std::max(1, atoi(value.c_str()));
  }
  return clip;
}

const ui::Image &bitmap(int id) {
  static std::map<int, ui::Image> cache;
  auto it = cache.find(id);
  if (it != cache.end())
    return it->second;
  ui::Image img = ui::Image::load(path("bitmap", id));
  if (img.empty())
    fprintf(stderr, "res: missing bitmap %d\n", id);
  return cache.emplace(id, std::move(img)).first->second;
}

std::vector<uint8_t> binary(int id) { return ui::readFile(path("binary", id)); }

std::string text(int id) {
  const std::vector<uint8_t> data = ui::readFile(path("text", id));
  return ui::fromWindows1252(std::string_view((const char *)data.data(), data.size()));
}

void setFrontendFontSize(int points) { fe_points = points > 0 ? points : 9; }

std::shared_ptr<ui::Font> feFont(bool bold) {
  static std::shared_ptr<ui::Font> fonts[2];
  static int loaded_points[2] = {0, 0};
  std::shared_ptr<ui::Font> &f = fonts[bold];
  if (!f || loaded_points[bold] != fe_points) {
    // LOGFONT height -MulDiv(points, 96, 72)
    f = ui::Font::load(join(planet_dir, bold ? "Comicbd.ttf" : "Comic.ttf"), -mulDiv(fe_points, 96, 72), bold ? 700 : 400);
    loaded_points[bold] = fe_points;
  }
  return f;
}

namespace {
std::string sysFontFile() {
  std::string file = join(join(data_dir, "fonts"), "sserife.fon");
  if (!fs::exists(file))
    file = "/usr/share/wine/fonts/sserife.fon";
  return file;
}
} // namespace

std::shared_ptr<ui::Font> sysFont(bool bold) {
  static std::shared_ptr<ui::Font> fonts[2];
  std::shared_ptr<ui::Font> &f = fonts[bold];
  if (!f)
    f = ui::Font::load(sysFontFile(), -11, bold ? 700 : 400);
  return f;
}

std::shared_ptr<ui::Font> menuFont() { return feFont(); }

std::shared_ptr<ui::Font> faceFont(const std::string &face, int height, int weight, bool underline, bool strike) {
  std::string file;
  if (equalsNoCase(face, FE_FACE))
    file = join(planet_dir, weight >= 600 ? "Comicbd.ttf" : "Comic.ttf");
  else
    file = sysFontFile();
  return ui::Font::load(file, height, weight, underline, strike);
}

} // namespace res
