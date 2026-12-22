// Starting a round: ExplorerDlg::OnStartClicked (0x413720) with its checks, the network start
// dialog or the join of a reference, the engine process, and after the round the error log
// (0x414b30) and the promotion of the participants (0x424b40).

#include "MainWindow.h"

#include "ClonkDialog.h"
#include "Edit.h"
#include "GroupEdit.h"
#include "GroupFile.h"
#include "Launcher.h"
#include "Help.h"
#include "Music.h"
#include "NetStartDialog.h"
#include "QuickStart.h"
#include "Network.h"
#include "Res.h"
#include "TextDoc.h"
#include "TreeView.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdio.h>

using namespace ui;
namespace fs = std::filesystem;

namespace {

std::string replaceFirst(std::string s, const std::string &what, const std::string &with) {
  const size_t i = s.find(what);
  if (i != std::string::npos)
    s.replace(i, what.size(), with);
  return s;
}

bool existsInData(const std::string &rel) {
  std::error_code ec;
  return fs::exists(fs::path(launcher::dataDir()) / rel, ec);
}

// Path below the data directory as the engine takes it (packed groups by their entries)
std::string relativePath(const ItemPath &p) {
  std::error_code ec;
  std::string rel = fs::relative(p.disk, launcher::dataDir(), ec).generic_string();
  if (ec || rel.empty())
    rel = p.disk;
  for (const std::string &sub : p.subs)
    rel += "/" + sub;
  return rel;
}

// QuickStartDlg 0x426a60: a new player file. Returns its name.
std::string createQuickPlayer(const std::string &name) {
  const std::string file = name + ".c4p";
  C4Group g;
  if (!g.loadFromMemory(res::binary(explorerType(T_Player).template_id)))
    return {};
  C4GroupWriter w;
  w.addFromGroup(g);
  w.setMaker(GroupEdit::maker());
  if (!w.writeToFile(joinPath(launcher::dataDir(), file), true))
    return {};
  const ItemPath path = ItemPath(launcher::dataDir()).child(file);
  TextDoc p(GroupEdit::readFile(path, "Player.txt"));
  p.set("Player", "Name", name);
  GroupEdit::writeFile(path, "Player.txt", p.toBytes());
  return file;
}

std::string enginePath() {
#ifdef _WIN32
  return (fs::path(launcher::baseDir()) / "clonk.exe").string();
#else
  return (fs::path(launcher::baseDir()) / "clonk").string();
#endif
}

} // namespace

bool MainWindow::isNetworkReference(const ExplorerItem *item) const {
  if (!item || item->type != T_Scenario)
    return false;
  NetReference ref;
  return Network::readReference(item->path, ref) && ref.reference;
}

bool MainWindow::validateStart(const ExplorerItem *scenario) {
  if (!scenario || scenario->type != T_Scenario) {
    clonkMessage(this, res::str(51136)); // "Select a scenario"
    return false;
  }
  C4Group grp;
  if (!GroupEdit::open(scenario->path, grp))
    return false;
  TextDoc s(grp.getFile("Scenario.txt"));

  if (!developer_view_ && !isNetworkReference(scenario)) {
    // the activated players that exist
    int players = 0;
    for (const std::string &m : launcher::splitList(launcher::cfg("Explorer\\Participants")))
      if (existsInData(m))
        ++players;
    if (players < 1) {
      clonkMessage(this, replaceFirst(res::str(51138), "%i", "1"));
      return false;
    }
    const int max_players = s.getInt("Head", "MaxPlayer", 0);
    if (max_players > 0 && players > max_players) {
      clonkMessage(this, replaceFirst(res::str(51141), "%i", std::to_string(max_players)));
      return false;
    }
  }

  // the password of a mission series, gained in its earlier missions
  const std::string mission = s.get("Head", "MissionAccess");
  if (!mission.empty() && !isModule(launcher::splitList(launcher::cfg("General\\MissionAccess")), mission)) {
    clonkMessage(this, res::str(51117));
    return false;
  }

  // unregistered: only scenarios with [Head] Access
  if (!launcher::registered() && !scenario->scenario_access) {
    clonkMessage(this, res::str(51121));
    return false;
  }

  // the object definitions it needs
  if (!s.getInt("Definitions", "LocalOnly")) {
    std::string missing;
    for (int i = 1; i <= 10; ++i) {
      std::string d = s.get("Definitions", "Definition" + std::to_string(i));
      if (d.empty())
        continue;
      std::replace(d.begin(), d.end(), '\\', '/');
      if (!existsInData(d))
        missing += (missing.empty() ? "" : "\n") + d;
    }
    if (!missing.empty()) {
      clonkMessage(this, replaceFirst(res::str(51123), "%s", missing));
      return false;
    }
  }
  return true;
}

void MainWindow::startGame() {
  if (game_running_)
    return;
  ExplorerItem *scenario = selectedItem();
  if (!validateStart(scenario))
    return;

  // network: the join of a reference, or the start dialog of a network game
  std::vector<std::string> extra;
  if (isNetworkReference(scenario)) {
    NetReference ref;
    Network::readReference(scenario->path, ref);
    if (const int msg = Network::joinCheck(ref, developer_view_)) {
      clonkMessage(this, res::str(msg));
      return;
    }
    extra = Network::engineArgs();
  } else if (launcher::cfg("Network\\Active", "0") == "1") {
    if (!runNetStartDialog(this, extra))
      return;
  }
  launcher::saveConfig();

  // the scenario, the activated players, the activated definition packs
  std::vector<std::string> args{relativePath(scenario->path)};
  for (const std::string &m : launcher::splitList(launcher::cfg("Explorer\\Participants")))
    if (existsInData(m))
      args.push_back(m);
  if (tree_)
    for (const auto &it : tree_->roots()) {
      const ExplorerItem *e = explorerItem(it.get());
      if (e && e->type == T_Definition && e->activatable && e->activated)
        args.push_back(relativePath(e->path));
    }
  args.insert(args.end(), extra.begin(), extra.end());
  runEngine(args);
}

void MainWindow::showQuickStart() {
  if (!QuickStartDialog::enabled())
    return;
  QuickStartDialog dlg(this);
  dlg.onStart = [this](const ItemPath &scenario, int max_players) { startQuickGame(scenario, max_players); };
  quick_start_ = &dlg;
  dlg.exec();
  quick_start_ = nullptr;
}

void MainWindow::startQuickGame(const ItemPath &scenario, int max_players) {
  if (game_running_)
    return;
  // the first two player files; without any, the players of the original's names are made
  std::vector<std::string> players;
  for (const std::string &n : GroupEdit::listDirectory(launcher::dataDir()))
    if (endsWithNoCase(n, ".c4p"))
      players.push_back(n);
  std::vector<std::string> args{relativePath(scenario)};
  for (int i = 0; i < (max_players > 1 ? 2 : 1); ++i) {
    std::string name = i < (int)players.size() ? players[(size_t)i] : std::string();
    if (name.empty())
      name = createQuickPlayer(i == 0 ? "Twonky" : "Joki");
    if (!name.empty())
      args.push_back(name);
  }
  // Explorer\\Definitions becomes Objects.c4d, the network is off
  launcher::setCfg("Explorer\\Definitions", "Objects.c4d");
  launcher::setCfg("Network\\Active", "0");
  launcher::saveConfig();
  if (existsInData("Objects.c4d"))
    args.push_back("Objects.c4d");
  runEngine(args);
}

void MainWindow::runEngine(const std::vector<std::string> &args) {
  const std::string engine = enginePath();
  printf("Launching Game: %s", engine.c_str());
  for (const std::string &a : args)
    printf(" %s", a.c_str());
  printf("\n");
  fflush(stdout);

  if (net_)
    net_->pause();
  game_running_ = true;
  music::stop();
  help::quit();
  if (quick_start_)
    quick_start_->setHidden(true);
  setHidden(true);
  if (!App::startProcess(engine, args, launcher::dataDir(), [this](int code) { gameFinished(code); })) {
    showAfterGame();
    // the original shows the path it could not run
    clonkMessage(messageOwner(), engine);
  }
}

void MainWindow::showAfterGame() {
  game_running_ = false;
  setHidden(false);
  if (quick_start_)
    quick_start_->setHidden(false);
  music::update();
  if (net_)
    net_->resume();
}

void MainWindow::gameFinished(int exit_code) {
  showAfterGame();
  // exit code 1: errors during the round
  if (exit_code == 1)
    showRoundLog();
  evaluatePlayers();
  // player statistics and the like changed
  refreshTree();
}

std::string MainWindow::playerRankName(int rank) {
  // C4RankSystem with the launcher's ranks (0x411d92: PlayerRanks, default names 51401)
  if (rank < 0)
    return {};
  const std::vector<std::string> defaults = splitString(res::str(51401), '|');
  // ranks not in the configuration yet get the default names
  char key[32];
  for (size_t i = 0; i < defaults.size(); ++i) {
    snprintf(key, sizeof key, "PlayerRanks\\Rank%03d", (int)i + 1);
    if (launcher::cfg(key).empty())
      launcher::setCfg(key, defaults[i]);
  }
  snprintf(key, sizeof key, "PlayerRanks\\Rank%03d", rank + 1);
  return launcher::cfg(key);
}

void MainWindow::evaluatePlayers() {
  // a participant with enough points for the next rank is promoted (EvaluationDlg, IDD 3024)
  for (const std::string &m : launcher::splitList(launcher::cfg("Explorer\\Participants"))) {
    const ItemPath path((fs::path(launcher::dataDir()) / m).string());
    C4Group grp;
    if (!GroupEdit::open(path, grp))
      continue;
    TextDoc p(grp.getFile("Player.txt"));
    const int rank = p.getInt("Player", "Rank");
    const int score = p.getInt("Player", "Score");
    const std::string next_name = playerRankName(rank + 1);
    // C4RankSystem::Experience: rank^1.5 * 200
    if (next_name.empty() || (int)(std::pow(rank + 1, 1.5) * 200) > score)
      continue;
    ClonkDialog dlg(3024, messageOwner());
    dlg.setTitle(res::str(50516));
    std::string text = res::str(51125);
    text = replaceFirst(text, "%s", p.get("Player", "Name"));
    text = replaceFirst(text, "%i", std::to_string(score));
    text = replaceFirst(text, "%s", next_name);
    dlg.item(2358)->setText(text);
    dlg.item(IDOK)->setText(res::controlText(3024, IDOK));
    dlg.item(2274)->setText(res::controlText(3024, 2274));
    Edit *comment = dlg.item<Edit>(2110);
    if (comment) {
      comment->setLimitText(100);
      comment->setText(p.get("Player", "Comment"));
    }
    dlg.onOk = [&dlg] { dlg.endModal(IDOK); };
    dlg.onCancel = [&dlg] { dlg.endModal(IDCANCEL); };
    if (dlg.exec() != IDOK)
      continue;
    p.setInt("Player", "Rank", rank + 1);
    p.set("Player", "RankName", next_name);
    if (comment)
      p.set("Player", "Comment", comment->text());
    GroupEdit::writeFile(path, "Player.txt", p.toBytes());
  }
}

void MainWindow::showRoundLog() {
  std::ifstream f(fs::path(launcher::dataDir()) / "Clonk4.log", std::ios::binary);
  if (!f)
    return;
  // the log is Windows-1252 with CR LF
  std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::string log;
  for (unsigned char ch : raw) {
    if (ch < 0x80) {
      log += (char)ch;
    } else {
      // Latin-1 range as UTF-8 (the engine's messages are English or German)
      log += (char)(0xC0 | (ch >> 6));
      log += (char)(0x80 | (ch & 0x3F));
    }
  }
  // LogDlg::OnInitDialog
  ClonkDialog dlg(3007, messageOwner());
  dlg.setTitle(res::str(50515)); // "Error"
  dlg.item(IDOK)->setText(res::controlText(3007, IDOK));
  dlg.item(2296)->setText(res::controlText(3007, 2296));
  dlg.item(2145)->setText(log);
  dlg.onOk = [&dlg] { dlg.endModal(IDOK); };
  dlg.onCancel = [&dlg] { dlg.endModal(IDCANCEL); };
  dlg.exec();
}
