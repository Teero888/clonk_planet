// Checks the tree order of the launcher's item model against the original's screenshots.
#include "Explorer.h"
#include "Res.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

using Titles = std::vector<std::string>;

static int failures = 0;

static Titles titles(const ItemPath &group, const ExplorerContext &ctx) {
    std::vector<ExplorerItem> items = listExplorerItems(group, ctx);
    sortExplorerItems(items);
    Titles out;
    for (const auto &i : items)
        out.push_back(i.title);
    return out;
}

static std::string join(const Titles &t) {
    std::string out;
    for (const std::string &s : t)
        out += (out.empty() ? "" : ", ") + s;
    return out;
}

static void expect(const char *what, const Titles &got, const Titles &want) {
    if (got != want) {
        std::printf("FAIL %s\n  got:  %s\n  want: %s\n", what, join(got).c_str(), join(want).c_str());
        ++failures;
    }
}

int main(int argc, char **argv) {
    if (argc < 3) {
        std::printf("usage: %s <planet_data dir> <launcher data dir>\n", argv[0]);
        return 2;
    }
    const std::string data = fromPath(std::filesystem::absolute(argv[1]));
    res::load(argv[2], argv[1]);
    res::setLanguage("US");
    ExplorerContext ctx;
    ctx.data_dir = data;

    // MainPage.png: players, scenario folders, definition packs
    Titles root = titles(ItemPath(data), ctx);
    root.erase(std::remove(root.begin(), root.end(), "Savegames"), root.end()); // not on the original CD
    expect("root", root, {"Joki", "Twonky", "Easy Worlds", "Far Worlds", "Hazard", "Knights", "Missions", "More Maps",
                          "Tutorial", "Worlds", "Hazard", "Knights", "Objects"});
    // MenuScenarioCastleDunkelfelsGreyedOutObjects.png: Easy Worlds sorted by title
    expect("easy", titles(ItemPath(data + "/Easy.c4f"), ctx),
           {"Gold Mine", "Minor Melee", "Monsterkill", "Settlement", "Shark Lake", "The Castle"});
    // tutorials: numbered icons keep their order
    expect("keyboard", titles(ItemPath(data + "/Tutorial.c4f", {"Keyboard.c4f"}), ctx),
           {"A Clonk", "More Clonks", "Air Travel", "Production Line", "Gold Mine", "Underground", "Acid Lake",
            "Wipf Rescue", "Arctic Ocean", "Volcanic"});
    expect("mouse", titles(ItemPath(data + "/Tutorial.c4f", {"Mouse.c4f"}), ctx),
           {"Settlement", "Goldmine", "Production", "Objects"});
    // MenuObjectHazard.png
    expect("hazard defs", titles(ItemPath(data + "/Hazard.c4d"), ctx),
           {"Aliens", "Control points", "Guard drone", "HazardClonk", "Items", "Vehicles", "Weapons"});

    std::printf(failures ? "%d failures\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
