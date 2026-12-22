#include "Help.h"

#include "ClonkDialog.h"
#include "Edit.h"
#include "GroupEdit.h"
#include "HelpView.h"
#include "ImageList.h"
#include "Json.h"
#include "ListBox.h"
#include "Res.h"
#include "Skin.h"
#include "TabControl.h"
#include "TreeView.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>

using namespace ui;

namespace {

struct Keyword {
  std::string text;
  std::vector<std::string> files;
};

struct HelpData {
  std::string dir;
  Json contents;
  std::map<int, std::string> ids;            // context id: topic file
  std::map<std::string, std::string> titles; // topic file: title
  std::set<std::string> popups;
  std::vector<Keyword> keywords;

  HelpData() {
    const std::string base = joinPath(res::dataDir(), "help");
    dir = joinPath(base, res::english() ? "en" : "de");
    if (!fileExists(joinPath(dir, "context.json")))
      dir = joinPath(base, "en");
    contents = Json::load(joinPath(dir, "contents.json"))["items"];
    const Json context = Json::load(joinPath(dir, "context.json")), topics = Json::load(joinPath(dir, "topics.json")),
               words = Json::load(joinPath(dir, "keywords.json"));
    for (const auto &[id, file] : context["ids"].members())
      ids[atoi(id.c_str())] = file.toString();
    for (const Json &t : topics.items()) {
      titles[t["file"].toString()] = t["title"].toString();
      if (t["popup"].toBool())
        popups.insert(t["file"].toString());
    }
    for (const Json &k : words.items()) {
      Keyword w{k["keyword"].toString(), {}};
      for (const Json &f : k["files"].items())
        w.files.push_back(f.toString());
      if (!w.files.empty())
        keywords.push_back(std::move(w));
    }
  }

  std::string html(const std::string &file) const {
    std::vector<uint8_t> d;
    GroupEdit::readItem(ItemPath(joinPath(dir, file)), d);
    return std::string(d.begin(), d.end());
  }
};

const HelpData &data() {
  static const HelpData d;
  return d;
}

// WinHelp's own texts
const char *text(const char *us, const char *de) { return res::english() ? us : de; }

// Dialog templates for these windows: controls in pixels / (6, 13) base units
Json makeTemplate(const char *json) { return Json::parse(json); }

constexpr int IDC_TABS = 100, IDC_TREE = 101, IDC_EDIT = 102, IDC_LIST = 103, IDC_LABEL = 104, IDC_TOPICS = 110, IDC_BACK = 111, IDC_COPY = 112;

// ------------------------------------------------------------------------------- the topic window

constexpr int BAR_HEIGHT = 34, WINDOW_MARGIN = 6;

class HelpWindow : public ClonkDialog {
public:
  static HelpWindow *current;

  HelpWindow()
      : ClonkDialog(makeTemplate(R"({"w": 280, "h": 270, "title": "", "controls": [
          {"id": 110, "cls": "Button", "x": 4, "y": 4, "w": 60, "h": 14, "style": 1342242816, "exstyle": 0},
          {"id": 111, "cls": "Button", "x": 68, "y": 4, "w": 50, "h": 14, "style": 1342242816, "exstyle": 0},
          {"id": 112, "cls": "Button", "x": 122, "y": 4, "w": 50, "h": 14, "style": 1342242816, "exstyle": 0},
          {"id": 2, "cls": "Button", "x": 176, "y": 4, "w": 50, "h": 14, "style": 1342242816, "exstyle": 0}]})"),
                    0, true, nullptr) {
    setTitle("Clonk Planet - " + res::str(50019));
    setResizable(true);
    setMinimumClientSize({360, 200});
    button(IDC_TOPICS)->setText(text("Help Topics", "Hilfethemen"));
    button(IDC_BACK)->setText(text("Back", "Zurück"));
    button(IDC_COPY)->setText(text("Copy", "Kopieren"));
    button(IDCANCEL)->setText(text("Close", "Schließen"));
    view_ = new HelpView(this, data().dir, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL, WS_EX_CLIENTEDGE);
    view_->onLink = [this](const std::string &href) {
      App::post([this, href] {
        if (current == this)
          showTopic(href);
      });
    };
    button(IDC_TOPICS)->onClick = [this] { help::showContents(this); };
    button(IDC_BACK)->onClick = [this] {
      if (history_.empty())
        return;
      const std::string file = history_.back();
      history_.pop_back();
      topic_.clear();
      showTopic(file);
    };
    button(IDC_COPY)->onClick = [this] { App::setClipboard(view_->plainText()); };
    onCancel = [this] { close(); };
    onClosed = [this] {
      if (current == this)
        current = nullptr;
      App::post([this] { delete this; });
    };
    resized();
    setFocusWidget(view_);
  }

  void resized() override {
    ClonkDialog::resized();
    if (view_)
      view_->setGeometry(Rect(WINDOW_MARGIN, BAR_HEIGHT, width() - WINDOW_MARGIN, height() - WINDOW_MARGIN));
  }

  void showTopic(const std::string &file) {
    if (!data().titles.count(file))
      return;
    if (!topic_.empty() && topic_ != file)
      history_.push_back(topic_);
    topic_ = file;
    view_->setHtml(data().html(file));
    button(IDC_BACK)->setEnabled(!history_.empty());
  }

private:
  HelpView *view_ = nullptr;
  std::string topic_;
  std::vector<std::string> history_;
};

HelpWindow *HelpWindow::current = nullptr;

void openTopic(const std::string &file) {
  if (!HelpWindow::current)
    HelpWindow::current = new HelpWindow;
  HelpWindow *w = HelpWindow::current;
  w->showTopic(file);
  if (!w->isOpen())
    w->open();
  w->activate();
}

// ------------------------------------------------------------------------------------ Help Topics

// the icons of the contents: closed book, open book, page
Image icon(const char *const rows[16]) {
  Image img(16, 16);
  for (int y = 0; y < 16; ++y)
    for (int x = 0; x < 16; ++x)
      switch (rows[y][x]) {
      case '.': img.setPixel(x, y, rgb(0, 0, 0)); break;
      case 'd': img.setPixel(x, y, rgb(0, 0, 128)); break;
      case 'b': img.setPixel(x, y, rgb(0, 0, 255)); break;
      case 'l': img.setPixel(x, y, rgb(128, 128, 255)); break;
      case 'w': img.setPixel(x, y, rgb(255, 255, 255)); break;
      case 'g': img.setPixel(x, y, rgb(128, 128, 128)); break;
      case 'q': img.setPixel(x, y, rgb(128, 0, 128)); break;
      }
  return img;
}

const char *const BOOK_CLOSED[16] = {
    "                ", "    .........   ", "   .dlbbbbbbd.  ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ",
    "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ", "  .dlbbbbbbd.w. ",
    "  .dddddddd.w.  ", "  ..........g.  ", "   .wwwwwwww.   ", "    ........    "};
const char *const BOOK_OPEN[16] = {
    "                ", "                ", "                ", " ...        ... ", " .ww..    ..ww. ", " .wwww.  .wwww. ",
    " .wgwww..wwgww. ", " .wwgwww.wwwgw. ", " .wwwwgw.wwwww. ", " .wgwwww.wgwww. ", " .wwgwww.wwgww. ", " ..wwwgw.wwww.. ",
    " bb..www.ww..bb ", "  bbb...b..bbb  ", "    dddd.dddd   ", "                "};
const char *const PAGE[16] = {
    "                ", "  ........      ", "  .wwwwww.w.    ", "  .wwwwww.ww.   ", "  .wwwqqq....   ", "  .wwqwwwqwg.   ",
    "  .wwwwwwqwg.   ", "  .wwwwwqwwg.   ", "  .wwwwqwwwg.   ", "  .wwwwqwwwg.   ", "  .wwwwwwwwg.   ", "  .wwwwqwwwg.   ",
    "  .wwwwwwwwg.   ", "  .ggggggggg.   ", "  ...........   ", "                "};

class TopicsDialog : public ClonkDialog {
public:
  explicit TopicsDialog(Window *owner)
      : ClonkDialog(makeTemplate(R"({"w": 230, "h": 210, "title": "", "controls": [
          {"id": 100, "cls": "SysTabControl32", "x": 5, "y": 5, "w": 220, "h": 180, "style": 1342242816, "exstyle": 0},
          {"id": 101, "cls": "SysTreeView32", "x": 11, "y": 25, "w": 208, "h": 154, "style": 1350631456, "exstyle": 512},
          {"id": 104, "cls": "Static", "x": 11, "y": 25, "w": 208, "h": 10, "style": 1342308352, "exstyle": 0},
          {"id": 102, "cls": "Edit", "x": 11, "y": 36, "w": 208, "h": 12, "style": 1350631552, "exstyle": 512},
          {"id": 103, "cls": "ListBox", "x": 11, "y": 52, "w": 208, "h": 127, "style": 1352728833, "exstyle": 512},
          {"id": 1, "cls": "Button", "x": 101, "y": 190, "w": 60, "h": 14, "style": 1342242817, "exstyle": 0},
          {"id": 2, "cls": "Button", "x": 165, "y": 190, "w": 60, "h": 14, "style": 1342242816, "exstyle": 0}]})"),
                    0, true, owner) {
    setTitle("Clonk Planet - " + std::string(text("Help Topics", "Hilfethemen")));
    setBackground(1020);
    tabs_ = item<TabControl>(IDC_TABS);
    tabs_->addItem(text("Contents", "Inhalt"));
    tabs_->addItem("Index");
    tree_ = item<TreeView>(IDC_TREE);
    icons_.add(icon(BOOK_CLOSED));
    icons_.add(icon(BOOK_OPEN));
    icons_.add(icon(PAGE));
    tree_->setImageList(&icons_);
    fill(nullptr, data().contents);
    tree_->onItemExpanded = [this](TreeItem *it, bool expanded) {
      tree_->setItemImage(it, expanded, expanded);
      updateButton();
    };
    tree_->onSelChanged = [this](TreeItem *, TreeItem *, int) { updateButton(); };
    tree_->onDoubleClick = [this] {
      if (!selectedFile().empty())
        accept();
      return !selectedFile().empty();
    };
    item(IDC_LABEL)->setText(text("Type the first letters of the word:", "Geben Sie den Anfang des Wortes ein:"));
    list_ = item<ListBox>(IDC_LIST);
    std::vector<const Keyword *> sorted;
    for (const Keyword &k : data().keywords)
      sorted.push_back(&k);
    for (size_t i = 0; i < sorted.size(); ++i)
      list_->addString(sorted[i]->text, (intptr_t)sorted[i]);
    list_->setCurSel(0);
    item<Edit>(IDC_EDIT)->onCommand = [this](Control *, int code) {
      const int i = code == EN_CHANGE ? list_->findString(item(IDC_EDIT)->text()) : -1;
      if (i >= 0)
        list_->setCurSel(i);
    };
    list_->onCommand = [this](Control *, int code) {
      if (code == LBN_DBLCLK)
        accept();
    };
    button(IDCANCEL)->setText(res::str(50006));
    onOk = [this] { accept(); };
    tabs_->onSelChange = [this] { showTab(tabs_->curSel()); };
    if (!tree_->roots().empty())
      tree_->select(tree_->roots().front().get());
    static int last = 0;
    last_ = &last;
    showTab(last);
  }

  const std::string &file() const { return file_; }

  void showTab(int tab) {
    *last_ = tab;
    tabs_->setCurSel(tab);
    tree_->setVisible(tab == 0);
    for (int id : {IDC_LABEL, IDC_EDIT, IDC_LIST})
      item(id)->setVisible(tab == 1);
    setFocusWidget(tab == 0 ? (Widget *)tree_ : item(IDC_EDIT));
    updateButton();
  }

  void paint(Canvas &c) override {
    // the page of the tab control is light
    ClonkDialog::paint(c);
    const Rect t = tabs_->geometry();
    const Rect page(t.left + 2, t.top + tabs_->paneTop() + 2, t.right - 2, t.bottom - 2);
    c.tile(res::bitmap(1019), page, page.topLeft());
  }

private:
  void fill(TreeItem *parent, const Json &items) {
    for (const Json &i : items.items()) {
      const bool book = i.contains("children");
      const int image = book ? 0 : 2;
      TreeItem *it = tree_->insertItem(parent, -1, i["title"].toString(), image, image, book ? 0 : (uintptr_t)&i["file"].toString());
      if (book)
        fill(it, i["children"]);
    }
  }

  std::string selectedFile() const {
    if (tabs_->curSel() == 1)
      return list_->curSel() < 0 ? std::string() : ((const Keyword *)list_->itemData(list_->curSel()))->files.front();
    TreeItem *it = tree_->selected();
    return it && it->data() ? *(const std::string *)it->data() : std::string();
  }

  void updateButton() {
    TreeItem *it = tree_->selected();
    const bool book = tabs_->curSel() == 0 && it && !it->data();
    button(IDOK)->setText(!book ? res::str(50317) : it->expanded() ? text("Close", "Schließen") : text("Open", "Öffnen"));
    button(IDOK)->setEnabled(book || !selectedFile().empty());
  }

  void accept() {
    file_ = selectedFile();
    if (!file_.empty())
      endModal(IDOK);
    else if (tabs_->curSel() == 0 && tree_->selected())
      tree_->expand(tree_->selected(), TVE_TOGGLE, true);
  }

  TabControl *tabs_;
  TreeView *tree_;
  ListBox *list_;
  ImageList icons_{16, 16};
  std::string file_;
  int *last_;
};

// ------------------------------------------------------------------------------------- the popups

constexpr int SHADOW = 4, POPUP_WIDTH = 340;

// pale yellow with a black border and a shadow; closes with any click
class HelpPopup : public Widget {
public:
  HelpPopup(Window *w, const std::string &file, Point pos) : Widget(nullptr) {
    view_ = new HelpView(this, data().dir, WS_CHILD | WS_VISIBLE, 0);
    view_->setHtml(data().html(file));
    const int max_width = std::min(POPUP_WIDTH, w->width() - SHADOW - 2);
    const int width = std::min(max_width, view_->measure(max_width).w);
    const int height = view_->measure(width).h;
    view_->setGeometry(Rect::xywh(1, 1, width, height));
    view_->onClickText = [this] { window()->closePopup(this); };
    const Size size{width + 2 + SHADOW, height + 2 + SHADOW};
    // below the point, inside the window
    int y = pos.y;
    if (y + size.h > w->height())
      y = std::max(0, w->height() - size.h);
    setGeometry(Rect::xywh(std::clamp(pos.x, 0, std::max(0, w->width() - size.w)), y, size.w, size.h));
  }

  void paint(Canvas &c) override {
    const Rect box(0, 0, width() - SHADOW, height() - SHADOW), shadow = box.offset(SHADOW, SHADOW);
    for (int y = shadow.top; y < shadow.bottom; ++y)
      for (int x = shadow.left; x < shadow.right; ++x)
        if (!box.contains({x, y})) {
          const Color p = c.pixelAt(x, y);
          c.pixel(x, y, rgb(red(p) / 2, green(p) / 2, blue(p) / 2));
        }
    c.fill(box, rgb(0, 0, 0));
  }
  void mouseUp(const MouseEvent &) override { window()->closePopup(this); }
  bool keyDown(const KeyEvent &) override {
    window()->closePopup(this);
    return true;
  }

private:
  HelpView *view_;
};

} // namespace

namespace help {

std::unique_ptr<Window> testWindow(Window *owner, const std::string &topic) {
  if (topic.empty())
    return std::make_unique<TopicsDialog>(owner);
  auto w = std::make_unique<HelpWindow>();
  w->onClosed = nullptr;
  w->showTopic(topic);
  return w;
}

void showContents(Window *owner) {
  std::string file;
  {
    TopicsDialog dlg(owner);
    if (dlg.exec() == IDOK)
      file = dlg.file();
  }
  if (!file.empty())
    openTopic(file);
}

void showContext(Window *owner, unsigned context) {
  const auto it = data().ids.find((int)context);
  if (it == data().ids.end())
    showContents(owner);
  else
    openTopic(it->second);
}

bool showPopup(Window *owner, int control_id, Point pos) {
  const auto it = data().ids.find(control_id);
  if (it == data().ids.end())
    return false;
  if (!data().popups.count(it->second)) {
    openTopic(it->second);
    return true;
  }
  owner->openPopup(new HelpPopup(owner, it->second, pos), nullptr, nullptr, true);
  return true;
}

bool contextHelp(Window *w) {
  // HELPINFO::iCtrlId, from the control up its parents
  auto show = [w](Widget *c) {
    for (; c && c != w; c = c->parent())
      if (c->id() && data().ids.count(c->id()))
        return showPopup(w, c->id(), c->mapToWindow({0, c->height()}) + Point(8, 2));
    return false;
  };
  return show(w->widgetUnderMouse()) || show(w->focusWidget());
}

void quit() {
  if (HelpWindow *w = HelpWindow::current)
    w->close();
}

} // namespace help
