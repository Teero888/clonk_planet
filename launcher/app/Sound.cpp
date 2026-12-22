#include "Sound.h"

#include "Launcher.h"
#include "Res.h"
#include "Window.h"

#include <map>
#include <memory>

#include <miniaudio.h> // implementation: standard/src/MiniAudio.cpp

namespace sound {

namespace {

enum class EngineState { None, Ready, Closed };
EngineState engine_state = EngineState::None;
ma_engine engine;
// Loaded sounds by file, null if the file could not be loaded
std::map<std::string, std::unique_ptr<ma_sound>> sounds;

bool openEngine() {
  if (engine_state != EngineState::None)
    return engine_state == EngineState::Ready;
  // no audio device: stay silent, do not try again
  engine_state = EngineState::Closed;
  if (ma_engine_init(nullptr, &engine) != MA_SUCCESS)
    return false;
  engine_state = EngineState::Ready;
  return true;
}

std::unique_ptr<ma_sound> loadSound(const std::string &path) {
  auto s = std::make_unique<ma_sound>();
  // decoded up front (short WAVs); plain playback, no 3D sound or pitch
  const ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH;
  if (ma_sound_init_from_file(&engine, path.c_str(), flags, nullptr, nullptr, s.get()) != MA_SUCCESS)
    return nullptr;
  return s;
}

} // namespace

void play(const std::string &path) {
  if (path.empty() || ui::App::offscreen() || !openEngine())
    return;
  auto it = sounds.find(path);
  if (it == sounds.end())
    it = sounds.emplace(path, loadSound(path)).first;
  if (!it->second)
    return;
  ma_sound_seek_to_pcm_frame(it->second.get(), 0);
  ma_sound_start(it->second.get());
}

void playWave(int id) {
  if (launcher::cfg("Sound\\FESamples", "1") != "0")
    play(res::path("wave", id));
}

void shutdown() {
  if (engine_state != EngineState::Ready)
    return;
  for (auto &entry : sounds)
    if (entry.second)
      ma_sound_uninit(entry.second.get());
  sounds.clear();
  ma_engine_uninit(&engine);
  // no more sounds while quitting
  engine_state = EngineState::Closed;
}

} // namespace sound
