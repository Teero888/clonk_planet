/* Reading and modifying files inside (nested) C4Groups.

   An ItemPath locates an item the way the launcher tree does: a file or directory on disk plus a
   chain of entry names inside packed groups, e.g. {"/data/Easy.c4f", {"Goldmine.c4s"}}. Disk paths
   are UTF-8, entry names the group's bytes. Directories on disk are treated like unpacked groups.
   Modifying an entry inside nested packed groups rewrites every enclosing group (preserving maker,
   original flag, entry order and times). */

#pragma once

#include "GroupFile.h"

#include <filesystem>
#include <string>
#include <vector>

// UTF-8 path strings to std::filesystem paths and back (the ANSI code page is not used on Windows)
std::filesystem::path toPath(const std::string &utf8);
std::string fromPath(const std::filesystem::path &p);
// Joins a directory and a name with '/'
std::string joinPath(const std::string &dir, const std::string &name);
bool fileExists(const std::string &path);
bool isDirectoryPath(const std::string &path);

struct ItemPath {
  std::string disk;              // file or directory on disk
  std::vector<std::string> subs; // entries inside packed groups, outermost first

  ItemPath() = default;
  ItemPath(const std::string &d, const std::vector<std::string> &s = {}) : disk(d), subs(s) {}

  // Path of an entry inside this group
  ItemPath child(const std::string &name) const;
  // Enclosing group (the directory for top level items)
  ItemPath parent() const;
  // File name of the item itself
  std::string name() const;
  bool isEmpty() const { return disk.empty(); }
  // Moves directory components of subs to disk (a group that is a directory on disk)
  ItemPath normalized() const;
  // disk/sub1/sub2
  std::string toString() const;

  bool operator==(const ItemPath &o) const { return disk == o.disk && subs == o.subs; }
  bool operator!=(const ItemPath &o) const { return !(*this == o); }
};

namespace GroupEdit {

// Is the item a directory on disk (unpacked group or plain folder)?
bool isDirectory(const ItemPath &path);
// Loads the group at path. Returns false if it is no group.
bool open(const ItemPath &path, C4Group &out);
// Raw contents of a (non group) item, or the packed memory image of a group item.
bool readItem(const ItemPath &path, std::vector<uint8_t> &out);
// File of a group; empty vector if missing.
std::vector<uint8_t> readFile(const ItemPath &group, const std::string &name);
// Adds or replaces a file inside a group.
bool writeFile(const ItemPath &group, const std::string &name, const std::vector<uint8_t> &data);
// Removes an entry (file, group or directory).
bool remove(const ItemPath &path);
// Renames an entry within its group / directory.
bool rename(const ItemPath &path, const std::string &new_name);
// Copies an item (with all contents) into a group or directory under the given name.
bool copy(const ItemPath &src, const ItemPath &dst_group, const std::string &new_name);
// Creates an empty group (a packed file, also inside a directory, like the original).
bool createGroup(const ItemPath &parent_group, const std::string &name, const std::vector<uint8_t> &template_raw = {});
// Writes a modified group back to its location, rewriting all enclosing groups.
bool replaceGroup(const ItemPath &path, C4GroupWriter &writer);
// C4Group_SetMaker: like the engine's C4Group::Save, every group that is written gets this maker
// (the registered user name, else "Unregistered user") and loses the original flag.
// Empty (default): headers are kept as they are.
void setMaker(const std::string &maker);
const std::string &maker();

// Names in a directory on disk, sorted case insensitively
std::vector<std::string> listDirectory(const std::string &dir);

} // namespace GroupEdit
