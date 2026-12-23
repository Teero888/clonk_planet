#include "Widget.h"
#include "Window.h"

#include <algorithm>

namespace ui {

Widget::Widget(Widget *parent) {
  if (parent)
    setParent(parent);
}

Widget::~Widget() {
  // children first, while this is still a Widget
  while (!children_.empty())
    delete children_.back();
  if (Window *w = window())
    w->widgetGone(this, true);
  if (parent_) {
    auto &siblings = parent_->children_;
    siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
    parent_->update();
  }
}

void Widget::setParent(Widget *parent) {
  if (parent_ == parent)
    return;
  if (parent_) {
    if (Window *w = window())
      w->widgetGone(this, false);
    auto &siblings = parent_->children_;
    siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
    parent_->update();
  }
  parent_ = parent;
  if (parent_)
    parent_->children_.push_back(this);
  update();
}

Window *Widget::window() const {
  const Widget *w = this;
  while (w->parent_)
    w = w->parent_;
  return dynamic_cast<Window *>(const_cast<Widget *>(w));
}

void Widget::setGeometry(const Rect &r) {
  if (r == geometry_)
    return;
  update();
  const bool resized_ = r.size() != geometry_.size();
  geometry_ = r;
  update();
  if (resized_) {
    layoutNonClient();
    resized();
  }
}

void Widget::setVisible(bool visible) {
  if (visible_ == visible)
    return;
  visible_ = visible;
  if (!visible)
    if (Window *w = window())
      w->widgetGone(this, false); // gives up focus, hover and capture inside it
  if (parent_)
    parent_->update();
  update();
  visibilityChanged();
}

bool Widget::isVisible() const {
  for (const Widget *w = this; w; w = w->parent_)
    if (!w->visible_)
      return false;
  return true;
}

void Widget::setEnabled(bool enabled) {
  if (enabled_ == enabled)
    return;
  enabled_ = enabled;
  if (!enabled)
    if (Window *w = window())
      w->widgetGone(this, false); // gives up focus and capture inside it
  enabledChanged();
}

bool Widget::isEnabled() const {
  for (const Widget *w = this; w; w = w->parent_)
    if (!w->enabled_)
      return false;
  return true;
}

Widget *Widget::findChild(int id) const {
  for (Widget *c : children_) {
    if (c->id_ == id)
      return c;
    if (Widget *d = c->findChild(id))
      return d;
  }
  return nullptr;
}

void Widget::raise() {
  if (!parent_)
    return;
  auto &s = parent_->children_;
  s.erase(std::remove(s.begin(), s.end(), this), s.end());
  s.push_back(this);
  update();
}

void Widget::lower() {
  if (!parent_)
    return;
  auto &s = parent_->children_;
  s.erase(std::remove(s.begin(), s.end(), this), s.end());
  s.insert(s.begin(), this);
  update();
}

void Widget::setFocus() {
  if (Window *w = window())
    w->setFocusWidget(this);
}

bool Widget::hasFocus() const {
  Window *w = window();
  return w && w->focusWidget() == this;
}

std::string Widget::toolTip(Point, Point *) const { return tooltip_; }

void Widget::update() {
  if (Window *w = window())
    w->invalidate();
}

Point Widget::mapToWindow(Point p) const {
  for (const Widget *w = this; w && w->parent_; w = w->parent_)
    p = p + w->geometry_.topLeft();
  return p;
}

Point Widget::mapFromWindow(Point p) const {
  for (const Widget *w = this; w && w->parent_; w = w->parent_)
    p = p - w->geometry_.topLeft();
  return p;
}

Widget *Widget::childAt(Point p) {
  if (!visible_ || !rect().contains(p))
    return nullptr;
  for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
    Widget *c = *it;
    if (Widget *hit = c->childAt(p - c->geometry_.topLeft()))
      return hit;
  }
  return mouseTransparent() ? nullptr : this;
}

void Widget::paint(Canvas &) {}

void Widget::paintTree(Canvas &c) {
  if (!visible_)
    return;
  const Canvas::State s = c.save();
  c.clip(rect());
  if (!c.clipRect().empty()) {
    paint(c);
    for (Widget *child : children_) {
      if (!child->visible_)
        continue;
      const Canvas::State cs = c.save();
      c.translate(child->geometry_.left, child->geometry_.top);
      child->paintTree(c);
      c.restore(cs);
    }
    paintOverlay(c);
  }
  c.restore(s);
}

} // namespace ui
