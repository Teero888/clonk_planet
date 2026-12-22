#include "Explorer.h"
#include "Font.h"
#include "Res.h"
#include "TextDoc.h"

#include <algorithm>
#include <ctime>
#include <string.h>

namespace {

// Planet.exe 0x47cbb0: name, extension, icon, open icon, group, shown in player view, editor,
// newable, template
const ExplorerType TYPES[T_Count] = {
    {51905, "", 2, 21, true, true, 0, 2, 0},          // Directory
    {51917, "c4p", 6, 6, true, true, 0, 2, 5005},     // Player
    {51908, "c4f", 4, 22, true, true, 0, 2, 5003},    // Scenario folder
    {51920, "c4s", 14, 14, true, true, 0, 2, 5007},   // Scenario
    {51909, "c4g", 5, 5, true, false, 0, 0, 0},       // Group file
    {51913, "c4m", 20, 20, false, false, 1, 0, 0},    // Material definition
    {51910, "hlp", 7, 7, false, false, 0, 0, 0},      // Help file
    {51912, "log", 8, 8, false, false, 1, 0, 0},      // Log file
    {51923, "txt", 9, 9, false, false, 1, 1, 5010},   // Text
    {51919, "rtf", 11, 11, false, false, 4, 1, 5006}, // Description
    {51902, "bmp", 15, 15, false, false, 2, 1, 5000}, // Bitmap
    {51921, "c", 10, 10, false, false, 6, 1, 5008},   // Script
    {51904, "c4d", 12, 12, true, true, 0, 1, 5002},   // Object definition
    {51903, "c4d", 12, 12, false, false, 0, 2, 5001}, // Object folder
    {51916, "c4i", 13, 13, true, true, 0, 0, 0},      // Crew member
    {51922, "wav", 17, 17, false, false, 3, 1, 5009}, // Sound
    {51914, "mid", 16, 16, false, false, 5, 0, 0},    // Music file
    {51924, "avi", 18, 18, false, false, 0, 0, 0},    // Video
    {51901, "c4b", 19, 19, false, false, 0, 0, 0},    // Binary component
    {51907, "exe", 1, 1, false, false, 0, 0, 0},      // Executable
    {51906, "c4x", 3, 3, false, false, 0, 0, 0},      // Engine
    {51925, "zip", 68, 68, false, true, 7, 0, 0},     // Zip archive
    {51900, "c4v", 18, 18, false, false, 0, 0, 0},    // Animation
    {51911, "html", 9, 9, false, false, 10, 0, 0},    // Hypertext
    {51915, "", 0, 0, false, false, 0, 0, 0},         // Unknown
};

std::string bytes(const std::vector<uint8_t> &d) {
  std::string s(d.begin(), d.end());
  while (!s.empty() && s.back() == 0)
    s.pop_back();
  return s;
}

std::string utf8(const std::string &cp1252) { return ui::fromWindows1252(cp1252); }

std::string cp1252(const std::string &utf8_text) {
  std::string out;
  for (size_t i = 0; i < utf8_text.size();) {
    const int c = ui::toWindows1252(ui::decodeUtf8(utf8_text, i));
    out += (char)(c < 0 ? '?' : c);
  }
  return out;
}

// C4ComponentHost::GetLanguageString: "US:" anywhere in the text, up to the line end
std::string languageString(const std::vector<uint8_t> &data, const std::string &language) {
  if (data.empty())
    return {};
  const std::string text = bytes(data);
  const size_t i = text.find(language.substr(0, 2) + ":");
  if (i == std::string::npos)
    return {};
  std::string s = text.substr(i + 3);
  const size_t end = s.find_first_of("\r\n");
  if (end != std::string::npos)
    s.resize(end);
  return s;
}

std::string withoutExtension(const std::string &filename) {
  const size_t dot = filename.rfind('.');
  return dot == std::string::npos ? filename : filename.substr(0, dot);
}

std::string formatTime(int seconds) {
  char buf[32];
  snprintf(buf, sizeof buf, "%02d:%02d:%02d", seconds / 3600, (seconds % 3600) / 60, seconds % 60);
  return buf;
}

std::string formatDate(int t) {
  const time_t tt = t;
  struct tm tm {};
#ifdef _WIN32
  localtime_s(&tm, &tt);
#else
  localtime_r(&tt, &tm);
#endif
  char buf[64];
  snprintf(buf, sizeof buf, "%02d.%02d.%d %02d:%02d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900, tm.tm_hour, tm.tm_min);
  return buf;
}

// printf style %s / %i / %d of the string table formats
std::string cformat(const std::string &fmt, const std::vector<std::string> &args) {
  std::string out;
  size_t a = 0;
  for (size_t i = 0; i < fmt.size(); ++i) {
    if (fmt[i] == '%' && i + 1 < fmt.size() && (fmt[i + 1] == 's' || fmt[i + 1] == 'i' || fmt[i + 1] == 'd')) {
      out += a < args.size() ? args[a++] : std::string();
      ++i;
    } else {
      out += fmt[i];
    }
  }
  return out;
}

bool sameDir(const std::string &a, const std::string &b) {
  std::error_code ec;
  const auto pa = std::filesystem::weakly_canonical(toPath(a), ec);
  const auto pb = std::filesystem::weakly_canonical(toPath(b), ec);
  return equalsNoCase(fromPath(pa), fromPath(pb));
}

} // namespace

const ExplorerType &explorerType(int type) {
  if (type < 0 || type >= T_Count)
    return TYPES[T_Unknown];
  return TYPES[type];
}

int explorerTypeFor(const std::string &filename, bool is_directory) {
  const size_t dot = filename.rfind('.');
  if (dot != std::string::npos) {
    const std::string ext = filename.substr(dot + 1);
    for (int t = 0; t < T_Count; ++t)
      if (*TYPES[t].ext && equalsNoCase(ext, TYPES[t].ext))
        return t;
  }
  return is_directory ? T_Directory : T_Unknown;
}

bool isModule(const std::vector<std::string> &list, const std::string &name) {
  for (const std::string &m : list)
    if (equalsNoCase(m, name))
      return true;
  return false;
}

std::string groupTitle(const C4Group &grp, const std::string &filename, const std::string &language) {
  const int type = explorerTypeFor(filename, false);
  std::string title;
  if (type == T_Player) {
    title = TextDoc(grp.getFile("Player.txt")).get("Player", "Name");
  } else if (type == T_CrewMember) {
    title = TextDoc(grp.getFile("ObjectInfo.txt")).get("ObjectInfo", "Name");
  } else if (type == T_Definition) {
    // C4Def: Names.txt in the current language, else DefCore name
    title = languageString(grp.getFile("Names.txt"), language);
    if (title.empty())
      title = TextDoc(grp.getFile("DefCore.txt")).get("DefCore", "Name");
  } else {
    title = languageString(grp.getFile("Title.txt"), language);
    if (title.empty() && type == T_Scenario)
      title = TextDoc(grp.getFile("Scenario.txt")).get("Head", "Title");
  }
  if (title.empty())
    return utf8(withoutExtension(filename));
  return utf8(title);
}

// Item::Init (0x4319a0) + item evaluation (0x431ea0)
bool initExplorerItem(ExplorerItem &item, const ItemPath &path_in, const ExplorerContext &ctx) {
  item = ExplorerItem();
  item.path = path_in;
  item.filename = path_in.name();
  const bool is_dir = GroupEdit::isDirectory(path_in);
  item.type = explorerTypeFor(item.filename, is_dir);

  // unknown entries that are groups are shown as directories
  C4Group grp;
  bool is_group = false;
  if (explorerType(item.type).group || item.type == T_Unknown || item.type == T_Directory) {
    is_group = GroupEdit::open(path_in, grp);
    if (item.type == T_Unknown && is_group)
      item.type = T_Directory;
  }
  const ExplorerType &type = explorerType(item.type);

  if (!ctx.developer_view && !type.player_view)
    return false;

  if (is_group) {
    // Item::Init (0x4319a0): directories show "Open directory" as their maker (plus " (CVS)" when
    // they have a CVS folder), new groups none
    std::string maker = grp.getMaker();
    if (maker == "Open directory") {
      maker = cp1252(res::str(50257));
      if (is_dir && isDirectoryPath(joinPath(path_in.normalized().disk, "cvs")))
        maker += " (CVS)";
    } else if (maker == "New C4Group") {
      maker.clear();
    }
    item.maker = utf8(maker);
    item.original = grp.isOriginal();
    item.creation = grp.getCreation();
    item.group_packed = grp.isPacked() || !path_in.subs.empty();
  }

  item.icon = type.icon;
  item.icon_open = type.icon_open;
  item.title = is_group ? groupTitle(grp, item.filename, ctx.language) : utf8(withoutExtension(item.filename));
  item.expandable = type.group && (ctx.developer_view || item.type != T_Player);
  item.bold = !ctx.developer_view && item.type == T_ScenarioFolder;
  const bool in_root = path_in.subs.empty() && sameDir(fromPath(toPath(path_in.disk).parent_path()), ctx.data_dir);

  switch (item.type) {
  case T_Player: {
    if (!is_group)
      break;
    TextDoc p(grp.getFile("Player.txt"));
    const std::string name = p.get("Player", "Name");
    if (!name.empty())
      item.title = utf8(name);
    // statistics shown instead of a description
    std::string info =
        cformat(cp1252(res::str(50410)), {std::to_string(p.getInt("Player", "Score")), std::to_string(p.getInt("Player", "Rounds")),
                                          std::to_string(p.getInt("Player", "RoundsWon")), std::to_string(p.getInt("Player", "RoundsLost")),
                                          formatTime(p.getInt("Player", "TotalPlayingTime")), p.get("Player", "Comment")});
    if (!p.get("LastRound", "Title").empty()) {
      info += cformat(cp1252(res::str(50406)), {p.get("LastRound", "Title"), formatDate(p.getInt("LastRound", "Date")),
                                                formatTime(p.getInt("LastRound", "Duration")),
                                                std::to_string(p.getInt("LastRound", "Score"))});
    }
    // icon in the player's color (0x432290), only in the player view
    if (!ctx.developer_view)
      item.icon = item.icon_open = std::min(std::max(p.getInt("Preferences", "Color"), 0), 8) + 99;
    item.info_title = p.get("Player", "RankName") + " " + cp1252(item.title);
    item.info_text = info;
    // players can only be activated in the data directory
    if (in_root) {
      item.activatable = true;
      item.activated = isModule(ctx.participants, item.filename);
    }
    item.has_properties = true;
    break;
  }
  case T_Scenario: {
    if (!is_group)
      break;
    TextDoc s(grp.getFile("Scenario.txt"));
    item.scenario_icon = s.getInt("Head", "Icon");
    // the scenario's own symbol only in the player view (DeveloperViewExpandAndSelectNetworkOn.png)
    if (!ctx.developer_view)
      item.icon = item.icon_open = item.scenario_icon + 24;
    item.sort_icon = item.icon;
    item.scenario_access = s.getInt("Head", "Access") != 0;
    // scenario properties: always for registered users, else only with [Head] Access=1
    item.has_properties = item.scenario_access || ctx.registered;
    break;
  }
  case T_CrewMember: {
    if (!is_group)
      break;
    // 0x4324a5: rank symbol, activation is the crew member's participation
    TextDoc c(grp.getFile("ObjectInfo.txt"));
    const int rank = c.getInt("ObjectInfo", "Rank");
    item.icon = item.icon_open = std::min(std::max(rank, 0), 23) + 75;
    item.activatable = true;
    item.activated = c.getInt("ObjectInfo", "Participation", 1) != 0;
    item.info_title = c.get("ObjectInfo", "RankName") + " " + c.get("ObjectInfo", "Name");
    break;
  }
  case T_Definition:
    // only definition packs in the data directory can be activated
    if (in_root) {
      item.activatable = true;
      item.activated = isModule(ctx.definitions, item.filename);
    }
    break;
  default: break;
  }

  // custom tree icon (0x432441: Icon.bmp added to the image list masked with magenta)
  if (is_group && !ctx.developer_view) {
    const auto icon = grp.getFile("Icon.bmp");
    if (!icon.empty())
      item.custom_icon = ui::Image::decode(icon);
  }

  // this port runs from the build directory, which is also the data directory: hide the build
  // system's files and plain directories without game content in the root (CMakeFiles, res, ...)
  if (in_root) {
    if (item.type == T_Unknown)
      return false;
    static const std::vector<std::string> port_files = {"CMakeCache.txt", "clonk.ini", "install_manifest.txt"};
    if (isModule(port_files, item.filename))
      return false;
    if (item.type == T_Directory && is_dir) {
      bool content = false;
      for (const std::string &n : GroupEdit::listDirectory(path_in.disk)) {
        const size_t dot = n.rfind('.');
        if (dot != std::string::npos && n.size() - dot == 4 && startsWithNoCase(n.substr(dot), ".c4"))
          content = true;
      }
      if (!content)
        return false;
    }
  }

  if (ctx.developer_view)
    item.title = utf8(item.filename);
  return true;
}

std::vector<ExplorerItem> listExplorerItems(const ItemPath &group_in, const ExplorerContext &ctx) {
  std::vector<ExplorerItem> out;
  const ItemPath group = group_in.normalized();
  std::vector<std::string> names;
  if (GroupEdit::isDirectory(group)) {
    names = GroupEdit::listDirectory(group.disk);
  } else {
    C4Group grp;
    if (!GroupEdit::open(group, grp))
      return out;
    for (const auto &e : grp.getEntries())
      names.push_back(e.name);
  }
  for (const std::string &n : names) {
    // skip the engine's temporary files
    if (endsWithNoCase(n, ".tmp"))
      continue;
    ExplorerItem item;
    if (initExplorerItem(item, group.child(n), ctx))
      out.push_back(item);
  }
  return out;
}

size_t explorerInsertPos(const std::vector<const ExplorerItem *> &siblings, const ExplorerItem &item) {
  // position = after the last sibling that satisfies the condition, first if none does
  size_t pos = 0;
  const bool numbered = item.icon >= 27 && item.icon <= 35;
  const std::string title = cp1252(item.title);
  for (size_t i = 0; i < siblings.size(); ++i) {
    const ExplorerItem &s = *siblings[i];
    bool after;
    if (numbered)
      after = s.icon < item.icon;
    else
      after = s.type < item.type || (s.type == item.type && strcmp(cp1252(s.title).c_str(), title.c_str()) < 0);
    if (after)
      pos = i + 1;
  }
  return pos;
}

void sortExplorerItems(std::vector<ExplorerItem> &items) {
  std::vector<const ExplorerItem *> order;
  order.reserve(items.size());
  for (const ExplorerItem &item : items)
    order.insert(order.begin() + explorerInsertPos(order, item), &item);
  std::vector<ExplorerItem> sorted;
  sorted.reserve(items.size());
  for (const ExplorerItem *item : order)
    sorted.push_back(*item);
  items.swap(sorted);
}

std::string headedRtf(const std::string &title, const std::string &text, const std::string &extra) {
  std::string rtf = "{\\rtf1\\ansi\\ansicpg1252\\deff0\\deflang1031{\\fonttbl {\\f0\\fnil\\fcharset0 Times New Roman;}}\r\n";
  rtf += "{\\colortbl ;";
  for (int i = 0; i < 0xbf4; i += 0xff) {
    char buf[64];
    snprintf(buf, sizeof buf, "\\red%d\\green%d\\blue%d;", 0xff - i / 0xb, 0, i / 0xb);
    rtf += buf;
  }
  rtf += "}\r\n";
  if (!title.empty())
    rtf += "\\uc1\\pard\\tx1136\\ulnone\\b\\f0\\fs20 " + title + "\\par\r\n\\b0\\fs16\\par\r\n";
  else
    rtf += "\\uc1\\pard\\tx1136\\ulnone\\f0\\fs16 ";
  // the text with escaped backslashes and its line breaks as paragraphs
  std::string t;
  for (char c : text)
    t += c == '\\' ? std::string("\\\\") : std::string(1, c);
  std::string body;
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] == '\r' && i + 1 < t.size() && t[i + 1] == '\n') {
      body += "\\par\r\n";
      i++;
    } else {
      body += t[i];
    }
  }
  rtf += body + extra + "\\par\r\n}\r\n ";
  return rtf;
}

namespace {

// file of a group: <prefix><language><suffix>, else any language (Desc*.rtf)
std::vector<uint8_t> languageFile(const C4Group &grp, const std::string &prefix, const std::string &suffix, const std::string &lang) {
  auto d = grp.getFile(prefix + lang + suffix);
  if (!d.empty())
    return d;
  for (const auto &e : grp.getEntries())
    if (startsWithNoCase(e.name, prefix) && endsWithNoCase(e.name, suffix))
      return grp.getFile(e.name);
  return {};
}

ui::Image loadBitmap(const std::vector<uint8_t> &d) { return d.empty() ? ui::Image() : ui::Image::decode(d); }

} // namespace

ExplorerInfo loadExplorerInfo(const ExplorerItem &item, const ExplorerContext &ctx) {
  ExplorerInfo info;
  C4Group grp;
  const bool is_group = explorerType(item.type).group || item.type == T_Directory;
  if (is_group)
    GroupEdit::open(item.path, grp);

  // description (0x431c50)
  switch (item.type) {
  case T_Directory:
  case T_ScenarioFolder:
  case T_Scenario:
  case T_Group:
    info.rtf = bytes(languageFile(grp, "Desc", ".rtf", ctx.language));
    break;
  case T_Material:
  case T_Log:
  case T_Text:
  case T_Script: {
    std::vector<uint8_t> d;
    GroupEdit::readItem(item.path, d);
    if (d.size() <= 10000)
      info.rtf = headedRtf({}, bytes(d));
    info.frontend_font = false;
    break;
  }
  case T_RichText: {
    std::vector<uint8_t> d;
    GroupEdit::readItem(item.path, d);
    info.rtf = bytes(d);
    break;
  }
  case T_Definition: {
    const auto d = languageFile(grp, "Desc", ".txt", ctx.language);
    if (!d.empty())
      info.rtf = headedRtf(ctx.developer_view ? std::string() : cp1252(item.title), bytes(d));
    break;
  }
  case T_Player:
  case T_CrewMember: info.rtf = headedRtf(item.info_title, item.info_text); break;
  default: break;
  }

  // picture (0x432fa0; definition graphics in 0x431ea0)
  switch (item.type) {
  case T_Directory:
  case T_ScenarioFolder:
  case T_Scenario:
  case T_Group: info.picture = loadBitmap(grp.getFile("Title.bmp")); break;
  case T_Player:
  case T_CrewMember: info.picture = loadBitmap(grp.getFile("Portrait.bmp")); break;
  case T_Bitmap: {
    std::vector<uint8_t> d;
    GroupEdit::readItem(item.path, d);
    info.picture = loadBitmap(d);
    break;
  }
  case T_Definition: {
    info.picture = loadBitmap(grp.getFile("Title.bmp"));
    if (info.picture.empty()) {
      // DefCore Picture=x,y,w,h of Graphics.bmp, drawn transparent
      const std::vector<uint8_t> raw = grp.getFile("Graphics.bmp");
      ui::Image g = loadBitmap(raw);
      // 0x401e80: the pixels of palette index 0 are transparent (8 bit bitmaps)
      if (!g.empty() && raw.size() > 54 && raw[0] == 'B' && raw[1] == 'M' && raw[28] == 8) {
        const size_t pal = 14 + (size_t)(raw[14] | raw[15] << 8 | raw[16] << 16 | raw[17] << 24);
        if (pal + 4 <= raw.size())
          g.makeTransparent(ui::rgb(raw[pal + 2], raw[pal + 1], raw[pal]));
      }
      const std::vector<int> r = TextDoc(grp.getFile("DefCore.txt")).getInts("DefCore", "Picture");
      if (!g.empty() && r.size() >= 4 && r[2] > 0 && r[3] > 0)
        g = g.copy(ui::Rect::xywh(r[0], r[1], r[2], r[3]));
      if (!g.empty()) {
        info.picture = g;
        info.transparent = true;
      }
    }
    break;
  }
  default: break;
  }
  return info;
}
