/* The frontend music: Frontend.mid of Music.c4g, looping while the launcher is shown
   (Sound\FEMusic). */

#pragma once

namespace music {

// Starts the music if it is on in the configuration, else stops it
void update();
// Stops it and closes the audio device (during a game, at the end)
void stop();

} // namespace music
