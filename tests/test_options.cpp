// The options dialog offscreen with a scratch configuration: the pages of the sheet (developer
// mode adds two), the values of the configuration in the controls, OK writing them back and
// Cancel leaving them, the network page's host list, the keyboard page's blocks.
#include "ComboBox.h"
#include "Edit.h"
#include "HotKey.h"
#include "Launcher.h"
#include "ListBox.h"
#include "MenuEntry.h"
#include "NetInfo.h"
#include "OptionsDialog.h"
#include "Res.h"
#include "TabControl.h"
#include "Trackbar.h"
#include "UpDown.h"
#include "Window.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

static int failures = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                            \
            ++failures;                                                                            \
        }                                                                                          \
    } while (0)

namespace fs = std::filesystem;
using namespace ui;

namespace {
enum { PROGRAM, GRAPHICS, SOUND, KEYBOARD, GAMEPAD, NETWORK, EXTERN, DEVELOPER };

bool checked(OptPage *p, int id) { return p->button(id) && p->button(id)->checkState() == 1; }
} // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        std::printf("usage: test_options <launcher data dir> <planet data dir>\n");
        return 2;
    }
    const fs::path tmp = fs::temp_directory_path() / ("clonk_test_options_" + std::to_string(getpid()));
    fs::create_directories(tmp);
    setenv("CLONK_CONFIG", (tmp / "clonk.ini").c_str(), 1);
    App::init(true);
    CHECK(res::load(argv[1], argv[2]));
    CHECK(launcher::init(tmp.string()));
    launcher::setCfg("Graphics\\SmokeLevel", "200");
    launcher::setCfg("Graphics\\Resolution", "2");
    launcher::setCfg("Sound\\RXSound", "1");
    launcher::setCfg("General\\FEFontSize", "9");
    launcher::setCfg("Network\\Active", "1");
    launcher::setCfg("Network\\HostList", "alpha.example; ; beta.example");
    launcher::setCfg("Network\\LocalName", "Tester");
    launcher::setCfg("Controls\\Kbd1Key1", "81");
    launcher::setCfg("Developer\\Active", "0");

    Window owner({300, 200}, "owner");
    {
        // the sheet: six pages without developer mode, the tabs with their captions and icons
        OptionsDialog dlg(&owner);
        CHECK(dlg.pageCount() == 6 && dlg.tabs()->count() == 6);
        CHECK(dlg.tabs()->item(NETWORK).text == res::str(50518) && dlg.tabs()->item(NETWORK).image == 13);
        CHECK(dlg.activePage() == PROGRAM && dlg.page(PROGRAM)->isVisibleFlag() && !dlg.page(GRAPHICS)->isVisibleFlag());
        // the pages fill the tab control's page area, the buttons below it
        const Rect pane = dlg.tabs()->geometry();
        CHECK(dlg.page(0)->geometry().left == pane.left + 2 && dlg.page(0)->geometry().bottom == pane.bottom - 2);
        CHECK(dlg.button(IDOK)->geometry().top > pane.bottom && dlg.button(IDCANCEL)->geometry().right == pane.right);

        // the values in the controls
        OptPage *gfx = dlg.page(GRAPHICS);
        CHECK(gfx->item<Trackbar>(2247)->pos() == 200 && gfx->item<Trackbar>(2247)->rangeMax() == 300);
        CHECK(checked(gfx, 2216) && !checked(gfx, 2215));
        OptPage *prog = dlg.page(PROGRAM);
        CHECK(prog->item<UpDown>(2262)->pos() == 9 && prog->item<ComboBox>(2105)->currentText() == "Comic Sans MS");
        // the font list's button inside its frame, a line of the frontend font in the text field
        ComboBox *face = prog->item<ComboBox>(2105);
        CHECK(face->buttonRect().bottom == face->height() - 2 && face->edit()->height() == face->font().height());
        OptPage *net = dlg.page(NETWORK);
        ListBox *hosts = net->item<ListBox>(2197);
        CHECK(hosts->count() == 2 && hosts->itemText(1) == "beta.example");
        CHECK(net->item(2144)->text() == "Tester");

        // a change on every kind of page
        gfx->item<Trackbar>(2247)->setPos(120);
        gfx->button(2215)->click(); // 640x480
        OptPage *snd = dlg.page(SOUND);
        snd->button(2084)->click(); // the game's sound effects off: the loops follow
        CHECK(!checked(snd, 2084) && !snd->item(2085)->isEnabledFlag());
        hosts->setCurSel(0);
        net->button(2040)->click(); // Delete
        CHECK(hosts->count() == 1 && hosts->itemText(0) == "beta.example");
        net->item(2144)->setText("Te:st#er"); // the forbidden characters go
        OptPage *kbd = dlg.page(KEYBOARD);
        kbd->item<HotKey>(2112)->setHotKey('Z');
        kbd->button(2036)->click(); // block 2 stores block 1
        CHECK(kbd->item<HotKey>(2112)->hotKey() == 103); // block 2's first key: Num 7
        prog->item<UpDown>(2262)->setPos(12);

        // Ctrl+Tab goes to the next page with the tab sound
        dlg.open();
        KeyEvent tab;
        tab.key = VK_TAB;
        tab.mods = MOD_CONTROL;
        dlg.injectKey(tab, true);
        dlg.injectKey(tab, false);
        CHECK(dlg.activePage() == GRAPHICS && dlg.page(GRAPHICS)->isVisibleFlag() && !dlg.page(PROGRAM)->isVisibleFlag());

        dlg.button(IDOK)->click();
    }
    CHECK(launcher::cfg("Graphics\\SmokeLevel") == "120");
    CHECK(launcher::cfg("Graphics\\Resolution") == "1");
    CHECK(launcher::cfg("Sound\\RXSound") == "0");
    CHECK(launcher::cfg("Network\\HostList") == "beta.example");
    CHECK(launcher::cfg("Network\\LocalName") == "Tester");
    CHECK(launcher::cfg("Controls\\Kbd1Key1") == "90");
    CHECK(launcher::cfg("General\\FEFontSize") == "12");

    {
        // the volume button starts the mixer (here a script in the PATH). Clicked with the mouse: the
        // frame around it is above it, but lets the mouse through
        const fs::path mixer = tmp / "bin" / "pavucontrol", started = tmp / "mixer_started";
        fs::create_directories(mixer.parent_path());
        std::ofstream(mixer) << "#!/bin/sh\n: > '" << started.string() << "'\n";
        fs::permissions(mixer, fs::perms::owner_all);
        setenv("PATH", mixer.parent_path().c_str(), 1);

        OptionsDialog dlg(&owner);
        dlg.open();
        dlg.setActivePage(SOUND);
        Button *volume = dlg.page(SOUND)->button(2073);
        const Point p = volume->mapToWindow({volume->width() / 2, volume->height() / 2});
        dlg.injectMouseMove(p);
        dlg.injectMouseButton(p, MouseButton::Left, true, 0);
        CHECK(volume->isPressed());
        dlg.injectMouseButton(p, MouseButton::Left, false, 0);
        CHECK(!volume->isPressed());
        for (int i = 0; i < 200 && !fs::exists(started); i++)
            usleep(10000);
        CHECK(fs::exists(started));
        dlg.button(IDCANCEL)->click();
    }

    {
        // the frame has no gap below the selected tab, on the left and on the right
        OptionsDialog dlg(&owner);
        dlg.open();
        const TabControl *tabs = nullptr;
        for (Widget *c : dlg.children())
            if (auto *t = dynamic_cast<TabControl *>(c))
                tabs = t;
        for (int page = PROGRAM; page <= NETWORK && tabs; page++) {
            dlg.setActivePage(page);
            const Image image = dlg.render();
            const Rect r = tabs->geometry(), item = tabs->itemRect(page);
            for (int y = r.top + tabs->paneTop() - 3; y < r.top + tabs->paneTop() + 6; y++) {
                if (item.left <= 2)
                    CHECK(image.pixel(r.left, y) == sysColor(COLOR_BTNHIGHLIGHT));
                if (item.right >= r.width() - 2) {
                    CHECK(image.pixel(r.right - 1, y) == sysColor(COLOR_3DDKSHADOW));
                    CHECK(image.pixel(r.right - 2, y) == sysColor(COLOR_BTNSHADOW));
                }
            }
        }
        CHECK(tabs != nullptr);
    }

    {
        // the entry in the application menu: written once, again for another folder
        namespace fs = std::filesystem;
        const fs::path data = fs::temp_directory_path() / "clonk_test_menu_entry", file = data / "applications/clonk_launcher.desktop";
        fs::remove_all(data);
        setenv("XDG_DATA_HOME", data.c_str(), 1);
        auto text = [&] {
            std::ifstream in(file);
            return std::string((std::istreambuf_iterator<char>(in)), {});
        };
        CHECK(updateMenuEntry("/games/Clonk Planet/clonk_launcher", "/games/Clonk Planet/icon.png"));
        CHECK(text().find("\nExec=\"/games/Clonk Planet/clonk_launcher\"\nTryExec=/games/Clonk Planet/clonk_launcher\nIcon=/games/Clonk Planet/icon.png\n") != std::string::npos);
        CHECK(!updateMenuEntry("/games/Clonk Planet/clonk_launcher", "/games/Clonk Planet/icon.png"));
        // deleted by the user: it stays away
        fs::remove(file);
        CHECK(!updateMenuEntry("/games/Clonk Planet/clonk_launcher", "/games/Clonk Planet/icon.png"));
        CHECK(!fs::exists(file));
        // the folder moved; special characters
        CHECK(updateMenuEntry("/a$b/100%/clonk_launcher", "/a$b/100%/icon.png"));
        CHECK(text().find("\nExec=env \"/a\\\\$b/100%%/clonk_launcher\"\nTryExec=/a$b/100%/clonk_launcher\n") != std::string::npos);
        CHECK(updateMenuEntry("/new/clonk_launcher", "/new/icon.png"));
        CHECK(text().find("/a$b") == std::string::npos);
        // an entry the user made is not touched
        std::ofstream(file) << "[Desktop Entry]\nName=Mine\n";
        CHECK(!updateMenuEntry("/other/clonk_launcher", "/other/icon.png"));
        CHECK(text() == "[Desktop Entry]\nName=Mine\n");
        fs::remove_all(data);
        unsetenv("XDG_DATA_HOME");
    }

    {
        // the IP configuration: without a network, and with several adapters
        NetInfoDialog none(&owner, NetInfo{"PLANET", {}, ""});
        CHECK(none.item(NetInfoDialog::IDC_VALUES)->text() == "PLANET\n" + res::str(53004));
        NetInfoDialog some(&owner, NetInfo{"PLANET", {{"192.168.1.20", "eth0"}, {"10.8.0.2", "tun0"}, {"10.9.0.2", "tun1"}}, "192.168.1.1"});
        CHECK(some.item(NetInfoDialog::IDC_VALUES)->text() == "PLANET\n192.168.1.20 (eth0)\n10.8.0.2 (tun0)\n10.9.0.2 (tun1)\n192.168.1.1");
        CHECK(some.item(NetInfoDialog::IDC_NAMES)->height() == 5 * some.item(NetInfoDialog::IDC_NAMES)->font().height());
        CHECK(some.height() > none.height() && some.button(IDOK)->geometry().bottom < some.height());
        CHECK(!readNetInfo().host_name.empty());

        // the button opens it, also while the network is off; Escape closes it
        launcher::setCfg("Network\\Active", "0");
        OptionsDialog dlg(&owner, true);
        dlg.open();
        int shown = 0;
        const int timer = App::startTimer(5, [&] {
            for (Window *w : App::windows())
                if (auto *d = dynamic_cast<NetInfoDialog *>(w); d && d->inModalLoop()) {
                    shown++;
                    KeyEvent escape;
                    escape.key = VK_ESCAPE;
                    d->injectKey(escape, true);
                    return;
                }
        });
        const Button *ip = dlg.page(NETWORK)->button(2052);
        const Point p = ip->mapToWindow({ip->width() / 2, ip->height() / 2});
        dlg.injectMouseMove(p);
        dlg.injectMouseButton(p, MouseButton::Left, true, 0);
        dlg.injectMouseButton(p, MouseButton::Left, false, 0);
        App::stopTimer(timer);
        CHECK(shown == 1);
        dlg.button(IDCANCEL)->click();
        launcher::setCfg("Network\\Active", "1");
    }

    {
        // Cancel keeps the configuration; the planet symbol's Properties open the network page
        OptionsDialog dlg(&owner, true);
        CHECK(dlg.activePage() == NETWORK && dlg.page(NETWORK)->isVisibleFlag());
        dlg.page(GRAPHICS)->item<Trackbar>(2247)->setPos(10);
        dlg.page(NETWORK)->button(2075)->click(); // Active off: the other controls follow
        CHECK(!dlg.page(NETWORK)->item(2197)->isEnabledFlag() && dlg.page(NETWORK)->item(2052)->isEnabledFlag());
        dlg.button(IDCANCEL)->click();
    }
    CHECK(launcher::cfg("Graphics\\SmokeLevel") == "120");
    CHECK(launcher::cfg("Network\\Active") == "1");

    {
        // developer mode: Extern and Developer
        launcher::setCfg("Developer\\Active", "1");
        launcher::setCfg("Explorer\\EditorUseShell", "1");
        OptionsDialog dlg(&owner);
        CHECK(dlg.pageCount() == 8 && dlg.tabs()->item(DEVELOPER).text == res::str(50504));
        OptPage *ext = dlg.page(EXTERN);
        CHECK(checked(ext, 2102) && !ext->item(2129)->isEnabledFlag()); // the shell: no editors
        ext->button(2102)->click();
        CHECK(ext->item(2129)->isEnabledFlag());
        ext->item(2129)->setText("/usr/bin/editor");
        dlg.page(DEVELOPER)->button(2079)->click(); // debug mode
        dlg.button(IDOK)->click();
    }
    CHECK(launcher::cfg("Explorer\\EditorText") == "/usr/bin/editor" && launcher::cfg("Explorer\\EditorUseShell") == "0");
    CHECK(launcher::cfg("General\\DebugMode") == "1");

    App::shutdown();
    fs::remove_all(tmp);
    if (failures)
        std::printf("%d check(s) failed\n", failures);
    else
        std::printf("all options checks passed\n");
    return failures ? 1 : 0;
}
