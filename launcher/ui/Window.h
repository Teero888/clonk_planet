/* Top-level windows and the application loop. A window is the root widget of a native window
   (GLFW, decorated by the system) or, for tests, of an image only. Its content is drawn into a
   32-bit image which is presented with OpenGL. Popups (menus, drop-down lists, tooltips) are
   widgets in the window's popup layer, on top of everything. */

#pragma once

#include "Image.h"
#include "Widget.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ui {

class MenuBar;

class Window : public Widget {
public:
  // A window with a client area of the given size. owner: the window it belongs to (stays on top
  // of it, disabled while it runs modal).
  Window(Size client, const std::string &title, Window *owner = nullptr);
  ~Window() override;

  const std::string &title() const { return title_; }
  void setTitle(const std::string &title);
  void setIcon(const Image &icon);
  // The icon of the windows without their own
  static void setDefaultIcon(const Image &icon);
  Window *owner() const { return owner_; }
  // A sizing frame; the client area cannot get smaller than the minimum (WM_GETMINMAXINFO)
  void setResizable(bool on);
  bool resizable() const { return resizable_; }
  // No title bar and frame (before opening)
  void setBorderless(bool on) { borderless_ = on; }
  void setMinimumClientSize(Size s);
  void setClientSize(Size s);
  // The window system changed the size. Must not ask for that size again: while the user drags the
  // frame the report is already old, and the window would jump back and forth.
  void nativeResized(Size s);

  // Opens the native window (centered on the owner, or at pos)
  void open();
  void open(Point screen_pos);
  // Hides and closes the native window; the object stays
  void close();
  bool isOpen() const { return open_; }
  // Hides the open window without closing it (while the game runs), or shows it again
  void setHidden(bool hidden);
  bool isHidden() const { return hidden_; }
  // Runs until endModal: the owner is disabled meanwhile. Opens the window if needed.
  int exec();
  void endModal(int result);
  bool inModalLoop() const { return modal_running_; }
  // The close button: closes unless this returns false (default: endModal(IDCANCEL) if modal)
  std::function<bool()> onCloseRequest;
  std::function<void()> onClosed;
  // WM_ACTIVATEAPP: the window got or lost the focus
  std::function<void(bool active)> onActivationChanged;
  // Disabled by a modal window of this one
  bool isBlocked() const { return blocked_ > 0; }
  void requestClose();

  Point screenPos() const;
  void setScreenPos(Point p);
  void activate();
  bool isActive() const { return active_; }

  // Focus
  Widget *focusWidget() const { return focus_; }
  void setFocusWidget(Widget *w);
  // Tab order: the tab stops in tree order
  void focusNext(bool backwards);
  // The default push button (Enter), as DM_SETDEFID
  void setDefaultButton(Widget *w) { default_button_ = w; }
  Widget *defaultButton() const { return default_button_; }
  // Enter and Escape not used by the focus widget: by default clicks the default button / closes
  virtual bool dialogKey(const KeyEvent &e);
  // The focus rectangles of buttons (WM_CHANGEUISTATE): a window may hide them until the keyboard
  // is used
  bool focusCues() const { return focus_cues_; }
  void hideFocusCues() { focus_cues_ = false; }
  // F1 (WM_HELP)
  std::function<bool()> onHelp;

  // The menu bar above the client area (Win32: in the non-client area). The window owns it.
  void setMenuBar(MenuBar *bar);
  MenuBar *menuBar() const { return menu_bar_; }
  // Height of the native window above the client area
  int nonClientTop() const;

  // Popups: a widget on top of the window that closes when the mouse is pressed outside it (and
  // outside anchor, which gets such presses). It may reach out of the client area, over the menu
  // bar. delete_on_close: deleted after closing (soon after on_closed).
  void openPopup(Widget *popup, std::function<void()> on_closed = nullptr, Widget *anchor = nullptr, bool delete_on_close = false);
  void closePopup(Widget *popup);
  void closeAllPopups();
  bool hasPopup() const { return !popups_.empty(); }
  Widget *topPopup() const { return popups_.empty() ? nullptr : popups_.back().widget; }

  // The last mouse position ({-1, -1}: outside) and the widget there
  Point mousePos() const { return mouse_pos_; }
  Widget *widgetUnderMouse() { return mouse_pos_ == Point(-1, -1) ? nullptr : widgetAt(mouse_pos_); }

  // Mouse capture (SetCapture): all mouse input goes to w until released
  void setCapture(Widget *w) { capture_ = w; }
  void releaseCapture();
  Widget *captureWidget() const { return capture_; }

  // Repaint request (merged until the next present)
  void invalidate();
  bool needsPaint() const { return dirty_; }
  // Paints the whole window into the framebuffer
  const Image &render();
  const Image &framebuffer() const { return framebuffer_; }

  // Input entry points (from the native window, or a test). Positions in client pixels (negative
  // y: the menu bar).
  void injectMouseMove(Point p);
  void injectMouseButton(Point p, MouseButton b, bool down, unsigned mods);
  void injectWheel(Point p, int delta);
  void injectKey(const KeyEvent &e, bool down);
  void injectChar(uint32_t cp);
  void injectFocus(bool active);
  void injectFilesDropped(Point p, const std::vector<std::string> &paths);
  void injectMouseLeave();

  // A widget is deleted (destroyed), hidden, disabled or moved: drops focus, capture and hover
  // in it. No virtual calls on a destroyed widget.
  void widgetGone(Widget *w, bool destroyed);

  struct Native;
  Native *native() const { return native_.get(); }

  void paint(Canvas &c) override;

private:
  friend class App;
  Widget *hitTest(Point p, Point *local);
  // The topmost widget at a client point: the popups, the menu bar, then the client area
  Widget *widgetAt(Point p);
  bool isPopup(const Widget *w) const;
  void emptyTrash();
  void updateHover(Point p);
  // the tool tip of the widget below the mouse: shown after the mouse rested on it
  void updateToolTip();
  void hideToolTip();
  void paintToolTip(Canvas &c);
  void updateCursor(Point p);

  std::string title_;
  Window *owner_ = nullptr;
  bool resizable_ = false, borderless_ = false, focus_cues_ = true, open_ = false, active_ = false, hidden_ = false;
  Size min_size_;
  bool modal_running_ = false;
  int modal_result_ = 0;
  int blocked_ = 0; // a modal window of this one is open
  bool dirty_ = true;
  Image framebuffer_;
  Widget *focus_ = nullptr, *default_button_ = nullptr, *capture_ = nullptr, *hover_ = nullptr;
  struct Popup {
    Widget *widget;
    std::function<void()> on_closed;
    Widget *anchor;
    bool delete_on_close;
  };
  std::vector<Popup> popups_;
  std::vector<Widget *> trash_; // closed popups to delete
  MenuBar *menu_bar_ = nullptr;
  // double clicks
  double last_click_time_ = -1;
  Point last_click_pos_;
  MouseButton last_click_button_ = MouseButton::Left;
  std::string tip_;
  Point tip_pos_;
  std::shared_ptr<Font> tip_font_;
  bool tip_shown_ = false;
  int tip_timer_ = 0;
  bool left_down_ = false, right_down_ = false;
  Point mouse_pos_{-1, -1};
  Image icon_;
  std::unique_ptr<Native> native_;
};

// Dialog result ids
enum { IDOK = 1, IDCANCEL = 2, IDABORT = 3, IDRETRY = 4, IDIGNORE = 5, IDYES = 6, IDNO = 7 };

class App {
public:
  // offscreen: no native windows (tests render with Window::render)
  static bool init(bool offscreen = false);
  static void shutdown();
  static bool offscreen();

  // Runs until quit() or the last window is closed
  static void run();
  static void quit();
  static bool quitting();
  // Handles pending events, timers and repaints; waits up to timeout seconds for an event
  static void processEvents(double timeout = 0);

  // Seconds since start
  static double time();
  // Timers on the main thread. Returns an id for stopTimer.
  static int startTimer(int ms, std::function<void()> fn, bool repeat = true);
  static void stopTimer(int id);
  // Runs fn on the main thread after the current event (thread safe)
  static void post(std::function<void()> fn);

  static std::string clipboard();
  static void setClipboard(const std::string &text);
  // Default browser / file manager
  static void openUrl(const std::string &url);
  // Runs a program (not through a shell) in the directory cwd. finished gets its exit code (-1
  // if it ended abnormally) on the main thread. False if it cannot be started.
  static bool startProcess(const std::string &program, const std::vector<std::string> &args, const std::string &cwd,
                           std::function<void(int exit_code)> finished);

  // System metrics: double click time (ms) and distance
  static int doubleClickTime() { return 500; }
  static int doubleClickDistance() { return 4; }

  static std::vector<Window *> &windows();
  static Window *activeWindow();
};

} // namespace ui
