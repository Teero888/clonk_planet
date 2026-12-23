// Controls of the launcher's toolkit, offscreen: the up-down control (buddy alignment, range,
// stepping by mouse and arrow keys, wrapping, the measured geometry and arrow glyphs), the list
// box, the combo box, the trackbar, the hotkey control and running a program with
// App::startProcess.
#include "Canvas.h"
#include "Color.h"
#include "ComboBox.h"
#include "Edit.h"
#include "Font.h"
#include "HotKey.h"
#include "ListBox.h"
#include "RichEdit.h"
#include "ScrollBar.h"
#include "Trackbar.h"
#include "UpDown.h"
#include "Window.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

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

KeyEvent key(int vk) {
    KeyEvent e;
    e.key = vk;
    return e;
}

void press(Window &w, int vk) {
    w.injectKey(key(vk), true);
    w.injectKey(key(vk), false);
}

Point center(const Rect &r) { return {(r.left + r.right) / 2, (r.top + r.bottom) / 2}; }

void click(Window &w, Point p) {
    w.injectMouseMove(p);
    w.injectMouseButton(p, MouseButton::Left, true, 0);
    w.injectMouseButton(p, MouseButton::Left, false, 0);
}

bool isBlack(const Image &img, int x, int y) { return (img.row(y)[x] & 0xFFFFFF) == 0; }

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::printf("usage: test_controls <font file>\n");
        return 2;
    }
    App::init(true);
    auto font = Font::load(argv[1], -11);
    if (!font) {
        std::printf("cannot load %s\n", argv[1]);
        return 2;
    }
    Control::setDefaultFont(font);
    {
        Window w({200, 120}, "controls test");
        // the network start dialog's rate: edit 41 x 20 with a client edge, up-down aligned right
        auto *edit = new Edit(&w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE);
        edit->setGeometry(Rect::xywh(10, 10, 41, 20));
        edit->setFont(font);
        auto *spin = new UpDown(&w, WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_AUTOBUDDY | UDS_ARROWKEYS);
        spin->setGeometry(Rect::xywh(60, 10, 15, 20));
        spin->autoBuddy();
        CHECK(spin->buddy() == edit);
        // 16 pixel buttons and the 2 pixel edge part over the buddy's right edge
        CHECK(spin->geometry() == Rect(33, 10, 51, 30));
        CHECK(edit->geometry() == Rect(10, 10, 35, 30));
        CHECK(spin->arrowRect(true) == Rect(0, 2, 16, 10));
        CHECK(spin->arrowRect(false) == Rect(0, 10, 16, 18));

        // default range 100..0; then 1..10
        CHECK(spin->lower() == 100 && spin->upper() == 0);
        spin->setRange(1, 10);
        spin->setPos(1);
        CHECK(edit->text() == "1");
        spin->setPos(50);
        CHECK(edit->text() == "10" && spin->pos() == 10);
        spin->setPos(1);
        w.open();

        int scrolls = 0;
        spin->onScroll = [&](int) { scrolls++; };
        click(w, spin->mapToWindow(center(spin->arrowRect(true))));
        CHECK(edit->text() == "2");
        CHECK(edit->hasFocus()); // a click focuses the buddy
        CHECK(scrolls == 1);
        click(w, spin->mapToWindow(center(spin->arrowRect(false))));
        click(w, spin->mapToWindow(center(spin->arrowRect(false))));
        CHECK(edit->text() == "1"); // stays at the lower end
        CHECK(scrolls == 3);

        // arrow keys in the buddy
        press(w, VK_UP);
        press(w, VK_UP);
        CHECK(edit->text() == "3");
        press(w, VK_DOWN);
        CHECK(edit->text() == "2");
        // a typed number is the position the next step starts from
        edit->setText("7");
        press(w, VK_UP);
        CHECK(edit->text() == "8");
        // an invalid number keeps the last position
        edit->setText("70");
        press(w, VK_UP);
        CHECK(edit->text() == "9");

        // UDN_DELTAPOS can prevent a step
        spin->onDeltaPos = [](int, int &) { return true; };
        press(w, VK_UP);
        CHECK(edit->text() == "9");
        spin->onDeltaPos = nullptr;

        // a pressed button is drawn sunken: the glyph moves a pixel right and down
        // a step by key shows the button pushed for 250 ms
        for (int i = 0; i < 20; i++)
            App::processEvents(0.02);
        const Image &before = w.render();
        const Point up = spin->mapToWindow({0, 2}); // the up button's top left
        // the measured Marlett glyph at 6 pixels: apex 8 right and 3 down, a 3 pixel base below
        CHECK(isBlack(before, up.x + 8, up.y + 3));
        CHECK(isBlack(before, up.x + 7, up.y + 4) && isBlack(before, up.x + 9, up.y + 4));
        CHECK(!isBlack(before, up.x + 7, up.y + 3));
        const Point p = spin->mapToWindow(center(spin->arrowRect(true)));
        w.injectMouseMove(p);
        w.injectMouseButton(p, MouseButton::Left, true, 0);
        const Image &held = w.render();
        CHECK(isBlack(held, up.x + 9, up.y + 4));
        CHECK(!isBlack(held, up.x + 8, up.y + 3));
        // auto repeat after the delay: the range ends at 10
        for (int i = 0; i < 40; i++) {
            App::processEvents(0.02);
        }
        CHECK(edit->text() == "10");
        w.injectMouseButton(p, MouseButton::Left, false, 0);

        // wrapping
        auto *wrap = new UpDown(&w, WS_CHILD | WS_VISIBLE | UDS_WRAP | UDS_HORZ);
        wrap->setGeometry(Rect::xywh(10, 60, 99, 15));
        wrap->setRange(0, 2);
        wrap->setPos(2);
        // horizontal: right increments, the middle column belongs to neither
        CHECK(wrap->arrowRect(true) == Rect(50, 0, 99, 15));
        CHECK(wrap->arrowRect(false) == Rect(0, 0, 49, 15));
        click(w, wrap->mapToWindow(center(wrap->arrowRect(true))));
        CHECK(wrap->pos() == 0);
        click(w, wrap->mapToWindow(center(wrap->arrowRect(false))));
        CHECK(wrap->pos() == 2);
        // Marlett at 13 pixels (PlayerProperties.png): left arrow apex at (4, 6) from the square
        const Image &img = w.render();
        const Point sq = wrap->mapToWindow({17 + 1, 1}); // (49 - 15) / 2 in, one in from the edge
        CHECK(isBlack(img, sq.x + 4, sq.y + 6));
        CHECK(isBlack(img, sq.x + 6, sq.y + 4) && isBlack(img, sq.x + 6, sq.y + 8));
        CHECK(!isBlack(img, sq.x + 3, sq.y + 6));

        // thousands
        spin->setRange(0, 100000);
        spin->setPos(12345);
        CHECK(edit->text() == "12,345" && spin->pos() == 12345);
    }


    // the list box: sorted insertion, selection by mouse and keys, notifications, scroll bar
    {
        // a scroll bar that went away with a short text comes back with a long one
        Window w({200, 120}, "scroll bar test");
        std::string text;
        for (int i = 0; i < 30; i++)
            text += "line\n";
        auto *rich = new RichEdit(&w);
        rich->setFont(font);
        rich->setGeometry(Rect::xywh(0, 0, 90, 100));
        for (int round = 0; round < 2; round++) {
            rich->setText(text);
            CHECK(rich->scrollBarShown(SB_VERT));
            rich->setText("");
            CHECK(!rich->scrollBarShown(SB_VERT));
        }
        // the height alone decides too
        rich->setText("a\nb\nc");
        CHECK(!rich->scrollBarShown(SB_VERT));
        rich->setGeometry(Rect::xywh(0, 0, 90, 20));
        CHECK(rich->scrollBarShown(SB_VERT));
        rich->setGeometry(Rect::xywh(0, 0, 90, 100));
        CHECK(!rich->scrollBarShown(SB_VERT));

        auto *list = new ListBox(&w);
        list->setGeometry(Rect::xywh(100, 0, 90, 100));
        for (int round = 0; round < 2; round++) {
            for (int i = 0; i < 30; i++)
                list->addString("item");
            CHECK(list->scrollBarShown(SB_VERT));
            list->resetContent();
            CHECK(!list->scrollBarShown(SB_VERT));
        }
    }
    {
        Window w({200, 160}, "list box test");
        // the dialog's WS_BORDER becomes the client edge
        auto *lb = new ListBox(&w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_SORT | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE);
        lb->setGeometry(Rect::xywh(10, 10, 120, 4 + 4 * font->height()));
        std::vector<int> codes;
        lb->onCommand = [&](Control *, int code) { codes.push_back(code); };
        for (const char *s : {"delta", "Alpha", "charlie", "bravo"})
            lb->addString(s);
        CHECK(lb->itemText(0) == "Alpha" && lb->itemText(1) == "bravo" && lb->itemText(3) == "delta");
        CHECK(lb->findString("CH") == 2 && lb->findStringExact("bravo") == 1 && lb->findString("x") == LB_ERR);
        CHECK(lb->curSel() == -1 && !lb->scrollBarShown(SB_VERT)); // four items fit
        const int h = font->height();
        click(w, lb->mapToWindow(center(lb->itemRect(1))));
        CHECK(lb->curSel() == 1 && lb->hasFocus());
        CHECK(std::count(codes.begin(), codes.end(), (int)LBN_SELCHANGE) == 1);
        press(w, VK_DOWN);
        CHECK(lb->curSel() == 2);
        press(w, VK_HOME);
        CHECK(lb->curSel() == 0);
        w.injectChar('d');
        CHECK(lb->curSel() == 3);
        // a double click
        codes.clear();
        const Point p1 = lb->mapToWindow(center(lb->itemRect(0)));
        click(w, p1);
        w.injectMouseButton(p1, MouseButton::Left, true, 0);
        w.injectMouseButton(p1, MouseButton::Left, false, 0);
        CHECK(std::count(codes.begin(), codes.end(), (int)LBN_DBLCLK) == 1);
        // the selection follows deletions
        lb->setCurSel(2);
        lb->deleteString(0);
        CHECK(lb->curSel() == 1 && lb->itemText(1) == "charlie");
        // more than fit: the scroll bar, and the caret scrolled into view
        for (const char *s : {"echo", "foxtrot", "golf"})
            lb->addString(s);
        CHECK(lb->scrollBarShown(SB_VERT));
        lb->setCurSel(lb->count() - 1);
        CHECK(lb->topIndex() == lb->count() - 4);
        CHECK(lb->itemRect(lb->count() - 1).top == 3 * h);
    }

    // the combo box (CBS_DROPDOWN): the height from the font, the button, the list in the popup
    // layer, picking with the mouse and the keys
    {
        Window w({240, 240}, "combo box test");
        auto *cb = new ComboBox(&w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_SORT);
        cb->setFont(font);
        cb->setGeometry(Rect::xywh(10, 10, 200, 150)); // the template's height: dropped
        cb->relayout();
        CHECK(cb->height() == 13 * font->height() / 8 && cb->droppedHeight() == 150);
        CHECK(cb->buttonRect() == Rect(200 - 2 - scrollBarSize(), 2, 198, cb->height() - 2));
        CHECK(cb->edit() && cb->edit()->geometry() == Rect(3, 3, cb->buttonRect().left - 1, cb->height() - 3));
        // another font (the skin's) changes the height with it: the button stays inside the frame
        auto big = Font::load(argv[1], -16);
        CHECK(big && big->height() > font->height());
        cb->setFont(big);
        CHECK(cb->height() == 13 * big->height() / 8 && cb->droppedHeight() == 150);
        CHECK(cb->buttonRect().bottom == cb->height() - 2 && cb->edit()->geometry().bottom == cb->height() - 3);
        cb->setFont(font);
        CHECK(cb->height() == 13 * font->height() / 8 && cb->droppedHeight() == 150);
        std::vector<int> codes;
        cb->onCommand = [&](Control *, int code) {
            codes.push_back(code);
            if (code == CBN_DROPDOWN && cb->count() == 0) // filled on demand like the font list
                for (const char *s : {"Comic Sans MS", "Arial", "Tahoma"})
                    cb->addString(s);
        };
        cb->setText("Tah");
        click(w, cb->mapToWindow(center(cb->buttonRect())));
        CHECK(cb->droppedDown() && cb->count() == 3 && w.topPopup() == cb->list());
        CHECK(cb->list()->curSel() == 2); // the first item beginning with the text
        CHECK(cb->list()->geometry().top == cb->mapToWindow({0, cb->height()}).y);
        CHECK(cb->list()->height() == 3 * font->height() + 2); // the items and the border
        // the mouse over an item, then a click on it
        const Point item0 = cb->list()->mapToWindow(center(cb->list()->itemRect(0)));
        w.injectMouseMove(item0);
        CHECK(cb->list()->curSel() == 0);
        click(w, item0);
        App::processEvents(0);
        CHECK(!cb->droppedDown() && cb->currentText() == "Arial");
        CHECK(std::count(codes.begin(), codes.end(), (int)CBN_SELCHANGE) == 1);
        CHECK(std::count(codes.begin(), codes.end(), (int)CBN_CLOSEUP) == 1);
        // keys in the edit: Down selects the next item, F4 drops, Escape closes
        press(w, VK_DOWN);
        CHECK(cb->currentText() == "Comic Sans MS" && cb->curSel() == 1);
        press(w, 0x73);
        CHECK(cb->droppedDown());
        press(w, VK_ESCAPE);
        CHECK(!cb->droppedDown());
        // a click outside closes the list without a change
        click(w, cb->mapToWindow(center(cb->buttonRect())));
        CHECK(cb->droppedDown());
        click(w, {230, 230});
        App::processEvents(0);
        CHECK(!cb->droppedDown() && cb->currentText() == "Comic Sans MS");

        // CBS_DROPDOWNLIST: a character selects
        auto *dl = new ComboBox(&w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST);
        dl->setFont(font);
        dl->setGeometry(Rect::xywh(10, 200, 100, 80));
        dl->relayout();
        for (const char *s : {"one", "two", "three"})
            dl->addString(s);
        dl->setFocus();
        w.injectChar('t');
        CHECK(dl->curSel() == 1 && dl->currentText() == "two");
        w.injectChar('t');
        CHECK(dl->curSel() == 2);
    }

    // the trackbar of the graphics page (OptionsGraphics.png): 137 x 15, smoke level 200 of 300
    {
        Window w({200, 60}, "trackbar test");
        auto *tb = new Trackbar(&w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_BOTH | TBS_NOTICKS);
        tb->setGeometry(Rect::xywh(10, 10, 137, 15));
        tb->setRange(0, 300);
        tb->setPos(200);
        CHECK(tb->channelRect() == Rect(5, 4, 132, 8));
        CHECK(tb->thumbRect() == Rect(86, 2, 91, 11));
        tb->setPos(999);
        CHECK(tb->pos() == 300);
        tb->setPos(200);
        int scrolls = 0;
        tb->onScroll = [&](int, int) { scrolls++; };
        tb->setFocus();
        press(w, VK_RIGHT);
        CHECK(tb->pos() == 201);
        press(w, VK_PRIOR);
        CHECK(tb->pos() == 141); // a fifth of the range
        press(w, VK_HOME);
        CHECK(tb->pos() == 0);
        CHECK(scrolls == 6); // the step and TB_ENDTRACK each
        // a drag of the thumb
        const Point t = tb->mapToWindow(center(tb->thumbRect()));
        w.injectMouseMove(t);
        w.injectMouseButton(t, MouseButton::Left, true, 0);
        w.injectMouseMove(tb->mapToWindow({tb->channelRect().right - 1, 7}));
        w.injectMouseButton(tb->mapToWindow({tb->channelRect().right - 1, 7}), MouseButton::Left, false, 0);
        CHECK(tb->pos() == 300);
    }

    // the hotkey control: the key's name, Backspace clears, Tab and Enter go to the dialog
    {
        Window w({200, 60}, "hotkey test");
        auto *hk = new HotKey(&w);
        hk->setGeometry(Rect::xywh(10, 10, 68, 20));
        auto *other = new Edit(&w);
        other->setGeometry(Rect::xywh(100, 10, 50, 20));
        hk->setFocus();
        press(w, 'Q');
        CHECK(hk->hotKey() == 'Q');
        press(w, VK_SHIFT);
        CHECK(hk->hotKey() == 'Q');
        KeyEvent home = key(VK_HOME);
        home.scancode = 0x147;
        w.injectKey(home, true);
        w.injectKey(home, false);
        CHECK(hk->hotKey() == VK_HOME && HotKey::keyName(VK_HOME, true) == "Home" && HotKey::keyName(VK_HOME, false) == "Num 7");
        press(w, VK_BACK);
        CHECK(hk->hotKey() == 0);
        press(w, VK_TAB);
        CHECK(other->hasFocus() && hk->hotKey() == 0);
        CHECK(HotKey::keyName(VK_NUMPAD0 + 4, false) == "Num 4" && HotKey::keyName(0xE2, false) == "\\");
    }

    // a program in a working directory, its exit code on the main thread
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / ("clonk_test_controls_" + std::to_string(getpid()));
        fs::create_directories(dir);
        int code = -100;
        CHECK(App::startProcess("/bin/sh", {"-c", "pwd > out.txt; exit 3"}, dir.string(), [&](int c) { code = c; }));
        for (int i = 0; i < 500 && code == -100; i++)
            App::processEvents(0.01);
        CHECK(code == 3);
        std::ifstream f(dir / "out.txt");
        std::string line;
        std::getline(f, line);
        CHECK(fs::equivalent(line, dir));
        CHECK(!App::startProcess((dir / "missing").string(), {}, dir.string(), nullptr));
        fs::remove_all(dir);
    }

    App::shutdown();
    if (failures)
        std::printf("%d check(s) failed\n", failures);
    else
        std::printf("all control checks passed\n");
    return failures ? 1 : 0;
}
