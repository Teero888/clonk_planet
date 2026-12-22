#include "FileDialog.h"

#include "ClonkDialog.h"
#include "Edit.h"
#include "Explorer.h"
#include "GroupEdit.h"
#include "ImageList.h"
#include "Json.h"
#include "ListBox.h"
#include "Res.h"
#include "TextDoc.h"

#include <algorithm>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace ui;
namespace fs = std::filesystem;

namespace {

constexpr int IDC_DIR = 100, IDC_FILES = 101, IDC_NAME = 102, IDC_FILTER = 103;

class OpenFileDialog : public ClonkDialog {
public:
  OpenFileDialog(Window *owner, const std::string &filter)
      : ClonkDialog(Json::parse(R"({"w": 230, "h": 190, "title": "", "controls": [
          {"id": 100, "cls": "Static", "x": 6, "y": 6, "w": 218, "h": 10, "style": 1342177292, "exstyle": 0},
          {"id": 101, "cls": "ListBox", "x": 6, "y": 18, "w": 218, "h": 120, "style": 1352728833, "exstyle": 512},
          {"id": 102, "cls": "Edit", "x": 6, "y": 142, "w": 218, "h": 12, "style": 1350631552, "exstyle": 512},
          {"id": 103, "cls": "Static", "x": 6, "y": 157, "w": 218, "h": 10, "style": 1342177292, "exstyle": 0},
          {"id": 1, "cls": "Button", "x": 100, "y": 171, "w": 60, "h": 14, "style": 1342242817, "exstyle": 0},
          {"id": 2, "cls": "Button", "x": 164, "y": 171, "w": 60, "h": 14, "style": 1342242816, "exstyle": 0}]})"),
                    0, true, owner) {
    setTitle(res::str(50516));
    const size_t bar = filter.find('|');
    item(IDC_FILTER)->setText(filter.substr(0, bar));
    if (bar != std::string::npos)
      extension_ = filter.substr(bar + 2, filter.find_first_of("|;", bar + 1) - bar - 2); // "*.exe" without the star
    button(IDOK)->setText(res::str(50026));
    button(IDCANCEL)->setText(res::str(50006));
    list_ = item<ListBox>(IDC_FILES);
    name_ = item<Edit>(IDC_NAME);
    list_->onCommand = [this](Control *, int code) {
      const int i = list_->curSel();
      if (i < 0)
        return;
      if (code == LBN_SELCHANGE && !list_->itemData(i))
        name_->setText(list_->itemText(i));
      else if (code == LBN_DBLCLK)
        choose(entry(i));
    };
    onOk = [this] {
      // Enter in the list opens a folder
      const int i = list_->curSel();
      if (focusWidget() == list_ && i >= 0 && list_->itemData(i))
        choose(entry(i));
      else if (!name_->text().empty())
        choose(dir_ / toPath(name_->text()));
    };
  }

  void show(const fs::path &dir, const std::string &name) {
    dir_ = dir;
    name_->setText(name);
    list_->resetContent();
    std::vector<std::string> dirs, files;
    std::error_code ec;
    if (dir.empty()) {
#ifdef _WIN32
      const DWORD drives = GetLogicalDrives();
      for (int i = 0; i < 26; ++i)
        if (drives & (1u << i))
          dirs.push_back(std::string(1, char('A' + i)) + ":\\");
#endif
    } else {
      for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string n = fromPath(it->path().filename());
        std::error_code e;
        if (n.empty() || n[0] == '.')
          continue;
        if (it->is_directory(e))
          dirs.push_back(n);
        else if (matches(it->path(), n))
          files.push_back(n);
      }
    }
    auto less = [](const std::string &a, const std::string &b) { return wordCompare(a, b) < 0; };
    std::sort(dirs.begin(), dirs.end(), less);
    std::sort(files.begin(), files.end(), less);
    if (hasParent())
      list_->addString("[..]", 1);
    for (const std::string &d : dirs)
      list_->addString("[" + d + "]", 1);
    for (const std::string &f : files)
      list_->addString(f);
    list_->setTopIndex(0);
    item(IDC_DIR)->setText(fromPath(dir));
    const int sel = name.empty() ? -1 : list_->findStringExact(name);
    if (sel >= 0)
      list_->setCurSel(sel);
  }

  std::string result() const { return result_; }

private:
  bool hasParent() const {
#ifdef _WIN32
    return !dir_.empty();
#else
    return dir_ != dir_.root_path();
#endif
  }

  bool matches(const fs::path &p, const std::string &name) const {
#ifndef _WIN32
    if (equalsNoCase(extension_, ".exe") && access(p.c_str(), X_OK) == 0)
      return true;
#else
    (void)p;
#endif
    return extension_.empty() || extension_ == ".*" || endsWithNoCase(name, extension_);
  }

  fs::path entry(int i) const {
    std::string t = list_->itemText(i);
    if (!list_->itemData(i))
      return dir_ / toPath(t);
    t = t.substr(1, t.size() - 2);
    if (t != "..")
      return dir_ / toPath(t);
    // above a drive: the list of the drives
    return dir_ == dir_.root_path() ? fs::path() : dir_.parent_path();
  }

  void choose(const fs::path &p) {
    std::error_code ec;
    if (p.empty() || fs::is_directory(p, ec)) {
      show(p.lexically_normal(), "");
      setFocusWidget(list_);
    } else if (fs::exists(p, ec)) {
      result_ = fromPath(p.lexically_normal());
      endModal(IDOK);
    }
  }

  std::string extension_, result_;
  fs::path dir_;
  ListBox *list_;
  Edit *name_;
};

} // namespace

bool openFileDialog(Window *owner, const std::string &filter, std::string &path) {
  OpenFileDialog dlg(owner, filter);
  std::error_code ec;
  fs::path start = toPath(path);
  if (start.is_absolute() && fs::is_directory(start.parent_path(), ec)) {
    dlg.show(start.parent_path(), fromPath(start.filename()));
  } else {
#ifdef _WIN32
    wchar_t dir[MAX_PATH] = L"";
    GetWindowsDirectoryW(dir, MAX_PATH);
    start = dir;
#else
    start = "/usr/bin";
    if (!fs::is_directory(start, ec))
      start = fs::current_path(ec);
#endif
    dlg.show(start, "");
  }
  if (dlg.exec() != IDOK)
    return false;
  path = dlg.result();
  return true;
}
