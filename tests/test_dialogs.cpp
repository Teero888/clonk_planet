// The other windows offscreen on copies of the game's files: scenario properties and definitions
// (saved and read again), help, context help, quick start with a stand-in for the engine, the
// splash video, the file dialog, tool tips.
#include "ClonkDialog.h"
#include "Edit.h"
#include "FileDialog.h"
#include "Help.h"
#include "HelpView.h"
#include "Launcher.h"
#include "ListBox.h"
#include "MainWindow.h"
#include "QuickStart.h"
#include "Res.h"
#include "RichEdit.h"
#include "ScenDialogs.h"
#include "Splash.h"
#include "TextDoc.h"
#include "UpDown.h"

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

int dialogs = 0;

// Runs answer for each modal window that opens during fn
void answering(const std::function<void()> &fn, const std::function<void(Window *)> &answer) {
    dialogs = 0;
    const int timer = App::startTimer(5, [&] {
        const std::vector<Window *> all = App::windows();
        for (auto it = all.rbegin(); it != all.rend(); ++it)
            if ((*it)->inModalLoop() && !(*it)->isHidden()) {
                ++dialogs;
                answer(*it);
                return;
            }
    });
    fn();
    App::stopTimer(timer);
}

std::string readAll(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

template <class T> T *findChild(Widget *w) {
    for (Widget *c : w->children()) {
        if (T *t = dynamic_cast<T *>(c))
            return t;
        if (T *t = findChild<T>(c))
            return t;
    }
    return nullptr;
}

void clickAt(Window *w, Point p) {
    w->injectMouseMove(p);
    w->injectMouseButton(p, MouseButton::Left, true, 0);
    w->injectMouseButton(p, MouseButton::Left, false, 0);
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3)
        return 2;
    const fs::path tmp = fs::temp_directory_path() / ("clonk_test_dialogs_" + std::to_string(getpid()));
    const fs::path data = tmp / "data";
    fs::create_directories(data);
    for (const char *f : {"Easy.c4f", "Tutorial.c4f", "Objects.c4d", "Graphics.c4g", "Material.c4g"})
        fs::copy_file(fs::path(argv[2]) / f, data / f);
    setenv("CLONK_CONFIG", (tmp / "clonk.ini").c_str(), 1);
    App::init(true);
    CHECK(res::load(argv[1], argv[2]));
    CHECK(launcher::init(tmp.string()));
    launcher::setDataDir(data.string());
    launcher::setCfg("Explorer\\Participants", "");
    launcher::setCfg("Developer\\Active", "0");
    RichEdit::setFontResolver([](const std::string &face, int height, int weight, bool, bool underline, bool strike) {
        return res::faceFont(face, height, weight, underline, strike);
    });
    const ItemPath root(data.string());
    App::startTimer(8000, [] {
        for (Window *w : App::windows())
            if (w->inModalLoop()) {
                std::printf("FAIL unexpected window: %s\n", w->title().c_str());
                ++failures;
                w->endModal(IDCANCEL);
                return;
            }
    });

    // every scenario: what is written is read again as the same, the other keys stay
    int scenarios = 0;
    for (const char *folder : {"Easy.c4f", "Tutorial.c4f"}) {
        ExplorerContext ctx;
        ctx.data_dir = data.string();
        std::vector<ExplorerItem> items = listExplorerItems(root.child(folder), ctx);
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].type == T_ScenarioFolder)
                for (ExplorerItem &sub : listExplorerItems(items[i].path, ctx))
                    items.push_back(std::move(sub));
            if (items[i].type != T_Scenario)
                continue;
            ++scenarios;
            const TextDoc original(GroupEdit::readFile(items[i].path, "Scenario.txt"));
            Scen::Core a, b;
            a.load(original);
            TextDoc first = original;
            a.save(first);
            b.load(first);
            TextDoc second = first;
            b.save(second);
            CHECK(first.toBytes() == second.toBytes());
            CHECK(a.maxPlayer == b.maxPlayer && a.goals == b.goals && a.rules == b.rules && a.animals == b.animals);
            CHECK(first.get("Head", "MissionAccess") == original.get("Head", "MissionAccess"));
        }
    }
    CHECK(scenarios > 5);

    {
        MainWindow w;
        w.open();
        launcher::assumeRegistered(true);
        w.applyRegistration();
        w.refreshTree();

        // Scenario Properties of an original: saved as a copy in the working directory
        const ItemPath original = root.child("Easy.c4f").child("Goldmine.c4s");
        const std::vector<uint8_t> before = GroupEdit::readFile(original, "Scenario.txt");
        CHECK(!before.empty());
        ItemPath saved;
        bool ok = false;
        const int max_before = TextDoc(before).getInt("Head", "MaxPlayer", 4), max_after = max_before == 3 ? 2 : 3;
        answering([&] { ok = editScenarioProperties(&w, original, "Goldmine", &saved); }, [&](Window *d) {
            if (auto *p = dynamic_cast<ScenarioPropertiesDialog *>(d)) {
                for (int i = 0; i < 5; ++i) {
                    p->showPage(i);
                    p->render();
                }
                if (UpDown *u = findChild<UpDown>(p->pageOfTab(0)))
                    u->setPos(max_after);
                p->button(IDOK)->click();
            } else {
                d->endModal(IDOK);
            }
        });
        CHECK(ok && !saved.isEmpty());
        CHECK(GroupEdit::readFile(original, "Scenario.txt") == before);
        const TextDoc after(GroupEdit::readFile(saved, "Scenario.txt"));
        CHECK(after.getInt("Head", "MaxPlayer", 4) == max_after);
        // Cancel writes nothing
        const std::vector<uint8_t> kept = GroupEdit::readFile(saved, "Scenario.txt");
        answering([&] { ok = editScenarioProperties(&w, saved, "Goldmine", nullptr); },
                  [](Window *d) { d->endModal(IDCANCEL); });
        CHECK(!ok && GroupEdit::readFile(saved, "Scenario.txt") == kept);
        // the definitions: local only
        answering([&] { ok = editScenarioDefinitions(&w, saved, "Goldmine"); }, [](Window *d) {
            auto *p = dynamic_cast<ScenarioDefinitionsDialog *>(d);
            if (!p)
                return d->endModal(IDOK);
            p->button(ScenarioDefinitionsDialog::IDC_LOCAL)->click();
            p->button(IDOK)->click();
        });
        CHECK(ok && TextDoc(GroupEdit::readFile(saved, "Scenario.txt")).getInt("Definitions", "LocalOnly") == 1);

        // Help: a topic of the contents, its link, back
        answering([&] { w.menuCommand(MainWindow::IDM_CONTENTS); }, [](Window *d) { dynamic_cast<Dialog *>(d)->button(IDOK)->click(); });
        CHECK(dialogs == 1);
        Dialog *help_window = nullptr;
        for (Window *o : App::windows())
            if (findChild<HelpView>(o) && o->isOpen())
                help_window = dynamic_cast<Dialog *>(o);
        CHECK(help_window != nullptr);
        if (help_window) {
            HelpView *view = findChild<HelpView>(help_window);
            const std::string welcome = view->plainText();
            CHECK(welcome.find("Welcome") != std::string::npos);
            CHECK(view->onLink != nullptr);
            view->onLink("t134.html");
            App::processEvents(0);
            CHECK(view->plainText().find("Mouse Control") == 0);
            help_window->button(111)->click();
            CHECK(view->plainText() == welcome);
        }
        {
            // the arrows and squares (Wingdings in the original) are drawn, no '?' of the font
            Window window({200, 60}, "");
            auto *view = new HelpView(&window, "", WS_CHILD | WS_VISIBLE, 0);
            view->setGeometry(window.rect());
            auto image = [&](const std::string &text) {
                view->setHtml("<body><p><span style=\"font-size:8pt;color:#ff0000\">" + text + "</span></p></body>");
                return window.render();
            };
            auto differs = [](const Image &a, const Image &b) {
                for (int y = 0; y < a.height(); ++y)
                    for (int x = 0; x < a.width(); ++x)
                        if (a.pixel(x, y) != b.pixel(x, y))
                            return true;
                return false;
            };
            const Image unknown = image("\xE2\x98\x83");
            std::vector<Image> seen{unknown, image("")};
            for (const char *symbol : {"\u2B05", "\u27A1", "\u2B06", "\u2B07", "\u2B08", "\u2B0B", "\u25A0"}) {
                const Image drawn = image(symbol);
                for (const Image &other : seen)
                    CHECK(differs(drawn, other));
                seen.push_back(drawn);
                CHECK(view->plainText() == symbol);
            }
        }
        help::quit();
        App::processEvents(0);
        for (Window *o : App::windows())
            CHECK(!findChild<HelpView>(o));

        // About, Credits: closed by a click
        for (int id : {MainWindow::IDM_ABOUT, MainWindow::IDM_CREDITS}) {
            answering([&] { w.menuCommand(id); }, [](Window *d) { d->render(), clickAt(d, {50, 50}); });
            CHECK(dialogs == 1);
        }

        // F1: the popup of the control below the mouse, gone with the next click
        const Rect start = w.button(MainWindow::IDC_START)->geometry();
        w.injectMouseMove({start.left + 5, start.top + 5});
        w.injectKey({VK_F1}, true);
        CHECK(w.hasPopup());
        w.render();
        clickAt(&w, {5, 5});
        CHECK(!w.hasPopup());

        // Quick start with a stand-in for the engine
        const fs::path engine = tmp / "clonk", note = tmp / "args.txt";
        std::ofstream(engine) << "#!/bin/sh\nprintf '%s\\n' \"$@\" > '" << note.string() << "'\n";
        fs::permissions(engine, fs::perms::owner_all);
        int step = 0;
        answering([&] { w.showQuickStart(); }, [&](Window *d) {
            auto *q = dynamic_cast<QuickStartDialog *>(d);
            if (!q || w.gameRunning())
                return;
            switch (step++) {
            case 0:
                clickAt(q, {100, 100}); // Tutorial, mouse control
                CHECK(q->itemCount() >= 3);
                break;
            case 1:
                clickAt(q, {105, 101});
                CHECK(w.gameRunning() && q->isHidden() && w.isHidden());
                break;
            default:
                CHECK(!q->isHidden() && !w.isHidden());
                q->render();
                q->item<Button>(2081)->setChecked(true);
                q->button(IDCANCEL)->click();
            }
        });
        CHECK(step == 3);
        const std::string args = readAll(note);
        CHECK(args.find("Tutorial.c4f/Mouse.c4f/") == 0);
        CHECK(args.find("\nTwonky.c4p\n") != std::string::npos && args.find("\nObjects.c4d\n") != std::string::npos);
        CHECK(TextDoc(GroupEdit::readFile(root.child("Twonky.c4p"), "Player.txt")).get("Player", "Name") == "Twonky");
        CHECK(launcher::cfg("Explorer\\ShowQuickStart") == "0" && !QuickStartDialog::enabled());

        // the file dialog: programs only, a folder by double click, the name
        fs::create_directories(tmp / "files" / "sub");
        std::ofstream(tmp / "files" / "note.txt") << "x";
        const fs::path tool = tmp / "files" / "sub" / "tool";
        std::ofstream(tool) << "x";
        fs::permissions(tool, fs::perms::owner_all);
        std::string chosen = (tmp / "files" / "editor").string();
        step = 0;
        answering([&] { ok = openFileDialog(&w, res::str(50701), chosen); }, [&](Window *d) {
            auto *l = findChild<ListBox>(d);
            if (step++ == 0) {
                CHECK(l->count() == 2 && l->itemText(0) == "[..]" && l->itemText(1) == "[sub]");
                l->setCurSel(1);
                l->onCommand(l, LBN_DBLCLK);
            } else {
                CHECK(l->count() == 2 && l->itemText(1) == "tool");
                l->setCurSel(1);
                l->onCommand(l, LBN_DBLCLK);
            }
        });
        CHECK(ok && chosen == tool.string());
    }

    // the splash: all frames
    SplashVideo video;
    CHECK(video.load((fs::path(argv[2]) / "Splash.c4v").string()));
    CHECK(video.size().w == 550 && video.size().h == 412);
    Image frame;
    size_t frames = 0;
    while (video.next(frame))
        ++frames;
    CHECK(frames == video.frameCount() && frames > 10);
    if (argc > 3)
        frame.savePng(argv[3]);

    App::shutdown();
    fs::remove_all(tmp);
    std::printf(failures ? "%d failure(s)\n" : "dialogs: ok\n", failures);
    return failures ? 1 : 0;
}
