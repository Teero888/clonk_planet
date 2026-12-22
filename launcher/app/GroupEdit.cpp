#include "GroupEdit.h"
#include "TextDoc.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <string.h>

namespace fs = std::filesystem;

fs::path toPath(const std::string &utf8) {
#ifdef _WIN32
  return fs::u8path(utf8);
#else
  return fs::path(utf8);
#endif
}

std::string fromPath(const fs::path &p) {
#ifdef _WIN32
  return p.u8string();
#else
  return p.string();
#endif
}

std::string joinPath(const std::string &dir, const std::string &name) {
  if (dir.empty())
    return name;
  if (dir.back() == '/' || dir.back() == '\\')
    return dir + name;
  return dir + "/" + name;
}

bool fileExists(const std::string &path) {
  std::error_code ec;
  return fs::exists(toPath(path), ec);
}

bool isDirectoryPath(const std::string &path) {
  std::error_code ec;
  return fs::is_directory(toPath(path), ec);
}

namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
  return s;
}

bool readDiskFile(const std::string &path, std::vector<uint8_t> &out) {
  std::ifstream f(toPath(path), std::ios::binary);
  if (!f)
    return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return true;
}

bool writeDiskFile(const std::string &path, const std::vector<uint8_t> &data) {
  std::ofstream f(toPath(path), std::ios::binary | std::ios::trunc);
  if (!f)
    return false;
  f.write((const char *)data.data(), (std::streamsize)data.size());
  return (bool)f;
}

bool removeDisk(const std::string &path) {
  std::error_code ec;
  if (fs::is_directory(toPath(path), ec))
    return fs::remove_all(toPath(path), ec) != (std::uintmax_t)-1 && !ec;
  return fs::remove(toPath(path), ec);
}

bool renameDisk(const std::string &from, const std::string &to) {
  std::error_code ec;
  fs::rename(toPath(from), toPath(to), ec);
  return !ec;
}

std::string dirOf(const std::string &path) {
  const fs::path p = toPath(path);
  return fromPath(p.has_parent_path() ? p.parent_path() : fs::path("."));
}

// Unpacked C4Group memory image (child groups are stored like this inside their parent)?
bool isRawGroup(const std::vector<uint8_t> &data) {
  if (data.size() < 204)
    return false;
  std::vector<uint8_t> header(data.begin(), data.begin() + 204);
  C4Group::unscramble(header.data(), header.size());
  return memcmp(header.data(), "RedWolf Design GrpFolder", 24) == 0;
}

// Copy of a group with one entry replaced (data == nullptr removes it, new_name renames it).
void copyGroupWith(const C4Group &grp, C4GroupWriter &writer, const std::string &name, const std::vector<uint8_t> *data,
                   const std::string &new_name = {}) {
  writer.setHeaderFrom(grp);
  bool found = false;
  for (const auto &e : grp.getEntries()) {
    C4GroupWriter::WriteEntry w;
    w.name = e.name;
    w.packed = e.packed;
    w.child_group = e.is_group;
    w.time = e.time;
    if (lower(e.name) == lower(name)) {
      found = true;
      if (!data && new_name.empty())
        continue; // removed
      if (!new_name.empty())
        w.name = new_name;
      w.data = data ? *data : grp.getFile(e.name);
      if (data || !new_name.empty())
        w.child_group = C4GroupWriter::isGroupName(w.name) || isRawGroup(w.data);
      if (data)
        w.time = (uint32_t)time(nullptr);
    } else {
      w.data = grp.getFile(e.name);
    }
    writer.addEntry(w);
  }
  if (!found && data) {
    C4GroupWriter::WriteEntry w;
    w.name = new_name.empty() ? name : new_name;
    w.data = *data;
    w.child_group = C4GroupWriter::isGroupName(w.name) || isRawGroup(w.data);
    w.time = (uint32_t)time(nullptr);
    writer.addEntry(w);
  }
}

// Modifies the entry `name` of the group at `group` (which may be inside packed groups).
bool modifyEntry(const ItemPath &group_in, const std::string &name, const std::vector<uint8_t> *data,
                 const std::string &new_name = {}) {
  const ItemPath group = group_in.normalized();
  if (group.subs.empty() && GroupEdit::isDirectory(group)) {
    // entry of a directory on disk
    const std::string target = joinPath(group.disk, name);
    if (!new_name.empty())
      return renameDisk(target, joinPath(group.disk, new_name));
    if (!data)
      return removeDisk(target);
    return writeDiskFile(target, *data);
  }
  C4Group grp;
  if (!GroupEdit::open(group, grp))
    return false;
  C4GroupWriter writer;
  copyGroupWith(grp, writer, name, data, new_name);
  return GroupEdit::replaceGroup(group, writer);
}

std::string group_maker;

} // namespace

ItemPath ItemPath::child(const std::string &name) const {
  const ItemPath n = normalized();
  if (n.subs.empty() && isDirectoryPath(n.disk))
    return ItemPath(joinPath(n.disk, name));
  ItemPath c = n;
  c.subs.push_back(name);
  return c;
}

ItemPath ItemPath::parent() const {
  ItemPath p = *this;
  if (!p.subs.empty()) {
    p.subs.pop_back();
    return p;
  }
  return ItemPath(dirOf(disk));
}

std::string ItemPath::name() const {
  if (!subs.empty())
    return subs.back();
  return fromPath(toPath(disk).filename());
}

ItemPath ItemPath::normalized() const {
  ItemPath p = *this;
  while (!p.subs.empty() && isDirectoryPath(p.disk)) {
    p.disk = joinPath(p.disk, p.subs.front());
    p.subs.erase(p.subs.begin());
  }
  return p;
}

std::string ItemPath::toString() const {
  std::string s = disk;
  for (const std::string &sub : subs)
    s += "/" + sub;
  return s;
}

namespace GroupEdit {

std::vector<std::string> listDirectory(const std::string &dir) {
  std::vector<std::string> names;
  std::error_code ec;
  for (const auto &e : fs::directory_iterator(toPath(dir), ec))
    names.push_back(fromPath(e.path().filename()));
  std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return lower(a) < lower(b); });
  return names;
}

bool isDirectory(const ItemPath &path) {
  const ItemPath p = path.normalized();
  return p.subs.empty() && isDirectoryPath(p.disk);
}

bool open(const ItemPath &path_in, C4Group &out) {
  const ItemPath path = path_in.normalized();
  C4Group grp;
  if (path.subs.empty() && isDirectoryPath(path.disk)) {
    if (!grp.loadFromDirectory(fromPath(toPath(path.disk))))
      return false;
    out = grp;
    return true;
  }
  if (!grp.loadFromFile(fromPath(toPath(path.disk))))
    return false;
  for (const std::string &sub : path.subs) {
    auto raw = grp.getFile(sub);
    if (raw.empty())
      return false;
    C4Group child;
    if (!child.loadFromMemory(raw))
      return false;
    grp = child;
  }
  out = grp;
  return true;
}

bool readItem(const ItemPath &path_in, std::vector<uint8_t> &out) {
  const ItemPath path = path_in.normalized();
  if (path.subs.empty())
    return readDiskFile(path.disk, out);
  C4Group grp;
  if (!open(path.parent(), grp))
    return false;
  const C4GroupEntry *e = grp.findEntry(path.subs.back());
  if (!e)
    return false;
  out = grp.getFile(e->name);
  return true;
}

std::vector<uint8_t> readFile(const ItemPath &group, const std::string &name) {
  std::vector<uint8_t> out;
  readItem(group.child(name), out);
  return out;
}

bool writeFile(const ItemPath &group, const std::string &name, const std::vector<uint8_t> &data) {
  return modifyEntry(group, name, &data);
}

bool remove(const ItemPath &path_in) {
  const ItemPath path = path_in.normalized();
  if (path.subs.empty())
    return removeDisk(path.disk);
  return modifyEntry(path.parent(), path.subs.back(), nullptr);
}

bool rename(const ItemPath &path_in, const std::string &new_name) {
  const ItemPath path = path_in.normalized();
  if (path.subs.empty())
    return renameDisk(path.disk, joinPath(dirOf(path.disk), new_name));
  return modifyEntry(path.parent(), path.subs.back(), nullptr, new_name);
}

bool copy(const ItemPath &src_in, const ItemPath &dst_group, const std::string &new_name) {
  const ItemPath src = src_in.normalized();
  std::vector<uint8_t> data;
  if (isDirectory(src)) {
    // pack the directory into a group
    C4Group grp;
    if (!grp.loadFromDirectory(src.disk))
      return false;
    data = grp.getRawData();
  } else {
    if (!readItem(src, data))
      return false;
    // a packed root group on disk is gzip compressed; groups inside groups are stored plain
    if (src.subs.empty() && data.size() > 2 && ((data[0] == 0x1e && data[1] == 0x8c) || (data[0] == 0x1f && data[1] == 0x8b))) {
      C4Group grp;
      if (grp.loadFromMemory(data))
        data = grp.getRawData();
    }
  }
  const ItemPath dst = dst_group.normalized();
  if (dst.subs.empty() && isDirectory(dst)) {
    // the copy becomes a packed file on disk
    const std::string target = joinPath(dst.disk, new_name);
    if (C4GroupWriter::isGroupName(new_name)) {
      C4Group grp;
      if (grp.loadFromMemory(data)) {
        C4GroupWriter w;
        w.addFromGroup(grp);
        w.setHeaderFrom(grp);
        return w.writeToFile(target, true);
      }
    }
    return writeDiskFile(target, data);
  }
  return writeFile(dst, new_name, data);
}

bool createGroup(const ItemPath &parent_group, const std::string &name, const std::vector<uint8_t> &template_raw) {
  C4GroupWriter w;
  C4Group tmpl;
  if (!template_raw.empty() && tmpl.loadFromMemory(template_raw))
    w.addFromGroup(tmpl);
  const ItemPath dst = parent_group.normalized();
  if (dst.subs.empty() && isDirectory(dst))
    return w.writeToFile(joinPath(dst.disk, name), true);
  return writeFile(dst, name, w.makeMemoryBlob());
}

void setMaker(const std::string &m) { group_maker = m; }

const std::string &maker() { return group_maker; }

bool replaceGroup(const ItemPath &path_in, C4GroupWriter &writer) {
  const ItemPath path = path_in.normalized();
  // C4Group::Save: maker of the saving user, original flag only kept by MakeOriginal
  if (!group_maker.empty()) {
    writer.setMaker(group_maker);
    writer.setOriginal(false);
  }
  if (path.subs.empty()) {
    // root group file on disk: keep its compression
    C4Group old;
    bool compress = true;
    if (old.loadFromFile(path.disk))
      compress = old.isPacked();
    const std::string tmp = path.disk + ".tmp";
    if (!writer.writeToFile(tmp, compress)) {
      removeDisk(tmp);
      return false;
    }
    removeDisk(path.disk);
    return renameDisk(tmp, path.disk);
  }
  // nested: the new group image replaces the entry in its parent
  std::vector<uint8_t> raw = writer.makeMemoryBlob();
  return modifyEntry(path.parent(), path.subs.back(), &raw);
}

} // namespace GroupEdit
