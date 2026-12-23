// The main window's actions offscreen on copies of the game's files: New, Rename, Delete,
// Duplicate, copy and move by drag and drop, Unpack and Pack, the external editors' write back,
// player properties; the questions and refusals of the original.
#include "ClonkDialog.h"
#include "Edit.h"
#include "Launcher.h"
#include "ListView.h"
#include "MainWindow.h"
#include "PlayerProperties.h"
#include "Res.h"
#include "ScrollBar.h"
#include "TextDoc.h"

#include <algorithm>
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

std::string last_message;
int dialogs = 0;

// Answers the dialogs that open during fn with the button
void answering(int button, const std::function<void()> &fn, const std::function<void(Dialog *)> &prepare = nullptr) {
    dialogs = 0;
    last_message.clear();
    const int timer = App::startTimer(5, [&] {
        for (Window *w : App::windows()) {
            Dialog *d = dynamic_cast<Dialog *>(w);
            if (!d || !d->inModalLoop())
                continue;
            ++dialogs;
            if (d->item(2358))
                last_message = d->item(2358)->text();
            if (prepare)
                prepare(d);
            if (d->inModalLoop())
                d->button(button)->click();
            return;
        }
    });
    fn();
    App::stopTimer(timer);
}

void pump() {
    for (int i = 0; i < 5; i++)
        App::processEvents(0);
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3)
        return 2;
    const fs::path tmp = fs::temp_directory_path() / ("clonk_test_actions_" + std::to_string(getpid()));
    const fs::path data = tmp / "data";
    fs::create_directories(data);
    for (const char *f : {"Joki.c4p", "Twonky.c4p", "Easy.c4f", "Hazard.c4d", "Objects.c4d", "Graphics.c4g"})
        fs::copy_file(fs::path(argv[2]) / f, data / f);
    setenv("CLONK_CONFIG", (tmp / "clonk.ini").c_str(), 1);
    App::init(true);
    CHECK(res::load(argv[1], argv[2]));
    CHECK(launcher::init(tmp.string()));
    launcher::setDataDir(data.string());
    launcher::setCfg("Explorer\\Participants", "Joki.c4p");
    launcher::setCfg("Explorer\\Definitions", "Hazard.c4d");
    launcher::setCfg("Developer\\Active", "0");
    const ItemPath root(data.string());
    // a dialog nobody answers would hang the test: closed and reported
    App::startTimer(3000, [] {
        for (Window *w : App::windows())
            if (Dialog *d = dynamic_cast<Dialog *>(w); d && d->inModalLoop()) {
                std::printf("FAIL unexpected dialog: %s\n", d->item(2358) ? d->item(2358)->text().c_str() : d->title().c_str());
                ++failures;
                d->endModal(IDCANCEL);
                return;
            }
    });
    {
        MainWindow w;
        w.open();
        CHECK(w.title() == "Clonk Planet" + res::str(50349));

        // Objects.c4d is activated at the start, with the packs the player chose, and saved
        CHECK(launcher::cfg("Explorer\\Definitions") == "Hazard.c4d;Objects.c4d");
        ConfigManager saved;
        CHECK(saved.load((tmp / "clonk.ini").string()) && saved.getValue("Explorer\\Definitions", "") == "Hazard.c4d;Objects.c4d");
        // it cannot be deactivated: button, space bar and check box
        const ItemPath objects = root.child("Objects.c4d"), hazard = root.child("Hazard.c4d");
        auto pressItem = [&](const ItemPath &path, unsigned part) { // returns the position in the window
            TreeView *t = w.tree();
            const Rect r = t->itemRect(w.findItem(path), true);
            Point p{r.left + 3, (r.top + r.bottom) / 2};
            while (p.x > 0 && !(t->hitTest(p).flags & part))
                p.x--;
            CHECK(t->hitTest(p).flags & part);
            p = t->mapToWindow(p);
            w.injectMouseMove(p);
            w.injectMouseButton(p, MouseButton::Left, true, 0);
            return p;
        };
        auto clickCheckBox = [&](const ItemPath &path) {
            w.injectMouseButton(pressItem(path, TVHT_ONITEMSTATEICON), MouseButton::Left, false, 0);
        };
        auto refused = [&](const std::function<void()> &fn) {
            answering(IDOK, [&] { fn(); pump(); });
            return dialogs == 1 && last_message == res::str(51111) && w.selectedItem()->activated &&
                   launcher::cfg("Explorer\\Definitions") == "Hazard.c4d;Objects.c4d";
        };
        w.selectPath(objects);
        CHECK(w.selectedItem() && w.selectedItem()->activated);
        CHECK(refused([&] { w.button(MainWindow::IDC_ACTIVATE)->click(); }));
        CHECK(refused([&] { w.setFocusWidget(w.tree()); w.injectKey({VK_SPACE}, true); }));
        CHECK(refused([&] { clickCheckBox(objects); }));
        // other packs can
        w.selectPath(hazard);
        clickCheckBox(hazard);
        CHECK(!w.selectedItem()->activated && launcher::cfg("Explorer\\Definitions") == "Objects.c4d");
        w.button(MainWindow::IDC_ACTIVATE)->click();
        CHECK(w.selectedItem()->activated && launcher::cfg("Explorer\\Definitions") == "Objects.c4d;Hazard.c4d");
        // a press on the check box of another item leaves the highlight where it is, one on the label moves it
        auto sameImage = [](const Image &a, const Image &b) {
            for (int y = 0; y < a.height(); y++)
                if (!std::equal(a.row(y), a.row(y) + a.width(), b.row(y)))
                    return false;
            return a.width() == b.width() && a.height() == b.height();
        };
        w.setFocusWidget(w.tree());
        const Image before = w.render();
        Point pressed = pressItem(objects, TVHT_ONITEMSTATEICON);
        CHECK(sameImage(before, w.render()));
        answering(IDOK, [&] { w.injectMouseButton(pressed, MouseButton::Left, false, 0); pump(); });
        CHECK(w.selectedItem()->filename == "Hazard.c4d" && sameImage(before, w.render()));
        pressed = pressItem(objects, TVHT_ONITEMLABEL);
        CHECK(!sameImage(before, w.render()));
        w.injectMouseButton(pressed, MouseButton::Left, false, 0);
        CHECK(w.selectedItem()->filename == "Objects.c4d");
        // a double click on a check box is two clicks: it opens neither its item nor the selected scenario
        auto doubleClick = [&](const ItemPath &path, unsigned part) {
            const Point p = pressItem(path, part);
            w.injectMouseButton(p, MouseButton::Left, false, 0);
            w.injectMouseButton(p, MouseButton::Left, true, 0);
            w.injectMouseButton(p, MouseButton::Left, false, 0);
            pump();
        };
        const std::string packs = launcher::cfg("Explorer\\Definitions");
        w.selectPath(root.child("Joki.c4p"));
        doubleClick(hazard, TVHT_ONITEMSTATEICON);
        CHECK(!w.findItem(hazard)->expanded() && w.selectedItem()->filename == "Joki.c4p" && launcher::cfg("Explorer\\Definitions") == packs);
        // on the label and the icon it opens and closes the item
        doubleClick(hazard, TVHT_ONITEMLABEL);
        CHECK(w.findItem(hazard)->expanded() && w.selectedItem()->filename == "Hazard.c4d");
        doubleClick(hazard, TVHT_ONITEMICON);
        CHECK(!w.findItem(hazard)->expanded());
        w.selectPath(root.child("Easy.c4f").child("Goldmine.c4s"));
        CHECK(w.selectedItem() && w.selectedItem()->type == T_Scenario);
        answering(IDOK, [&] { doubleClick(hazard, TVHT_ONITEMSTATEICON); });
        CHECK(dialogs == 0 && !w.gameRunning() && launcher::cfg("Explorer\\Definitions") == packs);

        // Rename: the file, the name inside, the participants
        w.selectPath(root.child("Joki.c4p"));
        CHECK(w.selectedItem() && w.selectedItem()->title == "Joki");
        w.renameItem();
        CHECK(w.tree()->editing());
        for (uint32_t c : {'J', 'o', 'e'})
            w.injectChar(c);
        w.injectKey({VK_RETURN}, true);
        pump();
        CHECK(!w.tree()->editing());
        CHECK(!fs::exists(data / "Joki.c4p") && fs::exists(data / "Joe.c4p"));
        CHECK(w.selectedItem() && w.selectedItem()->title == "Joe" && w.selectedItem()->activated);
        CHECK(launcher::cfg("Explorer\\Participants") == "Joe.c4p");
        CHECK(TextDoc(GroupEdit::readFile(root.child("Joe.c4p"), "Player.txt")).get("Player", "Name") == "Joe");
        // onto an existing name: refused, both files stay
        answering(IDOK, [&] { w.finishRename(root.child("Joe.c4p"), "Twonky"); });
        CHECK(last_message == res::str(50612) && fs::exists(data / "Joe.c4p") && fs::exists(data / "Twonky.c4p"));
        answering(IDOK, [&] { w.finishRename(root.child("Joe.c4p"), "../Joe"); });
        CHECK(last_message == res::str(50612) && fs::exists(data / "Joe.c4p") && !fs::exists(tmp / "Joe.c4p"));

        // Player Properties
        w.selectPath(root.child("Joe.c4p"));
        answering(IDOK, [&] { w.showProperties(); }, [](Dialog *d) {
            if (auto *p = dynamic_cast<PlayerPropertiesDialog *>(d))
                p->setValues(3, 2, 0);
        });
        TextDoc player(GroupEdit::readFile(root.child("Joe.c4p"), "Player.txt"));
        CHECK(player.getInt("Preferences", "Color") == 3 && player.getInt("Preferences", "Control") == 2);
        CHECK(player.getInt("Preferences", "Mouse", 1) == 0);

        // New: a player without registration, with a portrait, in label editing
        answering(IDOK, [&] { w.newItem(); }, [](Dialog *d) {
            if (auto *l = d->item<ListView>(2203))
                for (int i = 0; i < l->count(); i++)
                    l->setSelected(i, l->itemData(i) == T_Player);
        });
        CHECK(fs::exists(data / "New.c4p") && w.tree()->editing());
        CHECK(!GroupEdit::readFile(root.child("New.c4p"), "Portrait.bmp").empty());
        w.injectKey({VK_ESCAPE}, true);
        pump();
        CHECK(!w.tree()->editing() && fs::exists(data / "New.c4p"));
        // anything else needs the registration
        answering(IDOK, [&] { w.createItem(T_Scenario, {}); });
        CHECK(last_message == res::str(51120) && !fs::exists(data / "New.c4s"));

        // Delete: a question, Cancel keeps it
        w.selectPath(root.child("New.c4p"));
        answering(IDCANCEL, [&] { w.deleteItem(); });
        CHECK(dialogs == 1 && fs::exists(data / "New.c4p"));
        answering(IDOK, [&] { w.deleteItem(); });
        CHECK(dialogs == 1 && !fs::exists(data / "New.c4p"));

        // drag and drop: not without the registration
        answering(IDOK, [&] { CHECK(!w.dropItem(root.child("Easy.c4f").child("Melee.c4s"), {}, false, true, false)); });
        CHECK(last_message == res::str(51120));
        launcher::assumeRegistered(true);
        w.applyRegistration();
        CHECK(w.title() == "Clonk Planet");
        w.refreshTree();
        answering(IDOK, [&] { CHECK(w.dropItem(root.child("Easy.c4f").child("Melee.c4s"), {}, false, true, false)); });
        CHECK(fs::exists(data / "Melee.c4s") && w.selectedItem() && w.selectedItem()->filename == "Melee.c4s");
        CHECK(!GroupEdit::readFile(root.child("Easy.c4f").child("Melee.c4s"), "Scenario.txt").empty());
        // onto itself, and a type that does not belong there
        answering(IDOK, [&] { CHECK(!w.dropItem(root.child("Melee.c4s"), {}, true, true, false)); });
        CHECK(last_message == res::str(50610) && fs::exists(data / "Melee.c4s"));
        answering(IDOK, [&] { CHECK(!w.dropItem(root.child("Twonky.c4p"), root.child("Joe.c4p"), false, true, false)); });
        CHECK(fs::exists(data / "Twonky.c4p"));

        // New folder, the scenario moves into it
        answering(IDOK, [&] { w.createItem(T_ScenarioFolder, {}); });
        w.injectKey({VK_ESCAPE}, true);
        pump();
        CHECK(fs::exists(data / "New.c4f"));
        answering(IDOK, [&] { CHECK(w.dropItem(root.child("Melee.c4s"), root.child("New.c4f"), true, true, false)); });
        const ItemPath moved = root.child("New.c4f").child("Melee.c4s");
        CHECK(!fs::exists(data / "Melee.c4s") && !GroupEdit::readFile(moved, "Scenario.txt").empty());
        // a group does not go into itself
        answering(IDOK, [&] { CHECK(!w.dropItem(root.child("New.c4f"), root.child("New.c4f"), true, true, false)); });
        CHECK(fs::exists(data / "New.c4f"));

        // a scenario in a folder: the title with an umlaut in Windows-1252
        w.finishRename(moved, "M\xC3\xBChle");
        const ItemPath umlaut = root.child("New.c4f").child("M\xFChle.c4s");
        CHECK(TextDoc(GroupEdit::readFile(umlaut, "Scenario.txt")).get("Head", "Title") == "M\xFChle");
        CHECK(w.selectedItem() && w.selectedItem()->title == "M\xC3\xBC" "hle");

        // the developer view: Duplicate, Unpack and Pack, external editing
        launcher::setCfg("Developer\\Active", "1");
        // the description's scroll bar comes back after switching to the developer view and back
        auto *desc = dynamic_cast<RichEdit *>(w.item(MainWindow::IDC_DESC));
        const ItemPath goldmine = root.child("Easy.c4f").child("Goldmine.c4s");
        CHECK(desc != nullptr);
        for (bool developer : {false, true, false}) {
            w.setDeveloperView(developer);
            w.selectPath(goldmine);
            CHECK(w.developerView() == developer && desc && desc->scrollBarShown(SB_VERT));
        }
        w.setDeveloperView(true);
        w.selectPath(root.child("New.c4f"));
        w.duplicateItem();
        CHECK(fs::exists(data / "New2.c4f") && w.selectedItem()->filename == "New2.c4f");
        w.packItem(false, true);
        CHECK(fs::is_directory(data / "New2.c4f") && !fs::exists(data / "New2.c4f.old") && !fs::exists(data / "New2.c4f.tmp"));
        CHECK(!GroupEdit::readFile(root.child("New2.c4f").child("M\xFChle.c4s"), "Scenario.txt").empty());
        w.selectPath(root.child("New2.c4f"));
        w.packItem(true, false);
        CHECK(fs::is_regular_file(data / "New2.c4f"));
        CHECK(!GroupEdit::readFile(root.child("New2.c4f").child("M\xFChle.c4s"), "Scenario.txt").empty());

        // an editor that notes the file it gets; the change goes back into the group
        const fs::path editor = tmp / "editor.sh", note = tmp / "note.txt";
        std::ofstream(editor) << "#!/bin/sh\nprintf %s \"$1\" > '" << note.string() << "'\n";
        fs::permissions(editor, fs::perms::owner_all);
        launcher::setCfg("Explorer\\EditorText", editor.string());
        launcher::setCfg("Explorer\\EditorUseShell", "0");
        w.selectPath(umlaut.child("Scenario.txt"));
        CHECK(w.selectedItem() && w.selectedItem()->type == T_Text);
        w.openInEditor();
        for (int i = 0; i < 200 && (!fs::exists(note) || !fs::file_size(note)); i++)
            App::processEvents(0.01);
        std::string edited;
        std::getline(std::ifstream(note), edited, '\0');
        CHECK(fs::exists(edited));
        if (fs::exists(edited)) {
            std::ofstream(edited) << "[Head]\nTitle=Edited\n";
            fs::last_write_time(edited, fs::file_time_type::clock::now() + std::chrono::seconds(5));
            w.scanEditedItems();
            CHECK(TextDoc(GroupEdit::readFile(umlaut, "Scenario.txt")).get("Head", "Title") == "Edited");
            fs::remove_all(fs::path(edited).parent_path());
        }
        w.render();
    }
    App::shutdown();
    fs::remove_all(tmp);
    std::printf(failures ? "%d failure(s)\n" : "actions: ok\n", failures);
    return failures ? 1 : 0;
}
