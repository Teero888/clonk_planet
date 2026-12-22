/* Frontend sound effects (WAVE files) with miniaudio: one audio engine, opened with the first
   sound. Silent without an audio device and in offscreen renders. */

#pragma once

#include <string>

namespace sound {

// Plays a sound file; a sound that is still playing starts over
void play(const std::string &path);
// CSoundResource::Play (0x429220): a frontend wave resource if Sound\FESamples is on
void playWave(int id);
// Closes the audio device (before the program ends)
void shutdown();

} // namespace sound
