#include "SoundPlayer.h"

#include <QCoreApplication>
#include <QFile>
#include <map>

#include <miniaudio.h> // implementation: standard/src/MiniAudio.cpp

namespace {

enum class EngineState { None, Ready, Closed };
EngineState engine_state = EngineState::None;
ma_engine engine;
// Loaded sounds by file, nullptr if the file could not be loaded
std::map<QString, ma_sound *> sounds;

void closeEngine() {
    if (engine_state != EngineState::Ready)
        return;
    for (auto &entry : sounds) {
        if (entry.second) {
            ma_sound_uninit(entry.second);
            delete entry.second;
        }
    }
    sounds.clear();
    ma_engine_uninit(&engine);
    // no more sounds while quitting
    engine_state = EngineState::Closed;
}

bool openEngine() {
    if (engine_state != EngineState::None)
        return engine_state == EngineState::Ready;
    // no audio device: stay silent, do not try again
    engine_state = EngineState::Closed;
    if (!QCoreApplication::instance() || ma_engine_init(nullptr, &engine) != MA_SUCCESS)
        return false;
    engine_state = EngineState::Ready;
    // the launcher is never deleted: close the device before the process ends
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, &closeEngine);
    return true;
}

ma_sound *loadSound(const QString &path) {
    auto *sound = new ma_sound;
    // decoded up front (short WAVs); plain playback, no 3D sound or pitch
    const ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH;
#ifdef _WIN32
    const ma_result result = ma_sound_init_from_file_w(&engine, path.toStdWString().c_str(), flags, nullptr, nullptr, sound);
#else
    const ma_result result = ma_sound_init_from_file(&engine, QFile::encodeName(path).constData(), flags, nullptr, nullptr, sound);
#endif
    if (result != MA_SUCCESS) {
        delete sound;
        return nullptr;
    }
    return sound;
}

} // namespace

void SoundPlayer::play(const QString &path) {
    if (path.isEmpty() || !openEngine())
        return;
    auto it = sounds.find(path);
    if (it == sounds.end())
        it = sounds.emplace(path, loadSound(path)).first;
    if (!it->second)
        return;
    ma_sound_seek_to_pcm_frame(it->second, 0);
    ma_sound_start(it->second);
}
