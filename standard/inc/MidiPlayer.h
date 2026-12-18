/* General MIDI music in-process, with Windows' General MIDI instruments (gm.dls) like the original
   game: on Windows the system's synthesizer plays the songs, elsewhere TinySoundFont renders them
   with a gm.dls the player copies next to the executable and miniaudio plays them. Used by the
   engine (C4MusicSystem) and the launcher (frontend music). */

#pragma once

#include <memory>
#include <stddef.h>
#include <string>

class MidiPlayer {
public:
  MidiPlayer();
  ~MidiPlayer(); // Close()
  MidiPlayer(const MidiPlayer &) = delete;
  MidiPlayer &operator=(const MidiPlayer &) = delete;

  // Loads the instruments of a DLS collection (gm.dls, 3 MB of samples) unless they are loaded.
  // Windows: does nothing, the system's synthesizer has them.
  void Open(const std::string &instruments);
  // Stops the music, closes the audio device or synthesizer and frees the instruments.
  void Close();

  // Play() can work: the instruments are loaded and the audio device or synthesizer did not fail.
  bool Ready();

  // Plays a song (Standard MIDI File, the data is not kept) from the start, replacing the current
  // one. loop: start over at the end, otherwise Finished() reports the end. Fails if the data is no
  // MIDI file, there are no instruments or there is no audio device or synthesizer.
  bool Play(const void *data, size_t size, bool loop);
  // Stops the music.
  void Stop();
  // A song that does not loop has played to its end and its last notes have faded.
  bool Finished();

  // The functions above are to be called from one thread: the audio callback (Windows: the
  // sequencer thread) runs on its own and only shares the state behind a mutex.

  struct State; // internal

private:
  std::unique_ptr<State> state;
};
