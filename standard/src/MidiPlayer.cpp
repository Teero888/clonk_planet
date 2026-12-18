/* General MIDI music, in-process, with the instruments the original game played its songs with: it
   sent them through MCI to the Microsoft GS Wavetable Synth, whose instruments are Windows' General
   MIDI collection gm.dls.

   - Windows: the songs go to that synthesizer (winmm, the MIDI mapper). A thread sends their
     messages on time.
   - Elsewhere: TinySoundFont renders them with a copy of gm.dls next to the executable, which the
     player brings from a Windows installation (C:\Windows\System32\drivers\gm.dls): it is
     Microsoft's to distribute, not ours. All of its instruments are loaded once (3 MB of samples),
     miniaudio plays what the synthesizer renders.

   TinyMidiLoader reads the songs for both. */

#include <MidiPlayer.h>

#include <mutex>
#include <stdio.h>

#define TML_IMPLEMENTATION
#include <external/tml.h>

#ifdef _WIN32
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <windows.h>
#include <mmsystem.h>
#else
// Modified to read DLS instrument collections, for the modulators and to keep the samples as 16-bit
#define TSF_IMPLEMENTATION
#include <external/tsf.h>

#include <external/miniaudio.h> // implementation: MiniAudio.cpp
#endif

#ifdef _WIN32
// The synthesizer's notes still sounding after the end of a song: Finished() waits for them
static const double MidiFadeOutTime = 1500; // ms
#else
// Notes still sounding this long after the end of a song (hanging notes, held pedal) do not keep
// Finished() from reporting the end
static const double MidiFadeOutTime = 3000; // ms
#endif

struct MidiPlayer::State {
  tml_message *song = nullptr;
  tml_message *next = nullptr; // the first message not sent yet
  unsigned length = 0;         // time of the last message (end of track, ms)
  bool loop = false;

  // Sends the messages that are due at position (song time, ms): a looping song starts over after
  // its last one, position goes back by its length then
  template <typename Send> void Advance(double &position, Send send) {
    for (;;) {
      for (; next && next->time <= position; next = next->next)
        send(next);
      if (next || !loop || !length)
        return;
      next = song;
      position -= length;
    }
  }

#ifdef _WIN32
  // The synthesizer, opened with the first song
  HMIDIOUT out = nullptr;
  bool out_failed = false;
  // The sequencer: owns song and next while it runs
  std::thread thread;
  std::mutex mutex; // guards quit
  std::condition_variable wake;
  bool quit = false;
  std::atomic<bool> finished{false};

  void Send(DWORD message) { midiOutShortMsg(out, message); }
  void ResetChannels();
  void Sequence();
  void StopSequence();
#else
  // Guards everything the audio callback uses
  std::mutex mutex;
  // The instruments of gm.dls, nullptr if it could not be read
  tsf *synth = nullptr;
  std::string file;
  // Playback (audio callback)
  double position = 0;      // song time (ms)
  bool start = false;       // set up the channels before the first message
  bool finished = false;    // see Finished()
  unsigned synth_rate = 0;  // output sample rate the synth is set up for
  // Audio device: owner thread only
  ma_device device;
  bool device_open = false;
  bool device_failed = false;

  void Render(float *out, unsigned frames, unsigned rate);
#endif
};

#ifdef _WIN32

// Windows: the system's synthesizer ------------------------------------------------------------

static DWORD ShortMessage(const tml_message *msg) {
  const DWORD status = msg->type | msg->channel;
  switch (msg->type) {
  case TML_NOTE_OFF:
  case TML_NOTE_ON:
    return status | (DWORD)(unsigned char)msg->key << 8 | (DWORD)(unsigned char)msg->velocity << 16;
  case TML_KEY_PRESSURE:
    return status | (DWORD)(unsigned char)msg->key << 8 | (DWORD)(unsigned char)msg->key_pressure << 16;
  case TML_CONTROL_CHANGE:
    return status | (DWORD)(unsigned char)msg->control << 8 | (DWORD)(unsigned char)msg->control_value << 16;
  case TML_PROGRAM_CHANGE:
    return status | (DWORD)(unsigned char)msg->program << 8;
  case TML_CHANNEL_PRESSURE:
    return status | (DWORD)(unsigned char)msg->channel_pressure << 8;
  case TML_PITCH_BEND:
    return status | (DWORD)(msg->pitch_bend & 0x7F) << 8 | (DWORD)(msg->pitch_bend >> 7 & 0x7F) << 16;
  }
  return 0; // meta events (tempo, text) are not sent
}

// Channel setup at the start of a song, as the synthesizer starts: what the last song set goes
void MidiPlayer::State::ResetChannels() {
  auto control = [this](int channel, int controller, int value) { Send(0xB0 | channel | controller << 8 | value << 16); };
  for (int channel = 0; channel < 16; channel++) {
    control(channel, TML_ALL_SOUND_OFF, 0);
    control(channel, TML_ALL_CTRL_OFF, 0); // expression, pitch wheel, pedals, modulation
    control(channel, TML_BANK_SELECT_MSB, 0);
    control(channel, TML_BANK_SELECT_LSB, 0);
    Send(0xC0 | channel); // program 0 (channel 10: the standard drum kit)
    control(channel, TML_VOLUME_MSB, 100);
    control(channel, TML_PAN_MSB, 64);
    // Pitch bend range 2 semitones
    control(channel, TML_RPN_MSB, 0);
    control(channel, TML_RPN_LSB, 0);
    control(channel, TML_DATA_ENTRY_MSB, 2);
    control(channel, TML_DATA_ENTRY_LSB, 0);
    control(channel, TML_RPN_MSB, 127);
    control(channel, TML_RPN_LSB, 127);
  }
}

// Sequencer thread: sends the messages of the song when they are due
void MidiPlayer::State::Sequence() {
  using Clock = std::chrono::steady_clock;
  using Ms = std::chrono::duration<double, std::milli>;
  timeBeginPeriod(1); // waits to the millisecond, not to the default timer's 16
  Clock::time_point origin = Clock::now(); // when the song started (last started over)
  std::unique_lock<std::mutex> lock(mutex);
  while (!quit) {
    double position = Ms(Clock::now() - origin).count();
    const double before = position;
    Advance(position, [this](const tml_message *msg) {
      if (DWORD message = ShortMessage(msg))
        Send(message);
    });
    origin += std::chrono::duration_cast<Clock::duration>(Ms(before - position));
    // Wait for the next message, or for the last notes to fade
    double until;
    if (next)
      until = next->time;
    else if (finished)
      until = 1e9; // until Stop()
    else if (position >= length + MidiFadeOutTime) {
      finished = true;
      continue;
    } else
      until = length + MidiFadeOutTime;
    wake.wait_until(lock, origin + std::chrono::duration_cast<Clock::duration>(Ms(until)), [this] { return quit; });
  }
  lock.unlock();
  timeEndPeriod(1);
}

void MidiPlayer::State::StopSequence() {
  if (thread.joinable()) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      quit = true;
    }
    wake.notify_one();
    thread.join();
    quit = false;
  }
  if (out)
    midiOutReset(out); // notes off on all channels
  if (song)
    tml_free(song);
  song = next = nullptr;
  finished = false;
}

MidiPlayer::MidiPlayer() : state(std::make_unique<State>()) {}

MidiPlayer::~MidiPlayer() { Close(); }

// The synthesizer has its own instruments
void MidiPlayer::Open(const std::string &) {}

bool MidiPlayer::Ready() { return !state->out_failed; }

void MidiPlayer::Close() {
  state->StopSequence();
  if (state->out)
    midiOutClose(state->out);
  state->out = nullptr;
  state->out_failed = false;
}

bool MidiPlayer::Play(const void *data, size_t size, bool loop) {
  if (!data || !size)
    return false;
  tml_message *song = tml_load_memory(data, (int)size);
  if (!song)
    return false;
  state->StopSequence();
  if (!state->out && !state->out_failed && midiOutOpen(&state->out, MIDI_MAPPER, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
    // No synthesizer: do not try again with every song
    fprintf(stderr, "Midi: Could not open the MIDI synthesizer\n");
    state->out = nullptr;
    state->out_failed = true;
  }
  if (!state->out) {
    tml_free(song);
    return false;
  }
  state->ResetChannels();
  state->song = state->next = song;
  tml_get_info(song, nullptr, nullptr, nullptr, nullptr, &state->length);
  state->loop = loop;
  state->thread = std::thread(&State::Sequence, state.get());
  return true;
}

void MidiPlayer::Stop() { state->StopSequence(); }

bool MidiPlayer::Finished() { return state->finished; }

#else

// Elsewhere: TinySoundFont with gm.dls ----------------------------------------------------------

static void SendMidiMessage(tsf *synth, const tml_message *msg) {
  switch (msg->type) {
  case TML_PROGRAM_CHANGE:
    // MIDI channel 10 plays the drum kits
    tsf_channel_set_presetnumber(synth, msg->channel, msg->program, msg->channel == 9);
    break;
  case TML_NOTE_ON:
    tsf_channel_note_on(synth, msg->channel, msg->key, msg->velocity / 127.0f);
    break;
  case TML_NOTE_OFF:
    tsf_channel_note_off(synth, msg->channel, msg->key);
    break;
  case TML_PITCH_BEND:
    tsf_channel_set_pitchwheel(synth, msg->channel, msg->pitch_bend);
    break;
  case TML_CONTROL_CHANGE:
    tsf_channel_midi_control(synth, msg->channel, msg->control, msg->control_value);
    break;
  }
}

// Channel setup at the start of a song
static void ResetChannels(tsf *synth) {
  tsf_reset(synth);
  // Channel 10 starts with the standard drum kit
  tsf_channel_set_presetnumber(synth, 9, 0, 1);
}

void MidiPlayer::State::Render(float *out, unsigned frames, unsigned rate) {
  std::lock_guard<std::mutex> lock(mutex);
  // Nothing to play: silence (miniaudio clears the buffer)
  if (!synth || !song)
    return;
  if (synth_rate != rate) {
    tsf_set_output(synth, TSF_STEREO_INTERLEAVED, (int)rate, 0);
    synth_rate = rate;
  }
  if (start) {
    ResetChannels(synth);
    start = false;
  }
  // Render in small blocks so that the messages keep their timing
  while (frames) {
    Advance(position, [this](const tml_message *msg) { SendMidiMessage(synth, msg); });
    // The song is over once its last notes have faded
    if (!next && !loop && !finished)
      if (!tsf_active_voice_count(synth) || position > length + MidiFadeOutTime)
        finished = true;
    unsigned block = frames < TSF_RENDER_EFFECTSAMPLEBLOCK ? frames : TSF_RENDER_EFFECTSAMPLEBLOCK;
    tsf_render_float(synth, out, (int)block, 0);
    out += block * 2;
    frames -= block;
    position += block * 1000.0 / rate;
  }
}

static void MidiDataCallback(ma_device *device, void *output, const void * /*input*/, ma_uint32 frames) {
  static_cast<MidiPlayer::State *>(device->pUserData)->Render(static_cast<float *>(output), frames, device->sampleRate);
}

MidiPlayer::MidiPlayer() : state(std::make_unique<State>()) {}

MidiPlayer::~MidiPlayer() { Close(); }

void MidiPlayer::Open(const std::string &instruments) {
  if (state->synth && state->file == instruments)
    return;
  // A few ms: the file is read and converted at once
  tsf *synth = tsf_load_dls_filename(instruments.c_str());
  if (!synth)
    fprintf(stderr,
            "Midi: Could not read the instruments %s. For music, copy gm.dls from a Windows installation "
            "(C:\\Windows\\System32\\drivers\\gm.dls) there.\n",
            instruments.c_str());
  tsf *last;
  {
    std::lock_guard<std::mutex> lock(state->mutex);
    last = state->synth;
    state->synth = synth;
    state->file = instruments;
    state->synth_rate = 0;
    state->start = true;
  }
  tsf_close(last);
}

bool MidiPlayer::Ready() {
  std::lock_guard<std::mutex> lock(state->mutex);
  return state->synth && !state->device_failed;
}

void MidiPlayer::Close() {
  // Closing the device waits for the callback to return
  if (state->device_open)
    ma_device_uninit(&state->device);
  state->device_open = false;
  state->device_failed = false;
  Stop();
  tsf_close(state->synth);
  state->synth = nullptr;
  state->file.clear();
}

bool MidiPlayer::Play(const void *data, size_t size, bool loop) {
  if (!data || !size || !Ready())
    return false;
  tml_message *song = tml_load_memory(data, (int)size);
  if (!song)
    return false;
  unsigned length = 0;
  tml_get_info(song, nullptr, nullptr, nullptr, nullptr, &length);
  tml_message *last;
  {
    std::lock_guard<std::mutex> lock(state->mutex);
    last = state->song;
    state->song = state->next = song;
    state->position = 0;
    state->length = length;
    state->loop = loop;
    state->start = true;
    state->finished = false;
  }
  if (last)
    tml_free(last);
  if (state->device_open)
    return ma_device_start(&state->device) == MA_SUCCESS;
  ma_device_config config = ma_device_config_init(ma_device_type_playback);
  config.playback.format = ma_format_f32;
  config.playback.channels = 2;
  config.sampleRate = 0; // the device's own rate, the synth renders at any rate
  config.dataCallback = MidiDataCallback;
  config.pUserData = state.get();
  if (ma_device_init(nullptr, &config, &state->device) != MA_SUCCESS) {
    // No device: do not try again with every song
    fprintf(stderr, "Midi: Could not open the audio device\n");
    state->device_failed = true;
    Stop();
    return false;
  }
  state->device_open = true;
  return ma_device_start(&state->device) == MA_SUCCESS;
}

void MidiPlayer::Stop() {
  // Waits for the callback to return
  if (state->device_open)
    ma_device_stop(&state->device);
  tml_message *last;
  {
    std::lock_guard<std::mutex> lock(state->mutex);
    last = state->song;
    state->song = state->next = nullptr;
    state->finished = false;
  }
  if (last)
    tml_free(last);
}

bool MidiPlayer::Finished() {
  std::lock_guard<std::mutex> lock(state->mutex);
  return state->finished;
}

#endif
