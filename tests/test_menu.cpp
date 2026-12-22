// Menus of the launcher's toolkit, offscreen: the menu bar above the client area, opening and
// switching popups with the mouse, choosing items, the keyboard's menu mode (F10, Alt, arrows,
// Enter, Escape), context menus (PopupMenu::track) and the deletion of closed popups.
#include "Canvas.h"
#include "Color.h"
#include "Font.h"
#include "Menu.h"
#include "Window.h"

#include <cstdio>
#include <vector>

using namespace ui;

static int failures = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                            \
            ++failures;                                                                            \
        }                                                                                          \
    } while (0)

namespace {

// A client widget that counts the presses it gets
struct Target : Widget {
    explicit Target(Widget *parent) : Widget(parent) {}
    int presses = 0;
    void mouseDown(const MouseEvent &) override { presses++; }
};

KeyEvent key(int vk) {
    KeyEvent e;
    e.key = vk;
    return e;
}

void press(Window &w, int vk) {
    w.injectKey(key(vk), true);
    w.injectKey(key(vk), false);
}

void click(Window &w, Point p) {
    w.injectMouseMove(p);
    w.injectMouseButton(p, MouseButton::Left, true, 0);
    w.injectMouseButton(p, MouseButton::Left, false, 0);
}

Point center(const Rect &r) { return {(r.left + r.right) / 2, (r.top + r.bottom) / 2}; }

// The center of a popup item in client coordinates
Point itemPoint(PopupMenu *m, int index) { return m->mapToWindow(center(m->itemRect(index))); }

MenuItem item(const char *text, int id, bool grayed = false) {
    MenuItem it;
    it.text = text;
    it.id = id;
    it.grayed = grayed;
    return it;
}

MenuItem separator() {
    MenuItem it;
    it.separator = true;
    return it;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::printf("usage: test_menu tahoma.ttf\n");
        return 2;
    }
    App::init(true);
    auto font = Font::load(argv[1], -11);
    CHECK(font != nullptr);
    if (!font)
        return 1;

    Window w({300, 200}, "menu test");
    auto *target = new Target(&w);
    target->setGeometry({0, 0, 300, 200});
    MenuItem file, edit;
    file.text = "File";
    file.items = {item("Alpha", 1), item("Beta", 2, true), separator(), item("Gamma", 3)};
    edit.text = "Edit";
    edit.items = {item("Xray", 10)};
    auto *bar = new MenuBar({file, edit}, font);
    std::vector<int> commands;
    bar->onCommand = [&](int id) { commands.push_back(id); };
    w.setMenuBar(bar);
    w.open();
    const size_t children = w.children().size();

    // the bar is above the client area, which keeps its size
    CHECK(w.nonClientTop() == MenuBar::HEIGHT);
    CHECK(w.width() == 300 && w.height() == 200);
    const Image &img = w.render();
    CHECK(img.width() == 300 && img.height() == 220);
    CHECK(img.pixel(150, 5) == sysColor(COLOR_MENUBAR));
    CHECK(img.pixel(150, 19) == sysColor(COLOR_3DHILIGHT));

    const Point file_at = bar->mapToWindow(center(bar->itemRect(0)));
    const Point edit_at = bar->mapToWindow(center(bar->itemRect(1)));
    CHECK(file_at.y < 0 && edit_at.y < 0);

    // a click opens the popup below the item, over the bar's bottom line
    click(w, file_at);
    CHECK(bar->openIndex() == 0);
    CHECK(w.hasPopup());
    PopupMenu *popup = bar->openPopup();
    CHECK(popup && popup->pos() == Point(0, -1));
    CHECK(popup && popup->selected() == -1);
    {
        const Image &open = w.render();
        CHECK(open.pixel(10, 19) == sysColor(COLOR_BTNSHADOW)); // the popup's top border
        CHECK(open.pixel(5, 5) == sysColor(COLOR_MENUHILIGHT)); // the open item
    }
    // moving to the other item switches the menu
    w.injectMouseMove(edit_at);
    CHECK(bar->openIndex() == 1);
    w.injectMouseMove(file_at);
    CHECK(bar->openIndex() == 0);
    popup = bar->openPopup();

    // hovering selects, a click chooses and closes
    w.injectMouseMove(itemPoint(popup, 0));
    CHECK(popup->selected() == 0);
    w.injectMouseMove(itemPoint(popup, 2)); // the separator
    CHECK(popup->selected() == -1);
    click(w, itemPoint(popup, 0));
    CHECK(commands == std::vector<int>{1});
    CHECK(!w.hasPopup() && bar->openIndex() == -1);
    // the closed popups go once the event is over
    CHECK(w.children().size() > children);
    App::processEvents(0);
    CHECK(w.children().size() == children);

    // a grayed item stays open without a command; a press outside closes, and goes nowhere
    commands.clear();
    click(w, file_at);
    popup = bar->openPopup();
    click(w, itemPoint(popup, 1));
    CHECK(commands.empty() && w.hasPopup());
    click(w, {200, 150});
    CHECK(!w.hasPopup() && commands.empty());
    CHECK(target->presses == 0);
    click(w, {200, 150});
    CHECK(target->presses == 1);

    // a press on the open item closes the menu
    click(w, file_at);
    CHECK(w.hasPopup());
    click(w, file_at);
    CHECK(!w.hasPopup());

    // pressed on the bar, released on an item: chooses it
    w.injectMouseMove(file_at);
    w.injectMouseButton(file_at, MouseButton::Left, true, 0);
    popup = bar->openPopup();
    CHECK(popup != nullptr);
    if (popup) {
        const Point gamma = itemPoint(popup, 3);
        w.injectMouseMove(gamma);
        w.injectMouseButton(gamma, MouseButton::Left, false, 0);
    }
    CHECK(commands == std::vector<int>{3});
    App::processEvents(0);

    // the keyboard: F10, the arrows and Enter
    commands.clear();
    w.injectMouseMove({200, 150});
    press(w, VK_F10);
    CHECK(bar->keyboardMode() && bar->hotItem() == 0);
    press(w, VK_RIGHT);
    CHECK(bar->hotItem() == 1);
    press(w, VK_RIGHT);
    CHECK(bar->hotItem() == 0);
    press(w, VK_DOWN);
    CHECK(bar->openIndex() == 0 && bar->openPopup() && bar->openPopup()->selected() == 0);
    press(w, VK_DOWN); // Beta (grayed, selectable)
    press(w, VK_DOWN); // over the separator to Gamma
    CHECK(bar->openPopup()->selected() == 3);
    press(w, VK_RIGHT); // the next menu
    CHECK(bar->openIndex() == 1 && bar->openPopup()->selected() == 0);
    press(w, VK_RETURN);
    CHECK(commands == std::vector<int>{10});
    CHECK(!w.hasPopup() && !bar->keyboardMode() && bar->hotItem() == -1);

    // Escape in a popup goes back to the bar, a second one leaves the menu mode
    press(w, VK_F10);
    press(w, VK_RETURN);
    CHECK(bar->openIndex() == 0);
    press(w, VK_ESCAPE);
    CHECK(!w.hasPopup() && bar->keyboardMode() && bar->hotItem() == 0);
    press(w, VK_ESCAPE);
    CHECK(!bar->keyboardMode() && bar->hotItem() == -1);

    // Alt alone enters the menu mode; Alt with another key does not
    press(w, VK_MENU);
    CHECK(bar->keyboardMode() && bar->hotItem() == 0);
    press(w, VK_MENU);
    CHECK(!bar->keyboardMode());
    w.injectKey(key(VK_MENU), true);
    press(w, 'X');
    w.injectKey(key(VK_MENU), false);
    CHECK(!bar->keyboardMode());
    // a click leaves the menu mode
    press(w, VK_F10);
    click(w, {200, 150});
    CHECK(!bar->keyboardMode());

    // a context menu: the chosen command, or 0 when dismissed; flipped to fit the window
    std::vector<int> done;
    PopupMenu::track(&w, {290, 190}, {item("One", 21), item("Two", 22)}, font, [&](int id) { done.push_back(id); });
    CHECK(w.hasPopup());
    auto *menu = dynamic_cast<PopupMenu *>(w.topPopup());
    CHECK(menu != nullptr);
    if (menu) {
        CHECK(menu->pos().x + menu->menuSize().w <= 290 && menu->pos().y + menu->menuSize().h <= 190);
        click(w, itemPoint(menu, 1));
    }
    App::processEvents(0);
    CHECK(done == std::vector<int>{22});
    PopupMenu::track(&w, {10, 10}, {item("One", 21)}, font, [&](int id) { done.push_back(id); });
    press(w, VK_ESCAPE);
    App::processEvents(0);
    CHECK((done == std::vector<int>{22, 0}));
    CHECK(w.children().size() == children);

    // the window owns the bar
    w.setMenuBar(nullptr);
    CHECK(w.nonClientTop() == 0 && w.render().height() == 200);

    if (failures)
        std::printf("%d check(s) failed\n", failures);
    else
        std::printf("all menu checks passed\n");
    App::shutdown();
    return failures ? 1 : 0;
}
