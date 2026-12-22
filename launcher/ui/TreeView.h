/* The tree view of comctl32 version 5 (SysTreeView32 without visual styles). Layout, drawing and
   behavior follow the original launcher's screenshots and comctl32: rows as high as the font plus
   three pixels (rounded down to even), the state image at the bottom of the row, the label three
   pixels right of the icon with the text two pixels further in, dotted lines on the even pixels,
   selection on button release (a press may start a drag first), type-ahead search. */

#pragma once

#include "Control.h"
#include "ImageList.h"

#include <memory>
#include <vector>

namespace ui {

// Tree view styles
enum : uint32_t {
  TVS_HASBUTTONS = 0x1,
  TVS_HASLINES = 0x2,
  TVS_LINESATROOT = 0x4,
  TVS_EDITLABELS = 0x8,
  TVS_DISABLEDRAGDROP = 0x10,
  TVS_SHOWSELALWAYS = 0x20,
  TVS_NOTOOLTIPS = 0x80,
  TVS_CHECKBOXES = 0x100,
  TVS_TRACKSELECT = 0x200,
  TVS_SINGLEEXPAND = 0x400,
  TVS_FULLROWSELECT = 0x1000,
  TVS_NOSCROLL = 0x2000,
  TVS_NONEVENHEIGHT = 0x4000,
};

// Hit test results (TVHT_*)
enum : unsigned {
  TVHT_NOWHERE = 0x1,
  TVHT_ONITEMICON = 0x2,
  TVHT_ONITEMLABEL = 0x4,
  TVHT_ONITEMINDENT = 0x8,
  TVHT_ONITEMBUTTON = 0x10,
  TVHT_ONITEMRIGHT = 0x20,
  TVHT_ONITEMSTATEICON = 0x40,
  TVHT_ONITEM = TVHT_ONITEMICON | TVHT_ONITEMLABEL | TVHT_ONITEMSTATEICON,
  TVHT_ABOVE = 0x100,
  TVHT_BELOW = 0x200,
  TVHT_TORIGHT = 0x400,
  TVHT_TOLEFT = 0x800,
};

// TVM_EXPAND actions
enum { TVE_COLLAPSE = 1, TVE_EXPAND = 2, TVE_TOGGLE = 3 };
// The cause of a selection change (TVC_*)
enum { TVC_UNKNOWN = 0, TVC_BYMOUSE = 1, TVC_BYKEYBOARD = 2 };

class TreeView;
class Edit;

class TreeItem {
public:
  TreeItem *parent() const { return parent_; }
  const std::vector<std::unique_ptr<TreeItem>> &children() const { return children_; }
  // Position among the siblings
  int index() const;
  TreeItem *nextSibling() const;
  TreeItem *prevSibling() const;
  int level() const { return level_; }
  // Whether the item is in the expanded part of the tree
  bool isShown() const { return order_ >= 0; }

  const std::string &text() const { return text_; }
  int image() const { return image_; }
  int selectedImage() const { return selected_image_; }
  int stateImage() const { return state_image_; }
  bool bold() const { return bold_; }
  bool expanded() const { return expanded_; }
  bool selected() const { return selected_; }
  uintptr_t data() const { return data_; }

private:
  friend class TreeView;
  TreeItem *parent_ = nullptr;
  std::vector<std::unique_ptr<TreeItem>> *siblings_ = nullptr; // the list the item is in
  std::vector<std::unique_ptr<TreeItem>> children_;
  std::string text_;
  int image_ = 0, selected_image_ = 0, state_image_ = 0;
  bool bold_ = false, expanded_ = false, expanded_once_ = false, selected_ = false;
  uintptr_t data_ = 0;
  int level_ = 0, order_ = -1;
  mutable int text_width_ = -1;
};

class TreeView : public Control {
public:
  struct Hit {
    TreeItem *item = nullptr;
    unsigned flags = TVHT_NOWHERE;
  };

  TreeView(Widget *parent, uint32_t style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT,
           uint32_t exstyle = WS_EX_CLIENTEDGE);
  ~TreeView() override;

  void setStyle(uint32_t style) override;

  // TVM_INSERTITEM at a position among the parent's children (-1: last); a null parent is the root
  TreeItem *insertItem(TreeItem *parent, int index, const std::string &text, int image = 0, int selected_image = 0,
                       uintptr_t data = 0);
  // TVM_DELETEITEM with its children (onDeleteItem for each)
  void deleteItem(TreeItem *item);
  void deleteChildren(TreeItem *item);
  void deleteAll();
  const std::vector<std::unique_ptr<TreeItem>> &roots() const { return roots_; }
  const std::vector<std::unique_ptr<TreeItem>> &childrenOf(const TreeItem *item) const {
    return item ? item->children_ : roots_;
  }

  void setItemText(TreeItem *item, const std::string &text);
  void setItemImage(TreeItem *item, int image, int selected_image);
  // Index in the state image list, 0 for none
  void setStateImage(TreeItem *item, int index);
  // TVIS_BOLD
  void setBold(TreeItem *item, bool bold);
  void setItemData(TreeItem *item, uintptr_t data) { item->data_ = data; }

  // TVM_EXPAND. user: like a click on the button (notifications every time, the view scrolls to
  // show the children); otherwise the expand notifications only come the first time.
  bool expand(TreeItem *item, int action, bool user = false);

  TreeItem *selected() const { return selected_; }
  // TVM_SELECTITEM(TVGN_CARET). Returns false if onSelChanging refused.
  bool select(TreeItem *item, int cause = TVC_UNKNOWN);
  // TVGN_DROPHILITE: the drop target of a drag, highlighted instead of the selection
  void setDropHilite(TreeItem *item);
  TreeItem *dropHilite() const { return drop_; }
  // TVM_ENSUREVISIBLE: expands the parents and scrolls the item into view
  void ensureVisible(TreeItem *item);
  // TVGN_FIRSTVISIBLE
  TreeItem *firstVisible() const;
  void setFirstVisible(TreeItem *item);
  // TVM_GETVISIBLECOUNT: rows that fit completely
  int visibleCount() const;
  // Shown items in order (the expanded part of the tree)
  const std::vector<TreeItem *> &shownItems() const;

  // TVM_HITTEST at a point in widget coordinates
  Hit hitTest(Point p) const;
  // TVM_GETITEMRECT in widget coordinates: the row, or the label (text_only); empty if not shown
  Rect itemRect(const TreeItem *item, bool text_only) const;

  // TVM_SETIMAGELIST: the lists are not owned
  void setImageList(const ImageList *list);
  void setStateImageList(const ImageList *list);
  // The font of TVIS_BOLD items (the normal font is the control's)
  void setBoldFont(std::shared_ptr<Font> font);
  int indent() const { return indent_; }
  void setIndent(int indent);
  int itemHeight() const;
  // TVM_SETITEMHEIGHT; -1 for the height from the font and the images
  void setItemHeight(int height);

  // TVM_EDITLABEL: an edit control over the label (TVS_EDITLABELS)
  void editLabel(TreeItem *item);
  void endEditLabel(bool cancel);
  bool editing() const { return edit_ != nullptr; }

  // Notifications (WM_NOTIFY). For the ones returning bool, true is a nonzero return value.
  std::function<bool(TreeItem *old_item, TreeItem *new_item, int cause)> onSelChanging; // true: keep the old one
  std::function<void(TreeItem *old_item, TreeItem *new_item, int cause)> onSelChanged;
  std::function<bool(TreeItem *item, bool expand)> onItemExpanding; // true: don't
  std::function<void(TreeItem *item, bool expanded)> onItemExpanded;
  std::function<void(TreeItem *item)> onDeleteItem;
  // NM_CLICK with where the click was (GetMessagePos): true skips the default handling
  std::function<bool(const Hit &)> onClick;
  std::function<bool()> onDoubleClick; // NM_DBLCLK: true skips the toggle
  std::function<bool()> onRightClick;  // NM_RCLICK: true skips the context menu
  std::function<void(Point pos)> onContextMenu; // WM_CONTEXTMENU, widget coordinates
  std::function<void(int key)> onKeyDown;       // TVN_KEYDOWN
  std::function<bool(TreeItem *item)> onBeginLabelEdit; // true: no editing
  // TVN_ENDLABELEDIT: text is null when cancelled. Return true to take the new text.
  std::function<bool(TreeItem *item, const std::string *text)> onEndLabelEdit;
  // TVN_BEGINDRAG / TVN_BEGINRDRAG: the mouse moved with a button held on an item. While the drag
  // lasts the moves and the release come here (widget coordinates) and the drag image follows.
  std::function<void(TreeItem *item, Point pos, bool right)> onBeginDrag;
  std::function<void(Point pos)> onDragMove;
  std::function<void(Point pos, bool cancelled)> onDragEnd;

  // TVM_CREATEDRAGIMAGE: icon and label of the item
  Image createDragImage(const TreeItem *item) const;
  // While dragging: the image shown at the cursor, its hot spot
  void setDragImage(const Image &image, Point hotspot);
  // The modifier keys at the last move or the release of a drag
  unsigned dragMods() const { return drag_mods_; }
  bool dragging() const { return drag_ != DragNone; }
  void endDrag();

  // The whole label of an item that does not fit (unless TVS_NOTOOLTIPS)
  std::string toolTip(Point local, Point *at) const override;
  void paintClient(Canvas &c, const Rect &client) override;
  void paintOverlay(Canvas &c) override;
  void mouseDown(const MouseEvent &e) override;
  void mouseDoubleClick(const MouseEvent &e) override;
  void mouseMove(const MouseEvent &e) override;
  void mouseUp(const MouseEvent &e) override;
  void mouseWheel(Point p, int delta) override;
  void captureLost() override;
  bool keyDown(const KeyEvent &e) override;
  bool charInput(uint32_t c) override;
  unsigned wantedKeys() const override { return WANT_ARROWS | WANT_CHARS; }
  void focusIn() override;
  void focusOut() override;
  void resized() override;
  void scrolled(int bar, int code, int pos) override;

private:
  struct Metrics {
    int lines, state, image, label, text_width; // x offsets in client coordinates
  };
  Metrics metrics(const TreeItem *item) const;
  const Font &itemFont(const TreeItem *item) const;
  std::shared_ptr<Font> itemFontPtr(const TreeItem *item) const;
  int textWidth(const TreeItem *item) const;
  bool hasChildren(const TreeItem *item) const { return !item->children_.empty(); }
  bool lar() const;
  Point toClient(Point p) const;
  int rowTop(const TreeItem *item) const;

  void relayout();          // the shown list, then the scroll bars
  void rebuildList() const; // shown items in order, levels
  void updateScrollBars();
  void scrollTo(int top);
  void scrollXTo(int x);
  int maxTop() const;

  void drawItem(Canvas &c, const TreeItem *item, int top, bool in_focus) const;
  bool highlighted(const TreeItem *item, bool in_focus) const;

  bool expandItem(TreeItem *item, bool user);
  bool collapseItem(TreeItem *item, bool user);
  void toggle(TreeItem *item, bool user);
  void removeItem(TreeItem *item);
  void notifyDelete(TreeItem *item);
  bool isDescendant(const TreeItem *ancestor, const TreeItem *item) const;
  TreeItem *listItem(TreeItem *from, int delta) const;
  void finishClick();
  void startEditTimer();
  void stopEditTimer();

  std::vector<std::unique_ptr<TreeItem>> roots_;
  mutable std::vector<TreeItem *> list_;
  mutable bool list_dirty_ = true;
  TreeItem *selected_ = nullptr, *focused_ = nullptr, *drop_ = nullptr;
  int top_ = 0, scroll_x_ = 0;
  int indent_ = 19, custom_height_ = -1;
  const ImageList *images_ = nullptr, *state_images_ = nullptr;
  std::shared_ptr<Font> bold_font_;
  bool in_layout_ = false;
  int wheel_rest_ = 0;

  // a press that may turn into a drag (TREEVIEW_TrackMouse)
  enum { PressNone, PressLeft, PressRight } press_ = PressNone;
  Point press_pos_;
  Hit press_hit_;
  bool press_label_edit_ = false;
  enum { DragNone, DragLeft, DragRight } drag_ = DragNone;
  Image drag_image_;
  Point drag_hotspot_, drag_pos_;
  unsigned drag_mods_ = 0;

  int edit_timer_ = 0;
  Edit *edit_ = nullptr;
  TreeItem *edit_item_ = nullptr;

  std::u32string search_;
  double search_time_ = -10;
  // posted calls check that the control still exists
  std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

} // namespace ui
