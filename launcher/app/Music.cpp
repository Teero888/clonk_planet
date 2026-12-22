#include "Music.h"

#include "GroupEdit.h"
#include "GroupFile.h"
#include "Launcher.h"
#include "MidiPlayer.h"
#include "TextDoc.h"

#include <vector>

namespace music {

namespace {

MidiPlayer &player() {
  static MidiPlayer p;
  return p;
}
bool playing = false;

std::vector<uint8_t> frontendSong() {
  C4Group grp;
  if (!GroupEdit::open(ItemPath(joinPath(launcher::dataDir(), "Music.c4g")), grp))
    return {};
  // the second one is of older versions
  for (const char *name : {"Frontend.mid", "Frontend Old.mid"}) {
    std::vector<uint8_t> song = grp.getFile(name);
    if (!song.empty())
      return song;
  }
  return {};
}

} // namespace

void update() {
  if (launcher::cfg("Sound\\FEMusic", "1") != "1") {
    stop();
    return;
  }
  if (playing)
    return;
  const std::vector<uint8_t> song = frontendSong();
  if (song.empty())
    return;
  // Windows' instruments, copied next to the game by the player (Windows: the system has them)
  player().Open(joinPath(launcher::dataDir(), "gm.dls"));
  playing = player().Play(song.data(), song.size(), true);
}

void stop() {
  player().Close();
  playing = false;
}

} // namespace music
