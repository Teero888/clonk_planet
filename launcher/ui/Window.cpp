#include "Window.h"
#include "Theme.h"

#include "Menu.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <map>
#include <mutex>
#include <stdio.h>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <errno.h>
#include <spawn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

namespace ui {

// Application state ------------------------------------------------------------------------------

namespace {

struct Timer {
  double due;
  int ms;
  bool repeat;
  std::function<void()> fn;
};

struct AppState {
  bool initialized = false;
  bool offscreen = false;
  bool quit = false;
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
  std::vector<Window *> windows;
  std::map<int, Timer> timers;
  int next_timer = 1;
  std::mutex post_mutex;
  std::vector<std::function<void()>> posted;
  std::string clipboard; // offscreen
  GLFWcursor *cursors[(int)Cursor::Custom] = {};
};

AppState &app() {
  static AppState state;
  return state;
}

bool isAncestor(const Widget *ancestor, const Widget *w) {
  for (; w; w = w->parent())
    if (w == ancestor)
      return true;
  return false;
}

// Tab stops in tree order
void collectTabStops(Widget *w, std::vector<Widget *> &out) {
  for (Widget *c : w->children()) {
    if (!c->isVisibleFlag() || !c->isEnabledFlag())
      continue;
    if (c->tabStop() && c->focusable())
      out.push_back(c);
    collectTabStops(c, out);
  }
}

// Visible, enabled widgets in tree order (mnemonic search)
void collectWidgets(Widget *w, std::vector<Widget *> &out) {
  for (Widget *c : w->children()) {
    if (!c->isVisibleFlag() || !c->isEnabledFlag())
      continue;
    out.push_back(c);
    collectWidgets(c, out);
  }
}

uint32_t lowerCase(uint32_t cp) {
  if (cp < 0x80)
    return (uint32_t)tolower((int)cp);
  if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7)
    return cp + 0x20;
  return cp;
}

} // namespace

// Native windows ---------------------------------------------------------------------------------

struct Window::Native {
  GLFWwindow *glfw = nullptr;
};

namespace {

Window *windowOf(GLFWwindow *w) { return static_cast<Window *>(glfwGetWindowUserPointer(w)); }

// A position in the native window as client pixels (the menu bar is above the client area)
Point clientPoint(GLFWwindow *g, double x, double y) { return {(int)floor(x), (int)floor(y) - windowOf(g)->nonClientTop()}; }

unsigned modsOf(int glfw_mods) {
  unsigned m = 0;
  if (glfw_mods & GLFW_MOD_SHIFT)
    m |= MOD_SHIFT;
  if (glfw_mods & GLFW_MOD_CONTROL)
    m |= MOD_CONTROL;
  if (glfw_mods & GLFW_MOD_ALT)
    m |= MOD_ALT;
  return m;
}

int virtualKey(int key) {
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
    return 'A' + (key - GLFW_KEY_A);
  if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
    return '0' + (key - GLFW_KEY_0);
  if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F24)
    return VK_F1 + (key - GLFW_KEY_F1);
  if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
    return VK_NUMPAD0 + (key - GLFW_KEY_KP_0);
  switch (key) {
  case GLFW_KEY_SPACE: return VK_SPACE;
  case GLFW_KEY_APOSTROPHE: return VK_OEM_7;
  case GLFW_KEY_COMMA: return VK_OEM_COMMA;
  case GLFW_KEY_MINUS: return VK_OEM_MINUS;
  case GLFW_KEY_PERIOD: return VK_OEM_PERIOD;
  case GLFW_KEY_SLASH: return VK_OEM_2;
  case GLFW_KEY_SEMICOLON: return VK_OEM_1;
  case GLFW_KEY_EQUAL: return VK_OEM_PLUS;
  case GLFW_KEY_LEFT_BRACKET: return VK_OEM_4;
  case GLFW_KEY_BACKSLASH: return VK_OEM_5;
  case GLFW_KEY_RIGHT_BRACKET: return VK_OEM_6;
  case GLFW_KEY_GRAVE_ACCENT: return VK_OEM_3;
  case GLFW_KEY_WORLD_1: return VK_OEM_102;
  case GLFW_KEY_ESCAPE: return VK_ESCAPE;
  case GLFW_KEY_ENTER: return VK_RETURN;
  case GLFW_KEY_KP_ENTER: return VK_RETURN;
  case GLFW_KEY_TAB: return VK_TAB;
  case GLFW_KEY_BACKSPACE: return VK_BACK;
  case GLFW_KEY_INSERT: return VK_INSERT;
  case GLFW_KEY_DELETE: return VK_DELETE;
  case GLFW_KEY_RIGHT: return VK_RIGHT;
  case GLFW_KEY_LEFT: return VK_LEFT;
  case GLFW_KEY_DOWN: return VK_DOWN;
  case GLFW_KEY_UP: return VK_UP;
  case GLFW_KEY_PAGE_UP: return VK_PRIOR;
  case GLFW_KEY_PAGE_DOWN: return VK_NEXT;
  case GLFW_KEY_HOME: return VK_HOME;
  case GLFW_KEY_END: return VK_END;
  case GLFW_KEY_CAPS_LOCK: return VK_CAPITAL;
  case GLFW_KEY_SCROLL_LOCK: return VK_SCROLL;
  case GLFW_KEY_NUM_LOCK: return VK_NUMLOCK;
  case GLFW_KEY_PRINT_SCREEN: return VK_SNAPSHOT;
  case GLFW_KEY_PAUSE: return VK_PAUSE;
  case GLFW_KEY_KP_DECIMAL: return VK_DECIMAL;
  case GLFW_KEY_KP_DIVIDE: return VK_DIVIDE;
  case GLFW_KEY_KP_MULTIPLY: return VK_MULTIPLY;
  case GLFW_KEY_KP_SUBTRACT: return VK_SUBTRACT;
  case GLFW_KEY_KP_ADD: return VK_ADD;
  case GLFW_KEY_KP_EQUAL: return VK_OEM_PLUS;
  case GLFW_KEY_LEFT_SHIFT: return VK_LSHIFT;
  case GLFW_KEY_RIGHT_SHIFT: return VK_RSHIFT;
  case GLFW_KEY_LEFT_CONTROL: return VK_LCONTROL;
  case GLFW_KEY_RIGHT_CONTROL: return VK_RCONTROL;
  case GLFW_KEY_LEFT_ALT: return VK_LMENU;
  case GLFW_KEY_RIGHT_ALT: return VK_RMENU;
  case GLFW_KEY_LEFT_SUPER: return VK_LWIN;
  case GLFW_KEY_RIGHT_SUPER: return VK_RWIN;
  case GLFW_KEY_MENU: return VK_APPS;
  default: return 0;
  }
}

// PC scan code set 1 (0x100: extended) of a GLFW scan code
int pcScancode(int scancode) {
#if defined(_WIN32)
  return scancode; // GLFW passes the Windows scan code with the extended bit
#elif defined(__APPLE__)
  (void)scancode;
  return 0;
#else
  // X11 and Wayland: evdev code + 8; evdev codes below 0x60 are the set 1 codes
  const int evdev = scancode - 8;
  if (evdev > 0 && evdev < 0x60)
    return evdev;
  switch (evdev) {
  case 96: return 0x11C;  // keypad enter
  case 97: return 0x11D;  // right control
  case 98: return 0x135;  // keypad /
  case 99: return 0x137;  // print screen
  case 100: return 0x138; // right alt
  case 102: return 0x147; // home
  case 103: return 0x148; // up
  case 104: return 0x149; // page up
  case 105: return 0x14B; // left
  case 106: return 0x14D; // right
  case 107: return 0x14F; // end
  case 108: return 0x150; // down
  case 109: return 0x151; // page down
  case 110: return 0x152; // insert
  case 111: return 0x153; // delete
  case 119: return 0x45;  // pause
  case 125: return 0x15B; // left super
  case 126: return 0x15C; // right super
  case 127: return 0x15D; // menu
  default: return 0;
  }
#endif
}

void present(Window *w) {
  Window::Native *n = w->native();
  if (!n || !n->glfw)
    return;
  const Image &img = w->render();
  glfwMakeContextCurrent(n->glfw);
  int fw, fh, ww, wh;
  glfwGetFramebufferSize(n->glfw, &fw, &fh);
  glfwGetWindowSize(n->glfw, &ww, &wh);
  glViewport(0, 0, fw, fh);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  // whole pixels on high density displays
  const int scale = std::max(1, ww > 0 ? fw / ww : 1);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, img.width());
  glPixelZoom((float)scale, (float)-scale);
  glRasterPos2f(-1, 1);
  glDrawPixels(img.width(), img.height(), GL_BGRA, GL_UNSIGNED_BYTE, img.data());
  glfwSwapBuffers(n->glfw);
}

void installCallbacks(GLFWwindow *g) {
  glfwSetCursorPosCallback(g, [](GLFWwindow *g, double x, double y) { windowOf(g)->injectMouseMove(clientPoint(g, x, y)); });
  glfwSetCursorEnterCallback(g, [](GLFWwindow *g, int entered) {
    if (!entered)
      windowOf(g)->injectMouseLeave();
  });
  glfwSetMouseButtonCallback(g, [](GLFWwindow *g, int button, int action, int mods) {
    double x, y;
    glfwGetCursorPos(g, &x, &y);
    const MouseButton b = button == GLFW_MOUSE_BUTTON_RIGHT ? MouseButton::Right : button == GLFW_MOUSE_BUTTON_MIDDLE ? MouseButton::Middle : MouseButton::Left;
    windowOf(g)->injectMouseButton(clientPoint(g, x, y), b, action == GLFW_PRESS, modsOf(mods));
  });
  glfwSetScrollCallback(g, [](GLFWwindow *g, double, double dy) {
    double x, y;
    glfwGetCursorPos(g, &x, &y);
    windowOf(g)->injectWheel(clientPoint(g, x, y), (int)(dy * 120));
  });
  glfwSetKeyCallback(g, [](GLFWwindow *g, int key, int scancode, int action, int mods) {
    KeyEvent e;
    e.key = virtualKey(key);
    e.scancode = pcScancode(scancode);
    e.mods = modsOf(mods);
    e.repeat = action == GLFW_REPEAT;
    if (e.key || e.scancode)
      windowOf(g)->injectKey(e, action != GLFW_RELEASE);
  });
  glfwSetCharCallback(g, [](GLFWwindow *g, unsigned cp) { windowOf(g)->injectChar(cp); });
  glfwSetWindowFocusCallback(g, [](GLFWwindow *g, int focused) { windowOf(g)->injectFocus(focused != 0); });
  glfwSetWindowCloseCallback(g, [](GLFWwindow *g) {
    glfwSetWindowShouldClose(g, GLFW_FALSE);
    windowOf(g)->requestClose();
  });
  glfwSetWindowRefreshCallback(g, [](GLFWwindow *g) {
#if defined(_WIN32) || defined(__APPLE__)
    // glfwPollEvents does not return while the frame is dragged
    present(windowOf(g));
#else
    // painted once after all waiting events: painting for each of them falls behind a drag, and
    // the window then plays through the old sizes
    windowOf(g)->invalidate();
#endif
  });
  glfwSetDropCallback(g, [](GLFWwindow *g, int count, const char **paths) {
    double x, y;
    glfwGetCursorPos(g, &x, &y);
    windowOf(g)->injectFilesDropped(clientPoint(g, x, y), std::vector<std::string>(paths, paths + count));
  });
  glfwSetWindowSizeCallback(g, [](GLFWwindow *g, int w, int h) {
    Window *win = windowOf(g);
    h -= win->nonClientTop();
    if (w > 0 && h > 0 && Size(w, h) != win->geometry().size())
      win->nativeResized({w, h});
  });
}

} // namespace

// Window -----------------------------------------------------------------------------------------

Window::Window(Size client, const std::string &title, Window *owner) : title_(title), owner_(owner) {
  setGeometry(Rect::at({0, 0}, client));
  app().windows.push_back(this);
}

Window::~Window() {
  hideToolTip();
  close();
  // closed popups are children too
  trash_.clear();
  // the children go while this is still a Window
  while (!children().empty())
    delete children().back();
  auto &ws = app().windows;
  ws.erase(std::remove(ws.begin(), ws.end(), this), ws.end());
  for (Window *w : ws)
    if (w->owner_ == this)
      w->owner_ = nullptr;
}

void Window::setTitle(const std::string &title) {
  title_ = title;
  if (native_ && native_->glfw)
    glfwSetWindowTitle(native_->glfw, title.c_str());
}

static Image default_icon;

void Window::setDefaultIcon(const Image &icon) { default_icon = icon; }

void Window::setIcon(const Image &icon) {
  icon_ = icon;
  if (!native_ || !native_->glfw || icon.empty())
    return;
#ifdef GLFW_PLATFORM_WAYLAND
  if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND)
    return; // no window icons there
#endif
  std::vector<unsigned char> rgba((size_t)icon.width() * icon.height() * 4);
  for (int y = 0; y < icon.height(); y++)
    for (int x = 0; x < icon.width(); x++) {
      const Color c = icon.pixel(x, y);
      unsigned char *p = &rgba[((size_t)y * icon.width() + x) * 4];
      p[0] = (unsigned char)red(c), p[1] = (unsigned char)green(c), p[2] = (unsigned char)blue(c), p[3] = (unsigned char)alpha(c);
    }
  GLFWimage img{icon.width(), icon.height(), rgba.data()};
  glfwSetWindowIcon(native_->glfw, 1, &img);
}

void Window::setResizable(bool on) {
  resizable_ = on;
  if (native_ && native_->glfw)
    glfwSetWindowAttrib(native_->glfw, GLFW_RESIZABLE, on ? GLFW_TRUE : GLFW_FALSE);
}

void Window::setMinimumClientSize(Size s) {
  min_size_ = s;
  if (native_ && native_->glfw)
    glfwSetWindowSizeLimits(native_->glfw, s.w > 0 ? s.w : GLFW_DONT_CARE, s.h > 0 ? s.h + nonClientTop() : GLFW_DONT_CARE,
                            GLFW_DONT_CARE, GLFW_DONT_CARE);
}

void Window::nativeResized(Size s) {
  setGeometry(Rect::at({0, 0}, s));
  if (menu_bar_)
    menu_bar_->setGeometry({0, -MenuBar::HEIGHT, s.w, 0});
  invalidate();
}

void Window::setClientSize(Size s) {
  nativeResized(s);
  if (native_ && native_->glfw) {
    int w, h;
    glfwGetWindowSize(native_->glfw, &w, &h);
    if (w != s.w || h != s.h + nonClientTop())
      glfwSetWindowSize(native_->glfw, s.w, s.h + nonClientTop());
  }
}

void Window::setMenuBar(MenuBar *bar) {
  if (bar == menu_bar_)
    return;
  delete menu_bar_;
  menu_bar_ = bar;
  if (bar)
    bar->setParent(this);
  // the native window grows or shrinks by the bar
  if (min_size_.w > 0 || min_size_.h > 0)
    setMinimumClientSize(min_size_);
  setClientSize(geometry().size());
}

int Window::nonClientTop() const { return menu_bar_ && menu_bar_->isVisibleFlag() ? MenuBar::HEIGHT : 0; }

void Window::open() {
  // centered on the owner, else on the primary monitor's work area
  Point p;
  if (owner_ && owner_->isOpen()) {
    const Point o = owner_->screenPos();
    p = {o.x + (owner_->width() - width()) / 2, o.y + (owner_->height() + owner_->nonClientTop() - height() - nonClientTop()) / 2};
  } else if (!App::offscreen()) {
    int x = 0, y = 0, w = 1024, h = 768;
    if (GLFWmonitor *m = glfwGetPrimaryMonitor())
      glfwGetMonitorWorkarea(m, &x, &y, &w, &h);
    p = {x + (w - width()) / 2, y + (h - height() - nonClientTop()) / 2};
  }
  open(p);
}

void Window::open(Point screen_pos) {
  if (open_)
    return;
  open_ = true;
  dirty_ = true;
  // like a dialog after WM_INITDIALOG: the first tab stop gets the focus unless one was set
  if (!focus_)
    focusNext(false);
  if (!App::offscreen()) {
    native_ = std::make_unique<Native>();
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, resizable_ ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, borderless_ ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 1);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
#ifdef GLFW_SCALE_FRAMEBUFFER
    glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_TRUE);
#endif
#ifdef GLFW_WAYLAND_APP_ID
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "clonk_launcher");
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "clonk_launcher");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "clonk_launcher");
    GLFWwindow *share = nullptr;
    native_->glfw = glfwCreateWindow(std::max(1, width()), std::max(1, height() + nonClientTop()), title_.c_str(), nullptr, share);
    if (!native_->glfw) {
      fprintf(stderr, "ui: cannot create the window \"%s\"\n", title_.c_str());
      native_.reset();
      return;
    }
    glfwSetWindowUserPointer(native_->glfw, this);
    if (min_size_.w > 0 || min_size_.h > 0)
      setMinimumClientSize(min_size_);
    installCallbacks(native_->glfw);
    glfwMakeContextCurrent(native_->glfw);
    glfwSwapInterval(0);
    glfwSetWindowPos(native_->glfw, screen_pos.x, screen_pos.y);
    if (const Image &icon = icon_.empty() ? default_icon : icon_; !icon.empty())
      setIcon(icon);
    glfwShowWindow(native_->glfw);
    present(this);
  }
  active_ = true;
}

void Window::setHidden(bool hidden) {
  if (hidden == hidden_)
    return;
  hidden_ = hidden;
  if (hidden) {
    closeAllPopups();
    releaseCapture();
  }
  if (native_ && native_->glfw) {
    if (hidden)
      glfwHideWindow(native_->glfw);
    else
      glfwShowWindow(native_->glfw);
  }
  invalidate();
}

void Window::close() {
  if (!open_)
    return;
  closeAllPopups();
  releaseCapture();
  hideToolTip();
  open_ = false;
  active_ = false;
  if (native_ && native_->glfw) {
    glfwDestroyWindow(native_->glfw);
    native_->glfw = nullptr;
  }
  native_.reset();
  if (modal_running_)
    modal_running_ = false;
  if (onClosed)
    onClosed();
}

int Window::exec() {
  if (!open_)
    open();
  Window *blocked = owner_;
  if (blocked)
    blocked->blocked_++;
  modal_running_ = true;
  modal_result_ = IDCANCEL;
  while (modal_running_ && open_ && !App::quitting())
    App::processEvents(0.25);
  modal_running_ = false;
  close();
  if (blocked) {
    // the owner may have been deleted meanwhile
    auto &ws = app().windows;
    if (std::find(ws.begin(), ws.end(), blocked) != ws.end()) {
      blocked->blocked_--;
      blocked->activate();
    }
  }
  return modal_result_;
}

void Window::endModal(int result) {
  modal_result_ = result;
  modal_running_ = false;
}

void Window::requestClose() {
  if (blocked_)
    return;
  if (onCloseRequest) {
    if (onCloseRequest())
      close();
    return;
  }
  if (modal_running_)
    endModal(IDCANCEL);
  else
    close();
}

Point Window::screenPos() const {
  if (native_ && native_->glfw) {
    int x, y;
    glfwGetWindowPos(native_->glfw, &x, &y);
    return {x, y};
  }
  return {};
}

void Window::setScreenPos(Point p) {
  if (native_ && native_->glfw)
    glfwSetWindowPos(native_->glfw, p.x, p.y);
}

void Window::activate() {
  if (native_ && native_->glfw)
    glfwFocusWindow(native_->glfw);
}

void Window::setFocusWidget(Widget *w) {
  if (w == this)
    w = nullptr;
  if (w == focus_)
    return;
  Widget *old = focus_;
  focus_ = w;
  if (old)
    old->focusOut();
  if (focus_ == w && w)
    w->focusIn();
  invalidate();
}

void Window::focusNext(bool backwards) {
  std::vector<Widget *> stops;
  // inside a popup only its own tab stops
  collectTabStops(popups_.empty() ? this : popups_.back().widget, stops);
  if (stops.empty())
    return;
  auto it = std::find(stops.begin(), stops.end(), focus_);
  size_t i;
  if (it == stops.end())
    i = backwards ? stops.size() - 1 : 0;
  else {
    const size_t cur = (size_t)(it - stops.begin());
    i = backwards ? (cur + stops.size() - 1) % stops.size() : (cur + 1) % stops.size();
  }
  setFocusWidget(stops[i]);
}

bool Window::dialogKey(const KeyEvent &e) {
  if (e.key == VK_RETURN) {
    if (Widget *b = default_button_; b && b->isVisible() && b->isEnabled()) {
      b->activateMnemonic();
      return true;
    }
    return false;
  }
  if (e.key == VK_ESCAPE) {
    requestClose();
    return true;
  }
  return false;
}

void Window::openPopup(Widget *popup, std::function<void()> on_closed, Widget *anchor, bool delete_on_close) {
  for (const Popup &p : popups_)
    if (p.widget == popup)
      return;
  if (popup->parent() != this)
    popup->setParent(this);
  popup->raise();
  popup->show();
  popups_.push_back({popup, std::move(on_closed), anchor, delete_on_close});
  invalidate();
}

bool Window::isPopup(const Widget *w) const {
  return std::any_of(popups_.begin(), popups_.end(), [&](const Popup &p) { return p.widget == w; });
}

void Window::emptyTrash() {
  std::vector<Widget *> t;
  t.swap(trash_);
  for (Widget *w : t)
    delete w;
}

void Window::closePopup(Widget *popup) {
  // closes the popup and the ones opened after it
  auto it = std::find_if(popups_.begin(), popups_.end(), [&](const Popup &p) { return p.widget == popup; });
  if (it == popups_.end())
    return;
  std::vector<Popup> closing(it, popups_.end());
  popups_.erase(it, popups_.end());
  for (auto c = closing.rbegin(); c != closing.rend(); ++c) {
    if (capture_ && isAncestor(c->widget, capture_))
      releaseCapture();
    if (focus_ && isAncestor(c->widget, focus_))
      focus_ = nullptr;
    c->widget->hide();
    if (c->on_closed)
      c->on_closed();
    if (c->delete_on_close)
      trash_.push_back(c->widget);
  }
  if (!trash_.empty())
    App::post([w = this] {
      auto &ws = app().windows;
      if (std::find(ws.begin(), ws.end(), w) != ws.end())
        w->emptyTrash();
    });
  invalidate();
}

void Window::closeAllPopups() {
  if (!popups_.empty())
    closePopup(popups_.front().widget);
}

void Window::releaseCapture() {
  Widget *c = capture_;
  capture_ = nullptr;
  if (c && (left_down_ || right_down_))
    c->captureLost();
  left_down_ = right_down_ = false;
}

void Window::invalidate() { dirty_ = true; }

const Image &Window::render() {
  const int top = nonClientTop();
  if (framebuffer_.size() != Size(width(), height() + top))
    framebuffer_ = Image(width(), height() + top, sysColor(COLOR_BTNFACE));
  Canvas c(framebuffer_);
  c.translate(0, top);
  // the client area, as paintTree; the menu bar and the popups are not clipped to it
  if (isVisibleFlag()) {
    const Canvas::State s = c.save();
    c.clip(rect());
    paint(c);
    for (Widget *child : children()) {
      if (!child->isVisibleFlag() || child == menu_bar_ || isPopup(child))
        continue;
      const Canvas::State cs = c.save();
      c.translate(child->geometry().left, child->geometry().top);
      child->paintTree(c);
      c.restore(cs);
    }
    paintOverlay(c);
    c.restore(s);
  }
  auto paintOver = [&](Widget *w) {
    if (!w->isVisibleFlag())
      return;
    const Canvas::State s = c.save();
    c.translate(w->geometry().left, w->geometry().top);
    w->paintTree(c);
    c.restore(s);
  };
  if (menu_bar_)
    paintOver(menu_bar_);
  for (const Popup &p : popups_)
    paintOver(p.widget);
  if (tip_shown_)
    paintToolTip(c);
  dirty_ = false;
  return framebuffer_;
}

void Window::paint(Canvas &c) {
  if (themed())
    themeMarble(c, rect());
  else
    c.fill(rect(), sysColor(COLOR_BTNFACE));
}

void Window::widgetGone(Widget *w, bool destroyed) {
  if (focus_ && isAncestor(w, focus_)) {
    Widget *old = focus_;
    focus_ = nullptr;
    if (!destroyed && old != w)
      old->focusOut();
    else if (!destroyed)
      w->focusOut();
  }
  if (capture_ && isAncestor(w, capture_))
    capture_ = nullptr, left_down_ = right_down_ = false;
  if (hover_ && isAncestor(w, hover_)) {
    hover_ = nullptr;
    hideToolTip();
  }
  if (default_button_ && destroyed && isAncestor(w, default_button_))
    default_button_ = nullptr;
  if (destroyed) {
    auto it = std::find_if(popups_.begin(), popups_.end(), [&](const Popup &p) { return isAncestor(w, p.widget); });
    if (it != popups_.end())
      popups_.erase(it, popups_.end());
  }
}

Widget *Window::widgetAt(Point p) {
  auto inside = [&](Widget *w) -> Widget * {
    if (!w->isVisibleFlag() || !w->geometry().contains(p))
      return nullptr;
    Widget *hit = w->childAt(p - w->geometry().topLeft());
    return hit ? hit : w;
  };
  for (auto it = popups_.rbegin(); it != popups_.rend(); ++it)
    if (Widget *hit = inside(it->widget))
      return hit;
  if (menu_bar_)
    if (Widget *hit = inside(menu_bar_))
      return hit;
  return childAt(p);
}

Widget *Window::hitTest(Point p, Point *local) {
  Widget *w = widgetAt(p);
  if (!w)
    return nullptr;
  // a disabled control passes the mouse to its parent
  while (w != this && !w->isEnabledFlag())
    w = w->parent();
  for (Widget *a = w->parent(); a && a != this; a = a->parent())
    if (!a->isEnabledFlag())
      w = a->parent();
  if (local)
    *local = w->mapFromWindow(p);
  return w;
}

void Window::updateToolTip() {
  Point at = {mouse_pos_.x, mouse_pos_.y + 20};
  std::string text;
  if (hover_ && !blocked_ && !capture_ && popups_.empty()) {
    const Point origin = hover_->mapToWindow({0, 0});
    Point own = {at.x - origin.x, at.y - origin.y};
    text = hover_->toolTip(hover_->mapFromWindow(mouse_pos_), &own);
    at = {own.x + origin.x, own.y + origin.y};
  }
  if (text == tip_)
    return;
  hideToolTip();
  if (text.empty())
    return;
  tip_ = text;
  tip_pos_ = at;
  tip_font_ = hover_->toolTipFont();
  // TTDT_INITIAL and TTDT_AUTOPOP: the double click time, and ten times as long
  tip_timer_ = App::startTimer(App::doubleClickTime(), [this] {
    tip_shown_ = true;
    tip_timer_ = App::startTimer(10 * App::doubleClickTime(), [this] {
      tip_timer_ = 0;
      tip_shown_ = false;
      invalidate();
    }, false);
    invalidate();
  }, false);
}

void Window::hideToolTip() {
  if (tip_timer_)
    App::stopTimer(tip_timer_);
  tip_timer_ = 0;
  if (tip_shown_)
    invalidate();
  tip_shown_ = false;
  tip_.clear();
}

void Window::paintToolTip(Canvas &c) {
  if (!tip_font_)
    return;
  const Size size{tip_font_->textWidth(tip_) + 6, tip_font_->height() + 2};
  const Rect r = Rect::xywh(std::max(0, std::min(tip_pos_.x, width() - size.w)), std::min(tip_pos_.y, height() - size.h), size.w, size.h);
  if (themed())
    themeMarble(c, r);
  else
    c.fill(r, sysColor(COLOR_INFOBK));
  c.frame(r, sysColor(COLOR_INFOTEXT));
  c.text(*tip_font_, r.left + 3, r.top + 1, tip_, sysColor(COLOR_INFOTEXT));
}

void Window::updateHover(Point p) {
  Widget *h = capture_ ? (capture_->rect().contains(capture_->mapFromWindow(p)) ? capture_ : nullptr) : hitTest(p, nullptr);
  if (h == hover_)
    return;
  Widget *old = hover_;
  hover_ = h;
  if (old)
    old->mouseLeave();
  if (hover_ == h && h)
    h->mouseEnter();
}

void Window::updateCursor(Point p) {
  if (!native_ || !native_->glfw)
    return;
  Widget *w = capture_ ? capture_ : hitTest(p, nullptr);
  Cursor c = w ? w->cursor() : Cursor::Arrow;
  if (c == Cursor::Custom)
    c = Cursor::Arrow;
  glfwSetCursor(native_->glfw, app().cursors[(int)c]);
}

void Window::injectMouseMove(Point p) {
  if (p == mouse_pos_)
    return;
  mouse_pos_ = p;
  if (blocked_)
    return;
  updateHover(p);
  updateCursor(p);
  updateToolTip();
  Widget *target = capture_ ? capture_ : hitTest(p, nullptr);
  if (!target)
    return;
  MouseEvent e;
  e.pos = target->mapFromWindow(p);
  e.button = MouseButton::Left;
  e.left_down = left_down_;
  e.right_down = right_down_;
  target->mouseMove(e);
}

void Window::injectMouseLeave() {
  hideToolTip();
  mouse_pos_ = {-1, -1};
  if (hover_ && !capture_) {
    Widget *old = hover_;
    hover_ = nullptr;
    old->mouseLeave();
  }
}

void Window::injectMouseButton(Point p, MouseButton b, bool down, unsigned mods) {
  if (blocked_) {
    // the modal window comes to the front instead
    for (Window *w : app().windows)
      if (w->owner_ == this && w->modal_running_)
        w->activate();
    return;
  }
  mouse_pos_ = p;
  hideToolTip();
  if (down) {
    if (menu_bar_)
      menu_bar_->windowPressed();
    // a press outside the popups closes them, and is not passed on (unless it is on the anchor
    // of the last popup, which handles it)
    if (!popups_.empty()) {
      Widget *hit = widgetAt(p);
      Widget *popup = nullptr;
      for (const Popup &pp : popups_)
        if (hit && isAncestor(pp.widget, hit))
          popup = pp.widget;
      if (!popup && !(hit && popups_.back().anchor && isAncestor(popups_.back().anchor, hit))) {
        closeAllPopups();
        return;
      }
    }
    Widget *target = capture_ ? capture_ : hitTest(p, nullptr);
    if (!target)
      return;
    if (target->focusable() && b == MouseButton::Left)
      setFocusWidget(target);
    if (b == MouseButton::Left)
      left_down_ = true;
    else if (b == MouseButton::Right)
      right_down_ = true;
    capture_ = target;
    MouseEvent e;
    e.pos = target->mapFromWindow(p);
    e.button = b;
    e.mods = mods;
    e.left_down = left_down_;
    e.right_down = right_down_;
    const double now = App::time();
    const bool dbl = b == last_click_button_ && last_click_time_ >= 0 && (now - last_click_time_) * 1000 <= App::doubleClickTime() &&
                     abs(p.x - last_click_pos_.x) <= App::doubleClickDistance() / 2 && abs(p.y - last_click_pos_.y) <= App::doubleClickDistance() / 2;
    if (dbl) {
      last_click_time_ = -1;
      target->mouseDoubleClick(e);
    } else {
      last_click_time_ = now;
      last_click_pos_ = p;
      last_click_button_ = b;
      target->mouseDown(e);
    }
  } else {
    Widget *target = capture_ ? capture_ : hitTest(p, nullptr);
    if (b == MouseButton::Left)
      left_down_ = false;
    else if (b == MouseButton::Right)
      right_down_ = false;
    if (!left_down_ && !right_down_)
      capture_ = nullptr;
    if (target) {
      MouseEvent e;
      e.pos = target->mapFromWindow(p);
      e.button = b;
      e.mods = mods;
      target->mouseUp(e);
    }
    updateHover(p);
  }
}

void Window::injectWheel(Point p, int delta) {
  if (blocked_ || !delta)
    return;
  hideToolTip();
  // the focus widget gets the wheel, like Windows before 10; else the widget below the mouse
  Widget *target = focus_ ? focus_ : hitTest(p, nullptr);
  if (!popups_.empty())
    target = hitTest(p, nullptr);
  for (; target; target = target->parent()) {
    target->mouseWheel(target->mapFromWindow(p), delta);
    break;
  }
}

void Window::injectKey(const KeyEvent &e, bool down) {
  if (blocked_)
    return;
  hideToolTip();
  if (menu_bar_ && menu_bar_->isVisibleFlag() && menu_bar_->handleKey(e, down))
    return;
  Widget *target = focus_;
  if (!popups_.empty() && !(target && isAncestor(popups_.back().widget, target)))
    target = popups_.back().widget;
  if (!target)
    target = this;
  if (!down) {
    for (Widget *w = target; w; w = w->parent())
      if (w->keyUp(e))
        return;
    return;
  }
  if (!focus_cues_ && (e.key == VK_TAB || e.key == VK_MENU || (e.key >= VK_LEFT && e.key <= VK_DOWN))) {
    focus_cues_ = true;
    invalidate();
  }
  if (e.key == VK_F1 && popups_.empty() && onHelp && onHelp())
    return;
  const unsigned wanted = target->wantedKeys();
  // the dialog manager first (IsDialogMessage)
  if (popups_.empty()) {
    if (e.key == VK_TAB && !(wanted & WANT_TAB) && !(e.mods & (MOD_CONTROL | MOD_ALT))) {
      focusNext(e.mods & MOD_SHIFT);
      return;
    }
    if ((e.key == VK_RETURN && !(wanted & WANT_RETURN)) || (e.key == VK_ESCAPE && !(wanted & WANT_ESCAPE))) {
      if (dialogKey(e))
        return;
    }
  }
  for (Widget *w = target; w; w = w->parent())
    if (w->keyDown(e))
      return;
  if (!popups_.empty() && e.key == VK_ESCAPE) {
    closePopup(popups_.back().widget);
    return;
  }
  // Alt+letter: mnemonics (chars without Alt come through injectChar)
  if ((e.mods & MOD_ALT) && !(e.mods & MOD_CONTROL) && ((e.key >= 'A' && e.key <= 'Z') || (e.key >= '0' && e.key <= '9'))) {
    std::vector<Widget *> all;
    collectWidgets(popups_.empty() ? (Widget *)this : popups_.back().widget, all);
    const uint32_t ch = lowerCase((uint32_t)e.key);
    auto start = std::find(all.begin(), all.end(), focus_);
    const size_t n = all.size(), first = start == all.end() ? 0 : (size_t)(start - all.begin()) + 1;
    for (size_t k = 0; k < n; k++) {
      Widget *w = all[(first + k) % n];
      if (w->mnemonic() == ch) {
        w->activateMnemonic();
        return;
      }
    }
  }
}

void Window::injectChar(uint32_t cp) {
  if (blocked_)
    return;
  if (menu_bar_ && menu_bar_->menuChar(cp))
    return;
  Widget *target = focus_;
  if (!popups_.empty() && !(target && isAncestor(popups_.back().widget, target)))
    target = popups_.back().widget;
  if (!target)
    target = this;
  for (Widget *w = target; w; w = w->parent())
    if (w->charInput(cp))
      return;
  // a plain key is a mnemonic when the focus control takes no characters (buttons, lists)
  if (target->wantedKeys() & WANT_CHARS)
    return;
  std::vector<Widget *> all;
  collectWidgets(popups_.empty() ? (Widget *)this : popups_.back().widget, all);
  const uint32_t ch = lowerCase(cp);
  auto start = std::find(all.begin(), all.end(), focus_);
  const size_t n = all.size(), first = start == all.end() ? 0 : (size_t)(start - all.begin()) + 1;
  for (size_t k = 0; k < n; k++) {
    Widget *w = all[(first + k) % n];
    if (w->mnemonic() == ch) {
      w->activateMnemonic();
      return;
    }
  }
}

void Window::injectFocus(bool active) {
  if (active_ == active)
    return;
  active_ = active;
  if (!active) {
    closeAllPopups();
    releaseCapture();
    if (menu_bar_)
      menu_bar_->cancelMode();
  } else if (blocked_) {
    for (Window *w : app().windows)
      if (w->owner_ == this && w->modal_running_)
        w->activate();
  }
  invalidate();
  if (onActivationChanged)
    onActivationChanged(active);
}

void Window::injectFilesDropped(Point p, const std::vector<std::string> &paths) {
  if (blocked_)
    return;
  for (Widget *w = hitTest(p, nullptr); w; w = w->parent())
    if (w->filesDropped(w->mapFromWindow(p), paths))
      return;
}

// App --------------------------------------------------------------------------------------------

bool App::init(bool offscreen) {
  AppState &a = app();
  if (a.initialized)
    return true;
  a.offscreen = offscreen;
  if (!offscreen) {
    glfwSetErrorCallback([](int code, const char *text) { fprintf(stderr, "ui: GLFW error %d: %s\n", code, text); });
    if (!glfwInit())
      return false;
    a.cursors[(int)Cursor::Arrow] = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
    a.cursors[(int)Cursor::IBeam] = glfwCreateStandardCursor(GLFW_IBEAM_CURSOR);
    a.cursors[(int)Cursor::Hand] = glfwCreateStandardCursor(GLFW_HAND_CURSOR);
    a.cursors[(int)Cursor::Cross] = glfwCreateStandardCursor(GLFW_CROSSHAIR_CURSOR);
    a.cursors[(int)Cursor::SizeWE] = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR);
    a.cursors[(int)Cursor::SizeNS] = glfwCreateStandardCursor(GLFW_VRESIZE_CURSOR);
#ifdef GLFW_NOT_ALLOWED_CURSOR
    a.cursors[(int)Cursor::No] = glfwCreateStandardCursor(GLFW_NOT_ALLOWED_CURSOR);
#endif
    a.cursors[(int)Cursor::Wait] = a.cursors[(int)Cursor::Arrow];
  }
  a.initialized = true;
  return true;
}

void App::shutdown() {
  AppState &a = app();
  if (!a.initialized)
    return;
  for (Window *w : std::vector<Window *>(a.windows))
    w->close();
  a.timers.clear();
  if (!a.offscreen)
    glfwTerminate();
  a.initialized = false;
}

bool App::offscreen() { return app().offscreen; }

void App::run() {
  AppState &a = app();
  for (;;) {
    bool any_open = false;
    for (Window *w : a.windows)
      any_open |= w->isOpen();
    if (a.quit || !any_open)
      break;
    processEvents(1.0);
  }
}

void App::quit() {
  app().quit = true;
  if (!app().offscreen)
    glfwPostEmptyEvent();
}

bool App::quitting() { return app().quit; }

void App::processEvents(double timeout) {
  AppState &a = app();
  // posted calls
  std::vector<std::function<void()>> posted;
  {
    std::lock_guard<std::mutex> lock(a.post_mutex);
    posted.swap(a.posted);
  }
  for (auto &fn : posted)
    fn();
  // due timers (a callback may start or stop timers)
  const double now = time();
  std::vector<int> due;
  for (auto &[id, t] : a.timers)
    if (t.due <= now)
      due.push_back(id);
  for (int id : due) {
    auto it = a.timers.find(id);
    if (it == a.timers.end())
      continue;
    std::function<void()> fn = it->second.fn;
    if (it->second.repeat)
      it->second.due = std::max(it->second.due + it->second.ms / 1000.0, now);
    else
      a.timers.erase(it);
    fn();
  }
  // repaints
  if (!a.offscreen)
    for (Window *w : std::vector<Window *>(a.windows))
      if (w->isOpen() && w->needsPaint())
        present(w);
  // wait for input until the next timer
  double wait = timeout;
  for (auto &[id, t] : a.timers)
    wait = std::min(wait, std::max(0.0, t.due - time()));
  {
    std::lock_guard<std::mutex> lock(a.post_mutex);
    if (!a.posted.empty())
      wait = 0;
  }
  if (a.offscreen) {
    if (wait > 0 && timeout > 0)
      std::this_thread::sleep_for(std::chrono::duration<double>(std::min(wait, 0.05)));
    return;
  }
  if (wait > 0)
    glfwWaitEventsTimeout(wait);
  else
    glfwPollEvents();
  for (Window *w : std::vector<Window *>(a.windows))
    if (w->isOpen() && w->needsPaint())
      present(w);
}

double App::time() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - app().start).count(); }

int App::startTimer(int ms, std::function<void()> fn, bool repeat) {
  AppState &a = app();
  const int id = a.next_timer++;
  a.timers[id] = Timer{time() + ms / 1000.0, std::max(1, ms), repeat, std::move(fn)};
  return id;
}

void App::stopTimer(int id) { app().timers.erase(id); }

void App::post(std::function<void()> fn) {
  AppState &a = app();
  {
    std::lock_guard<std::mutex> lock(a.post_mutex);
    a.posted.push_back(std::move(fn));
  }
  if (!a.offscreen && a.initialized)
    glfwPostEmptyEvent();
}

std::string App::clipboard() {
  if (app().offscreen)
    return app().clipboard;
  const char *s = glfwGetClipboardString(nullptr);
  return s ? s : "";
}

void App::setClipboard(const std::string &text) {
  if (app().offscreen)
    app().clipboard = text;
  else
    glfwSetClipboardString(nullptr, text.c_str());
}

void App::openUrl(const std::string &url) {
#ifdef _WIN32
  const int n = MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, w.data(), n);
  ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
#ifdef __APPLE__
  const char *opener = "open";
#else
  const char *opener = "xdg-open";
#endif
  std::string arg = url;
  char *argv[] = {const_cast<char *>(opener), arg.data(), nullptr};
  pid_t pid;
  if (posix_spawnp(&pid, opener, nullptr, nullptr, argv, environ) == 0)
    std::thread([pid] { waitpid(pid, nullptr, 0); }).detach();
  else
    fprintf(stderr, "ui: cannot run %s\n", opener);
#endif
}

#ifdef _WIN32
namespace {
std::wstring widen(const std::string &s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
  return w;
}

// One argument of a command line as the C runtime splits it (backslashes before quotes doubled)
std::wstring quoteArgument(const std::wstring &a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos)
    return a;
  std::wstring q = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : a) {
    if (c == L'\\') {
      backslashes++;
      continue;
    }
    q.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
    backslashes = 0;
    q += c;
  }
  q.append(backslashes * 2, L'\\');
  return q + L"\"";
}
} // namespace
#endif

bool App::startProcess(const std::string &program, const std::vector<std::string> &args, const std::string &cwd,
                       std::function<void(int)> finished) {
#ifdef _WIN32
  std::wstring cmd = quoteArgument(widen(program));
  for (const std::string &a : args)
    cmd += L" " + quoteArgument(widen(a));
  const std::wstring wprogram = widen(program), wcwd = widen(cwd);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(wprogram.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, cwd.empty() ? nullptr : wcwd.c_str(), &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  std::thread([h = pi.hProcess, finished] {
    WaitForSingleObject(h, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(h, &code);
    CloseHandle(h);
    App::post([finished, code] {
      if (finished)
        finished((int)code);
    });
  }).detach();
  return true;
#else
  if (access(program.c_str(), X_OK) != 0)
    return false;
  // everything the child needs is prepared before fork: it only changes the directory and execs
  std::vector<std::string> store{program};
  store.insert(store.end(), args.begin(), args.end());
  std::vector<char *> argv;
  for (std::string &s : store)
    argv.push_back(s.data());
  argv.push_back(nullptr);
  const long max_fd = std::min(sysconf(_SC_OPEN_MAX), 65536L);
  const pid_t pid = fork();
  if (pid < 0)
    return false;
  if (pid == 0) {
    // the game gets none of the launcher's descriptors (display connection, network sockets)
#ifdef SYS_close_range
    if (syscall(SYS_close_range, 3u, ~0u, 0u) != 0)
#endif
      for (long fd = 3; fd < max_fd; ++fd)
        close((int)fd);
    if (!cwd.empty() && chdir(cwd.c_str()) != 0)
      _exit(127);
    execv(program.c_str(), argv.data());
    _exit(127);
  }
  std::thread([pid, finished] {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    App::post([finished, code] {
      if (finished)
        finished(code);
    });
  }).detach();
  return true;
#endif
}

std::vector<Window *> &App::windows() { return app().windows; }

Window *App::activeWindow() {
  for (Window *w : app().windows)
    if (w->isOpen() && w->isActive())
      return w;
  return nullptr;
}

} // namespace ui
