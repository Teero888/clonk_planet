#pragma once

#include <QString>

// Frontend sound effects (WAVE files) with miniaudio: one audio engine for the launcher, created
// with the first sound and closed when the application quits. Silent without an audio device.
namespace SoundPlayer {
// Plays a sound file; a sound that is still playing starts over
void play(const QString &path);
}
