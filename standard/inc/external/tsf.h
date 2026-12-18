/* TinySoundFont - v0.9 - SoundFont2 synthesizer - https://github.com/schellingb/TinySoundFont
                                     no warranty implied; use at your own risk

   Modified for Clonk Planet (MidiPlayer.cpp plays the game's music with Windows' gm.dls):
   - tsf_load_dls_filename / tsf_load_dls_memory: DLS level 1 and 2 instrument collections, read like
     FluidSynth 2.6 does (articulations become SF2 generators and modulators)
   - samples are kept as 16-bit (half the memory of float, SoundFont and DLS samples are 16-bit)
   - tsf_decode_ogg leaves the buffer to the caller when it fails (it freed it, but not always)
   - SoundFont modulators, following FluidSynth 2.x (the SF2 default modulators included):
     they are evaluated when a note starts, each voice keeps its own copy of the region
   - velocity, attenuation, MIDI volume/expression, the filter Q and the volume envelope's
     decay and release (96 dB in their time, not 80) follow FluidSynth
     (the EMU factor of 0.4 on attenuation generators, 40*log10 curves, the -3 dB Q offset)
   - the reverb send of each voice (generator and modulators) goes to tsf.reverbInput if it is set:
     the caller runs a reverb on it
   Do this:
      #define TSF_IMPLEMENTATION
   before you include this file in *one* C or C++ file to create the implementation.
   // i.e. it should look like this:
   #include ...
   #include ...
   #define TSF_IMPLEMENTATION
   #include "tsf.h"

   [OPTIONAL] #define TSF_NO_STDIO to remove stdio dependency
   [OPTIONAL] #define TSF_MALLOC, TSF_REALLOC, and TSF_FREE to avoid stdlib.h
   [OPTIONAL] #define TSF_MEMCPY, TSF_MEMSET to avoid string.h
   [OPTIONAL] #define TSF_POW, TSF_POWF, TSF_EXPF, TSF_LOG, TSF_TAN, TSF_LOG10, TSF_SQRT to avoid math.h

   NOT YET IMPLEMENTED
     - Support for ChorusEffectsSend and ReverbEffectsSend generators
     - Better low-pass filter without lowering performance too much
     - Support for modulators

   LICENSE (MIT)

   Copyright (C) 2017-2025 Bernhard Schelling
   Based on SFZero, Copyright (C) 2012 Steve Folta (https://github.com/stevefolta/SFZero)

   Permission is hereby granted, free of charge, to any person obtaining a copy of this
   software and associated documentation files (the "Software"), to deal in the Software
   without restriction, including without limitation the rights to use, copy, modify, merge,
   publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons
   to whom the Software is furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in all
   copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
   INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR
   PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
   LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE
   USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#ifndef TSF_INCLUDE_TSF_INL
#define TSF_INCLUDE_TSF_INL

#ifdef __cplusplus
extern "C" {
#  define CPP_DEFAULT0 = 0
#else
#  define CPP_DEFAULT0
#endif

//define this if you want the API functions to be static
#ifdef TSF_STATIC
#define TSFDEF static
#else
#define TSFDEF extern
#endif

// The load functions will return a pointer to a struct tsf which all functions
// thereafter take as the first parameter.
// On error the tsf_load* functions will return NULL most likely due to invalid
// data (or if the file did not exist in tsf_load_filename).
typedef struct tsf tsf;

#ifndef TSF_NO_STDIO
// Directly load a SoundFont from a .sf2 file path
TSFDEF tsf* tsf_load_filename(const char* filename);
#endif

// Load a SoundFont from a block of memory
TSFDEF tsf* tsf_load_memory(const void* buffer, int size);

// Load a DLS instrument collection (Downloadable Sounds level 1 or 2, like Windows' gm.dls)
#ifndef TSF_NO_STDIO
TSFDEF tsf* tsf_load_dls_filename(const char* filename);
#endif
TSFDEF tsf* tsf_load_dls_memory(const void* buffer, int size);

// Stream structure for the generic loading
struct tsf_stream
{
	// Custom data given to the functions as the first parameter
	void* data;

	// Function pointer will be called to read 'size' bytes into ptr (returns number of read bytes)
	int (*read)(void* data, void* ptr, unsigned int size);

	// Function pointer will be called to skip ahead over 'count' bytes (returns 1 on success, 0 on error)
	int (*skip)(void* data, unsigned int count);
};

// Generic SoundFont loading method using the stream structure above
TSFDEF tsf* tsf_load(struct tsf_stream* stream);

// Copy a tsf instance from an existing one, use tsf_close to close it as well.
// All copied tsf instances and their original instance are linked, and share the underlying soundfont.
// This allows loading a soundfont only once, but using it for multiple independent playbacks.
// (This function isn't thread-safe without locking.)
TSFDEF tsf* tsf_copy(tsf* f);

// Free the memory related to this tsf instance
TSFDEF void tsf_close(tsf* f);

// Stop all playing notes immediately and reset all channel parameters
TSFDEF void tsf_reset(tsf* f);

// Returns the preset index from a bank and preset number, or -1 if it does not exist in the loaded SoundFont
TSFDEF int tsf_get_presetindex(const tsf* f, int bank, int preset_number);

// Returns the number of presets in the loaded SoundFont
TSFDEF int tsf_get_presetcount(const tsf* f);

// Returns the name of a preset index >= 0 and < tsf_get_presetcount()
TSFDEF const char* tsf_get_presetname(const tsf* f, int preset_index);

// Returns the name of a preset by bank and preset number
TSFDEF const char* tsf_bank_get_presetname(const tsf* f, int bank, int preset_number);

// Supported output modes by the render methods
enum TSFOutputMode
{
	// Two channels with single left/right samples one after another
	TSF_STEREO_INTERLEAVED,
	// Two channels with all samples for the left channel first then right
	TSF_STEREO_UNWEAVED,
	// A single channel (stereo instruments are mixed into center)
	TSF_MONO
};

// Thread safety:
//
// 1. Rendering / voices:
//
// Your audio output which calls the tsf_render* functions will most likely
// run on a different thread than where the playback tsf_note* functions
// are called. In which case some sort of concurrency control like a
// mutex needs to be used so they are not called at the same time.
// Alternatively, you can pre-allocate a maximum number of voices that can
// play simultaneously by calling tsf_set_max_voices after loading.
// That way memory re-allocation will not happen during tsf_note_on and
// TSF should become mostly thread safe.
// There is a theoretical chance that ending notes would negatively influence
// a voice that is rendering at the time but it is hard to say.
// Also be aware, this has not been tested much.
//
// 2. Channels:
//
// Calls to tsf_channel_set_... functions may allocate new channels
// if no channel with that number was previously used. Make sure to
// create all channels at the beginning as required if you call tsf_render*
// from a different thread.

// Setup the parameters for the voice render methods
//   outputmode: if mono or stereo and how stereo channel data is ordered
//   samplerate: the number of samples per second (output frequency)
//   global_gain_db: volume gain in decibels (>0 means higher, <0 means lower)
TSFDEF void tsf_set_output(tsf* f, enum TSFOutputMode outputmode, int samplerate, float global_gain_db CPP_DEFAULT0);

// Set the global gain as a volume factor
//   global_gain: the desired volume where 1.0 is 100%
TSFDEF void tsf_set_volume(tsf* f, float global_gain);

// Set the maximum number of voices to play simultaneously
// Depending on the soundfond, one note can cause many new voices to be started,
// so don't keep this number too low or otherwise sounds may not play.
//   max_voices: maximum number to pre-allocate and set the limit to
//   (tsf_set_max_voices returns 0 if allocation failed, otherwise 1)
TSFDEF int tsf_set_max_voices(tsf* f, int max_voices);

// Start playing a note
//   preset_index: preset index >= 0 and < tsf_get_presetcount()
//   key: note value between 0 and 127 (60 being middle C)
//   vel: velocity as a float between 0.0 (equal to note off) and 1.0 (full)
//   bank: instrument bank number (alternative to preset_index)
//   preset_number: preset number (alternative to preset_index)
//   (tsf_note_on returns 0 if the allocation of a new voice failed, otherwise 1)
//   (tsf_bank_note_on returns 0 if preset does not exist or allocation failed, otherwise 1)
TSFDEF int tsf_note_on(tsf* f, int preset_index, int key, float vel);
TSFDEF int tsf_bank_note_on(tsf* f, int bank, int preset_number, int key, float vel);

// Stop playing a note
//   (bank_note_off returns 0 if preset does not exist, otherwise 1)
TSFDEF void tsf_note_off(tsf* f, int preset_index, int key);
TSFDEF int  tsf_bank_note_off(tsf* f, int bank, int preset_number, int key);

// Stop playing all notes (end with sustain and release)
TSFDEF void tsf_note_off_all(tsf* f);

// Returns the number of active voices
TSFDEF int tsf_active_voice_count(tsf* f);

// Render output samples into a buffer
// You can either render as signed 16-bit values (tsf_render_short) or
// as 32-bit float values (tsf_render_float)
//   buffer: target buffer of size samples * output_channels * sizeof(type)
//   samples: number of samples to render
//   flag_mixing: if 0 clear the buffer first, otherwise mix into existing data
TSFDEF void tsf_render_short(tsf* f, short* buffer, int samples, int flag_mixing CPP_DEFAULT0);
TSFDEF void tsf_render_float(tsf* f, float* buffer, int samples, int flag_mixing CPP_DEFAULT0);

// Higher level channel based functions, set up channel parameters
//   channel: channel number
//   preset_index: preset index >= 0 and < tsf_get_presetcount()
//   preset_number: preset number (alternative to preset_index)
//   flag_mididrums: 0 for normal channels, otherwise apply MIDI drum channel rules
//   bank: instrument bank number (alternative to preset_index)
//   pan: stereo panning value from 0.0 (left) to 1.0 (right) (default 0.5 center)
//   volume: linear volume scale factor (default 1.0 full)
//   pitch_wheel: pitch wheel position 0 to 16383 (default 8192 unpitched)
//   pitch_range: range of the pitch wheel in semitones (default 2.0, total +/- 2 semitones)
//   tuning: tuning of all playing voices in semitones (default 0.0, standard (A440) tuning)
//   flag_sustain: 0 to end notes that were held sustained and disable holding sustain otherwise enable it
//   (tsf_set_preset_number and set_bank_preset return 0 if preset does not exist, otherwise 1)
//   (tsf_channel_set_... return 0 if a new channel needed allocation and that failed, otherwise 1)
TSFDEF int tsf_channel_set_presetindex(tsf* f, int channel, int preset_index);
TSFDEF int tsf_channel_set_presetnumber(tsf* f, int channel, int preset_number, int flag_mididrums CPP_DEFAULT0);
TSFDEF int tsf_channel_set_bank(tsf* f, int channel, int bank);
TSFDEF int tsf_channel_set_bank_preset(tsf* f, int channel, int bank, int preset_number);
TSFDEF int tsf_channel_set_pan(tsf* f, int channel, float pan);
TSFDEF int tsf_channel_set_volume(tsf* f, int channel, float volume);
TSFDEF int tsf_channel_set_pitchwheel(tsf* f, int channel, int pitch_wheel);
TSFDEF int tsf_channel_set_pitchrange(tsf* f, int channel, float pitch_range);
TSFDEF int tsf_channel_set_tuning(tsf* f, int channel, float tuning);
TSFDEF int tsf_channel_set_sustain(tsf* f, int channel, int flag_sustain);

// Start or stop playing notes on a channel (needs channel preset to be set)
//   channel: channel number
//   key: note value between 0 and 127 (60 being middle C)
//   vel: velocity as a float between 0.0 (equal to note off) and 1.0 (full)
//   (tsf_channel_note_on returns 0 on allocation failure of new voice, otherwise 1)
TSFDEF int tsf_channel_note_on(tsf* f, int channel, int key, float vel);
TSFDEF void tsf_channel_note_off(tsf* f, int channel, int key);
TSFDEF void tsf_channel_note_off_all(tsf* f, int channel); //end with sustain and release
TSFDEF void tsf_channel_sounds_off_all(tsf* f, int channel); //end immediately

// Apply a MIDI control change to the channel (not all controllers are supported!)
//    (tsf_channel_midi_control returns 0 on allocation failure of new channel, otherwise 1)
TSFDEF int tsf_channel_midi_control(tsf* f, int channel, int controller, int control_value);

// Get current values set on the channels
TSFDEF int tsf_channel_get_preset_index(tsf* f, int channel);
TSFDEF int tsf_channel_get_preset_bank(tsf* f, int channel);
TSFDEF int tsf_channel_get_preset_number(tsf* f, int channel);
TSFDEF float tsf_channel_get_pan(tsf* f, int channel);
TSFDEF float tsf_channel_get_volume(tsf* f, int channel);
TSFDEF int tsf_channel_get_pitchwheel(tsf* f, int channel);
TSFDEF float tsf_channel_get_pitchrange(tsf* f, int channel);
TSFDEF float tsf_channel_get_tuning(tsf* f, int channel);

#ifdef __cplusplus
#  undef CPP_DEFAULT0
}
#endif

// end header
// ---------------------------------------------------------------------------------------------------------
#endif //TSF_INCLUDE_TSF_INL

#ifdef TSF_IMPLEMENTATION
#undef TSF_IMPLEMENTATION

// The lower this block size is the more accurate the effects are.
// Increasing the value significantly lowers the CPU usage of the voice rendering.
// If LFO affects the low-pass filter it can be hearable even as low as 8.
#ifndef TSF_RENDER_EFFECTSAMPLEBLOCK
#define TSF_RENDER_EFFECTSAMPLEBLOCK 64
#endif

// When using tsf_render_short, to do the conversion a buffer of a fixed size is
// allocated on the stack. On low memory platforms this could be made smaller.
// Increasing this above 512 should not have a significant impact on performance.
// The value should be a multiple of TSF_RENDER_EFFECTSAMPLEBLOCK.
#ifndef TSF_RENDER_SHORTBUFFERBLOCK
#define TSF_RENDER_SHORTBUFFERBLOCK 512
#endif

// Grace release time for quick voice off (avoid clicking noise)
#define TSF_FASTRELEASETIME 0.01f

#if !defined(TSF_MALLOC) || !defined(TSF_FREE) || !defined(TSF_REALLOC)
#  include <stdlib.h>
#  define TSF_MALLOC  malloc
#  define TSF_FREE    free
#  define TSF_REALLOC realloc
#endif

#if !defined(TSF_MEMCPY) || !defined(TSF_MEMSET)
#  include <string.h>
#  define TSF_MEMCPY  memcpy
#  define TSF_MEMSET  memset
#endif

#if !defined(TSF_POW) || !defined(TSF_POWF) || !defined(TSF_EXPF) || !defined(TSF_LOG) || !defined(TSF_TAN) || !defined(TSF_LOG10) || !defined(TSF_SQRT)
#  include <math.h>
#  if !defined(__cplusplus) && !defined(NAN) && !defined(powf) && !defined(expf) && !defined(sqrtf)
#    define powf (float)pow // deal with old math.h
#    define expf (float)exp // files that come without
#    define sqrtf (float)sqrt // powf, expf and sqrtf
#  endif
#  define TSF_POW     pow
#  define TSF_POWF    powf
#  define TSF_EXPF    expf
#  define TSF_LOG     log
#  define TSF_TAN     tan
#  define TSF_LOG10   log10
#  define TSF_SQRTF   sqrtf
#endif

#ifndef TSF_NO_STDIO
#  include <stdio.h>
#endif

#define TSF_TRUE 1
#define TSF_FALSE 0
#define TSF_BOOL unsigned char
#define TSF_PI 3.14159265358979323846264338327950288
#define TSF_NULL 0

#ifdef __cplusplus
extern "C" {
#endif

typedef char tsf_fourcc[4];
typedef signed char tsf_s8;
typedef unsigned char tsf_u8;
typedef unsigned short tsf_u16;
typedef signed short tsf_s16;
typedef unsigned int tsf_u32;
typedef char tsf_char20[20];

#define TSF_FourCCEquals(value1, value2) (value1[0] == value2[0] && value1[1] == value2[1] && value1[2] == value2[2] && value1[3] == value2[3])

struct tsf
{
	struct tsf_preset* presets;
	short* fontSamples;
	struct tsf_voice* voices;
	struct tsf_channels* channels;

	int presetNum;
	int voiceNum;
	int maxVoiceNum;
	unsigned int voicePlayIndex;

	enum TSFOutputMode outputmode;
	float outSampleRate;
	float globalGainDB;
	int* refCount;

	struct tsf_modulator* mods;
	int modNum;

	// Optional mono buffer for tsf_render_float: the voices add their reverb send to it
	float* reverbInput;
};

#ifndef TSF_NO_STDIO
static int tsf_stream_stdio_read(FILE* f, void* ptr, unsigned int size) { return (int)fread(ptr, 1, size, f); }
static int tsf_stream_stdio_skip(FILE* f, unsigned int count) { return !fseek(f, count, SEEK_CUR); }
TSFDEF tsf* tsf_load_filename(const char* filename)
{
	tsf* res;
	struct tsf_stream stream = { TSF_NULL, (int(*)(void*,void*,unsigned int))&tsf_stream_stdio_read, (int(*)(void*,unsigned int))&tsf_stream_stdio_skip };
	#if __STDC_WANT_SECURE_LIB__
	FILE* f = TSF_NULL; fopen_s(&f, filename, "rb");
	#else
	FILE* f = fopen(filename, "rb");
	#endif
	if (!f)
	{
		//if (e) *e = TSF_FILENOTFOUND;
		return TSF_NULL;
	}
	stream.data = f;
	res = tsf_load(&stream);
	fclose(f);
	return res;
}
#endif

struct tsf_stream_memory { const char* buffer; unsigned int total, pos; };
static int tsf_stream_memory_read(struct tsf_stream_memory* m, void* ptr, unsigned int size) { if (size > m->total - m->pos) size = m->total - m->pos; TSF_MEMCPY(ptr, m->buffer+m->pos, size); m->pos += size; return size; }
static int tsf_stream_memory_skip(struct tsf_stream_memory* m, unsigned int count) { if (m->pos + count > m->total) return 0; m->pos += count; return 1; }
TSFDEF tsf* tsf_load_memory(const void* buffer, int size)
{
	struct tsf_stream stream = { TSF_NULL, (int(*)(void*,void*,unsigned int))&tsf_stream_memory_read, (int(*)(void*,unsigned int))&tsf_stream_memory_skip };
	struct tsf_stream_memory f = { 0, 0, 0 };
	f.buffer = (const char*)buffer;
	f.total = size;
	stream.data = &f;
	return tsf_load(&stream);
}

enum { TSF_LOOPMODE_NONE, TSF_LOOPMODE_CONTINUOUS, TSF_LOOPMODE_SUSTAIN };

enum { TSF_SEGMENT_NONE, TSF_SEGMENT_DELAY, TSF_SEGMENT_ATTACK, TSF_SEGMENT_HOLD, TSF_SEGMENT_DECAY, TSF_SEGMENT_SUSTAIN, TSF_SEGMENT_RELEASE, TSF_SEGMENT_DONE };

struct tsf_hydra
{
	struct tsf_hydra_phdr *phdrs; struct tsf_hydra_pbag *pbags; struct tsf_hydra_pmod *pmods;
	struct tsf_hydra_pgen *pgens; struct tsf_hydra_inst *insts; struct tsf_hydra_ibag *ibags;
	struct tsf_hydra_imod *imods; struct tsf_hydra_igen *igens; struct tsf_hydra_shdr *shdrs;
	int phdrNum, pbagNum, pmodNum, pgenNum, instNum, ibagNum, imodNum, igenNum, shdrNum;
};

union tsf_hydra_genamount { struct { tsf_u8 lo, hi; } range; tsf_s16 shortAmount; tsf_u16 wordAmount; };
struct tsf_hydra_phdr { tsf_char20 presetName; tsf_u16 preset, bank, presetBagNdx; tsf_u32 library, genre, morphology; };
struct tsf_hydra_pbag { tsf_u16 genNdx, modNdx; };
struct tsf_hydra_pmod { tsf_u16 modSrcOper, modDestOper; tsf_s16 modAmount; tsf_u16 modAmtSrcOper, modTransOper; };
struct tsf_hydra_pgen { tsf_u16 genOper; union tsf_hydra_genamount genAmount; };
struct tsf_hydra_inst { tsf_char20 instName; tsf_u16 instBagNdx; };
struct tsf_hydra_ibag { tsf_u16 instGenNdx, instModNdx; };
struct tsf_hydra_imod { tsf_u16 modSrcOper, modDestOper; tsf_s16 modAmount; tsf_u16 modAmtSrcOper, modTransOper; };
struct tsf_hydra_igen { tsf_u16 genOper; union tsf_hydra_genamount genAmount; };
struct tsf_hydra_shdr { tsf_char20 sampleName; tsf_u32 start, end, startLoop, endLoop, sampleRate; tsf_u8 originalPitch; tsf_s8 pitchCorrection; tsf_u16 sampleLink, sampleType; };

#define TSFR(FIELD) stream->read(stream->data, &i->FIELD, sizeof(i->FIELD));
static void tsf_hydra_read_phdr(struct tsf_hydra_phdr* i, struct tsf_stream* stream) { TSFR(presetName) TSFR(preset) TSFR(bank) TSFR(presetBagNdx) TSFR(library) TSFR(genre) TSFR(morphology) }
static void tsf_hydra_read_pbag(struct tsf_hydra_pbag* i, struct tsf_stream* stream) { TSFR(genNdx) TSFR(modNdx) }
static void tsf_hydra_read_pmod(struct tsf_hydra_pmod* i, struct tsf_stream* stream) { TSFR(modSrcOper) TSFR(modDestOper) TSFR(modAmount) TSFR(modAmtSrcOper) TSFR(modTransOper) }
static void tsf_hydra_read_pgen(struct tsf_hydra_pgen* i, struct tsf_stream* stream) { TSFR(genOper) TSFR(genAmount) }
static void tsf_hydra_read_inst(struct tsf_hydra_inst* i, struct tsf_stream* stream) { TSFR(instName) TSFR(instBagNdx) }
static void tsf_hydra_read_ibag(struct tsf_hydra_ibag* i, struct tsf_stream* stream) { TSFR(instGenNdx) TSFR(instModNdx) }
static void tsf_hydra_read_imod(struct tsf_hydra_imod* i, struct tsf_stream* stream) { TSFR(modSrcOper) TSFR(modDestOper) TSFR(modAmount) TSFR(modAmtSrcOper) TSFR(modTransOper) }
static void tsf_hydra_read_igen(struct tsf_hydra_igen* i, struct tsf_stream* stream) { TSFR(genOper) TSFR(genAmount) }
static void tsf_hydra_read_shdr(struct tsf_hydra_shdr* i, struct tsf_stream* stream) { TSFR(sampleName) TSFR(start) TSFR(end) TSFR(startLoop) TSFR(endLoop) TSFR(sampleRate) TSFR(originalPitch) TSFR(pitchCorrection) TSFR(sampleLink) TSFR(sampleType) }
#undef TSFR

struct tsf_riffchunk { tsf_fourcc id; tsf_u32 size; };
struct tsf_envelope { float delay, attack, hold, decay, sustain, release, keynumToHold, keynumToDecay; };
struct tsf_voice_envelope { unsigned char segment, segmentIsExponential : 1, isAmpEnv : 1; short midiVelocity; float level, slope; int samplesUntilNextSegment; struct tsf_envelope parameters; };
struct tsf_voice_lowpass { double QInv, a0, a1, b1, b2, z1, z2; TSF_BOOL active; };
struct tsf_voice_lfo { int samplesUntil; float level, delta; };
struct tsf_modulator { tsf_u16 src, dest, amtSrc, trans; float amount; };

struct tsf_region
{
	int loop_mode;
	unsigned int sample_rate;
	unsigned char lokey, hikey, lovel, hivel;
	unsigned int group, offset, end, loop_start, loop_end;
	int transpose, tune, pitch_keycenter, pitch_keytrack;
	float attenuation, pan;
	struct tsf_envelope ampenv, modenv;
	int initialFilterQ, initialFilterFc;
	int modEnvToPitch, modEnvToFilterFc, modLfoToFilterFc, modLfoToVolume;
	float delayModLFO;
	int freqModLFO, modLfoToPitch;
	float delayVibLFO;
	int freqVibLFO, vibLfoToPitch;
	float reverbSend; // 0.1% (a voice's copy: 0 to 1)
	int modIndex, modNum; // in tsf.mods
};

struct tsf_preset
{
	tsf_char20 presetName;
	tsf_u16 preset, bank;
	struct tsf_region* regions;
	int regionNum;
};

struct tsf_voice
{
	int playingPreset, playingKey, playingChannel, heldSustain;
	struct tsf_region region; // a copy, with the modulators applied
	double pitchInputTimecents, pitchOutputFactor;
	double sourceSamplePosition;
	float  noteGainDB, panFactorLeft, panFactorRight;
	unsigned int playIndex, loopStart, loopEnd;
	struct tsf_voice_envelope ampenv, modenv;
	struct tsf_voice_lowpass lowpass;
	struct tsf_voice_lfo modlfo, viblfo;
};

struct tsf_channel
{
	unsigned short presetIndex, bank, pitchWheel, midiPan, midiVolume, midiExpression, midiRPN, midiData : 14, sustain : 1;
	float panOffset, gainDB, pitchRange, tuning;
	unsigned char cc[128]; // controller values, for modulators
};

struct tsf_channels
{
	void (*setupVoice)(tsf* f, struct tsf_voice* voice);
	int channelNum, activeChannel;
	struct tsf_channel channels[1];
};

static double tsf_timecents2Secsd(double timecents) { return TSF_POW(2.0, timecents / 1200.0); }
static float tsf_timecents2Secsf(float timecents) { return TSF_POWF(2.0f, timecents / 1200.0f); }
static float tsf_cents2Hertz(float cents) { return 8.176f * TSF_POWF(2.0f, cents / 1200.0f); }
static float tsf_decibelsToGain(float db) { return (db > -100.f ? TSF_POWF(10.0f, db * 0.05f) : 0); }
static float tsf_gainToDecibels(float gain) { return (gain <= .00001f ? -100.f : (float)(20.0 * TSF_LOG10(gain))); }

static TSF_BOOL tsf_riffchunk_read(struct tsf_riffchunk* parent, struct tsf_riffchunk* chunk, struct tsf_stream* stream)
{
	TSF_BOOL IsRiff, IsList;
	if (parent && sizeof(tsf_fourcc) + sizeof(tsf_u32) > parent->size) return TSF_FALSE;
	if (!stream->read(stream->data, &chunk->id, sizeof(tsf_fourcc)) || *chunk->id <= ' ' || *chunk->id >= 'z') return TSF_FALSE;
	if (!stream->read(stream->data, &chunk->size, sizeof(tsf_u32))) return TSF_FALSE;
	if (parent && sizeof(tsf_fourcc) + sizeof(tsf_u32) + chunk->size > parent->size) return TSF_FALSE;
	if (parent) parent->size -= sizeof(tsf_fourcc) + sizeof(tsf_u32) + chunk->size;
	IsRiff = TSF_FourCCEquals(chunk->id, "RIFF"), IsList = TSF_FourCCEquals(chunk->id, "LIST");
	if (IsRiff && parent) return TSF_FALSE; //not allowed
	if (!IsRiff && !IsList) return TSF_TRUE; //custom type without sub type
	if (!stream->read(stream->data, &chunk->id, sizeof(tsf_fourcc)) || *chunk->id <= ' ' || *chunk->id >= 'z') return TSF_FALSE;
	chunk->size -= sizeof(tsf_fourcc);
	return TSF_TRUE;
}

static void tsf_region_clear(struct tsf_region* i, TSF_BOOL for_relative)
{
	TSF_MEMSET(i, 0, sizeof(struct tsf_region));
	i->hikey = i->hivel = 127;
	i->pitch_keycenter = 60; // C4
	if (for_relative) return;

	i->pitch_keytrack = 100;

	i->pitch_keycenter = -1;

	// SF2 defaults in timecents.
	i->ampenv.delay = i->ampenv.attack = i->ampenv.hold = i->ampenv.decay = i->ampenv.release = -12000.0f;
	i->modenv.delay = i->modenv.attack = i->modenv.hold = i->modenv.decay = i->modenv.release = -12000.0f;

	i->initialFilterFc = 13500;

	i->delayModLFO = -12000.0f;
	i->delayVibLFO = -12000.0f;
}

static void tsf_region_operator(struct tsf_region* region, tsf_u16 genOper, union tsf_hydra_genamount* amount, struct tsf_region* merge_region)
{
	enum
	{
		_GEN_TYPE_MASK       = 0x0F,
		GEN_FLOAT            = 0x01,
		GEN_INT              = 0x02,
		GEN_UINT_ADD         = 0x03,
		GEN_UINT_ADD15       = 0x04,
		GEN_KEYRANGE         = 0x05,
		GEN_VELRANGE         = 0x06,
		GEN_LOOPMODE         = 0x07,
		GEN_GROUP            = 0x08,
		GEN_KEYCENTER        = 0x09,

		_GEN_LIMIT_MASK      = 0xF0,
		GEN_INT_LIMIT12K     = 0x10, //min -12000, max 12000
		GEN_INT_LIMITFC      = 0x20, //min 1500, max 13500
		GEN_INT_LIMITQ       = 0x30, //min 0, max 960
		GEN_INT_LIMIT960     = 0x40, //min -960, max 960
		GEN_INT_LIMIT16K4500 = 0x50, //min -16000, max 4500
		GEN_FLOAT_LIMIT12K5K = 0x60, //min -12000, max 5000
		GEN_FLOAT_LIMIT12K8K = 0x70, //min -12000, max 8000
		GEN_FLOAT_LIMIT1200  = 0x80, //min -1200, max 1200
		GEN_FLOAT_LIMITPAN   = 0x90, //* .001f, min -.5f, max .5f,
		GEN_FLOAT_LIMITATTN  = 0xA0, //* .04f (cB to dB with the EMU factor of 0.4), clamped when the note starts
		GEN_FLOAT_MAX1000    = 0xB0, //min 0, max 1000
		GEN_FLOAT_MAX1440    = 0xC0, //min 0, max 1440
		GEN_FLOAT_LIMITSEND  = 0xD0, //min -1000, max 1000 (0.1%), clamped when the note starts

		_GEN_MAX = 59
	};
	#define _TSFREGIONOFFSET(TYPE, FIELD) (unsigned char)(((TYPE*)&((struct tsf_region*)0)->FIELD) - (TYPE*)0)
	#define _TSFREGIONENVOFFSET(TYPE, ENV, FIELD) (unsigned char)(((TYPE*)&((&(((struct tsf_region*)0)->ENV))->FIELD)) - (TYPE*)0)
	static const struct { unsigned char mode, offset; } genMetas[_GEN_MAX] =
	{
		{ GEN_UINT_ADD                     , _TSFREGIONOFFSET(unsigned int, offset               ) }, // 0 StartAddrsOffset
		{ GEN_UINT_ADD                     , _TSFREGIONOFFSET(unsigned int, end                  ) }, // 1 EndAddrsOffset
		{ GEN_UINT_ADD                     , _TSFREGIONOFFSET(unsigned int, loop_start           ) }, // 2 StartloopAddrsOffset
		{ GEN_UINT_ADD                     , _TSFREGIONOFFSET(unsigned int, loop_end             ) }, // 3 EndloopAddrsOffset
		{ GEN_UINT_ADD15                   , _TSFREGIONOFFSET(unsigned int, offset               ) }, // 4 StartAddrsCoarseOffset
		{ GEN_INT   | GEN_INT_LIMIT12K     , _TSFREGIONOFFSET(         int, modLfoToPitch        ) }, // 5 ModLfoToPitch
		{ GEN_INT   | GEN_INT_LIMIT12K     , _TSFREGIONOFFSET(         int, vibLfoToPitch        ) }, // 6 VibLfoToPitch
		{ GEN_INT   | GEN_INT_LIMIT12K     , _TSFREGIONOFFSET(         int, modEnvToPitch        ) }, // 7 ModEnvToPitch
		{ GEN_INT   | GEN_INT_LIMITFC      , _TSFREGIONOFFSET(         int, initialFilterFc      ) }, // 8 InitialFilterFc
		{ GEN_INT   | GEN_INT_LIMITQ       , _TSFREGIONOFFSET(         int, initialFilterQ       ) }, // 9 InitialFilterQ
		{ GEN_INT   | GEN_INT_LIMIT12K     , _TSFREGIONOFFSET(         int, modLfoToFilterFc     ) }, //10 ModLfoToFilterFc
		{ GEN_INT   | GEN_INT_LIMIT12K     , _TSFREGIONOFFSET(         int, modEnvToFilterFc     ) }, //11 ModEnvToFilterFc
		{ GEN_UINT_ADD15                   , _TSFREGIONOFFSET(unsigned int, end                  ) }, //12 EndAddrsCoarseOffset
		{ GEN_INT   | GEN_INT_LIMIT960     , _TSFREGIONOFFSET(         int, modLfoToVolume       ) }, //13 ModLfoToVolume
		{ 0                                , (0                                                  ) }, //   Unused
		{ 0                                , (0                                                  ) }, //15 ChorusEffectsSend (unsupported)
		{ GEN_FLOAT | GEN_FLOAT_LIMITSEND  , _TSFREGIONOFFSET(       float, reverbSend           ) }, //16 ReverbEffectsSend
		{ GEN_FLOAT | GEN_FLOAT_LIMITPAN   , _TSFREGIONOFFSET(       float, pan                  ) }, //17 Pan
		{ 0                                , (0                                                  ) }, //   Unused
		{ 0                                , (0                                                  ) }, //   Unused
		{ 0                                , (0                                                  ) }, //   Unused
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONOFFSET(       float, delayModLFO          ) }, //21 DelayModLFO
		{ GEN_INT   | GEN_INT_LIMIT16K4500 , _TSFREGIONOFFSET(         int, freqModLFO           ) }, //22 FreqModLFO
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONOFFSET(       float, delayVibLFO          ) }, //23 DelayVibLFO
		{ GEN_INT   | GEN_INT_LIMIT16K4500 , _TSFREGIONOFFSET(         int, freqVibLFO           ) }, //24 FreqVibLFO
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONENVOFFSET(    float, modenv, delay        ) }, //25 DelayModEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, modenv, attack       ) }, //26 AttackModEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONENVOFFSET(    float, modenv, hold         ) }, //27 HoldModEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, modenv, decay        ) }, //28 DecayModEnv
		{ GEN_FLOAT | GEN_FLOAT_MAX1000    , _TSFREGIONENVOFFSET(    float, modenv, sustain      ) }, //29 SustainModEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, modenv, release      ) }, //30 ReleaseModEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT1200  , _TSFREGIONENVOFFSET(    float, modenv, keynumToHold ) }, //31 KeynumToModEnvHold
		{ GEN_FLOAT | GEN_FLOAT_LIMIT1200  , _TSFREGIONENVOFFSET(    float, modenv, keynumToDecay) }, //32 KeynumToModEnvDecay
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONENVOFFSET(    float, ampenv, delay        ) }, //33 DelayVolEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, ampenv, attack       ) }, //34 AttackVolEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K5K , _TSFREGIONENVOFFSET(    float, ampenv, hold         ) }, //35 HoldVolEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, ampenv, decay        ) }, //36 DecayVolEnv
		{ GEN_FLOAT | GEN_FLOAT_MAX1440    , _TSFREGIONENVOFFSET(    float, ampenv, sustain      ) }, //37 SustainVolEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT12K8K , _TSFREGIONENVOFFSET(    float, ampenv, release      ) }, //38 ReleaseVolEnv
		{ GEN_FLOAT | GEN_FLOAT_LIMIT1200  , _TSFREGIONENVOFFSET(    float, ampenv, keynumToHold ) }, //39 KeynumToVolEnvHold
		{ GEN_FLOAT | GEN_FLOAT_LIMIT1200  , _TSFREGIONENVOFFSET(    float, ampenv, keynumToDecay) }, //40 KeynumToVolEnvDecay
		{ 0                                , (0                                                  ) }, //   Instrument (special)
		{ 0                                , (0                                                  ) }, //   Reserved
		{ GEN_KEYRANGE                     , (0                                                  ) }, //43 KeyRange
		{ GEN_VELRANGE                     , (0                                                  ) }, //44 VelRange
		{ GEN_UINT_ADD15                   , _TSFREGIONOFFSET(unsigned int, loop_start           ) }, //45 StartloopAddrsCoarseOffset
		{ 0                                , (0                                                  ) }, //46 Keynum (special)
		{ 0                                , (0                                                  ) }, //47 Velocity (special)
		{ GEN_FLOAT | GEN_FLOAT_LIMITATTN  , _TSFREGIONOFFSET(       float, attenuation          ) }, //48 InitialAttenuation
		{ 0                                , (0                                                  ) }, //   Reserved
		{ GEN_UINT_ADD15                   , _TSFREGIONOFFSET(unsigned int, loop_end             ) }, //50 EndloopAddrsCoarseOffset
		{ GEN_INT                          , _TSFREGIONOFFSET(         int, transpose            ) }, //51 CoarseTune
		{ GEN_INT                          , _TSFREGIONOFFSET(         int, tune                 ) }, //52 FineTune
		{ 0                                , (0                                                  ) }, //   SampleID (special)
		{ GEN_LOOPMODE                     , _TSFREGIONOFFSET(         int, loop_mode            ) }, //54 SampleModes
		{ 0                                , (0                                                  ) }, //   Reserved
		{ GEN_INT                          , _TSFREGIONOFFSET(         int, pitch_keytrack       ) }, //56 ScaleTuning
		{ GEN_GROUP                        , _TSFREGIONOFFSET(unsigned int, group                ) }, //57 ExclusiveClass
		{ GEN_KEYCENTER                    , _TSFREGIONOFFSET(         int, pitch_keycenter      ) }, //58 OverridingRootKey
	};
	#undef _TSFREGIONOFFSET
	#undef _TSFREGIONENVOFFSET
	if (amount)
	{
		int offset;
		if (genOper >= _GEN_MAX) return;
		offset = genMetas[genOper].offset;
		switch (genMetas[genOper].mode & _GEN_TYPE_MASK)
		{
			case GEN_FLOAT:      ((       float*)region)[offset]  = amount->shortAmount;     return;
			case GEN_INT:        ((         int*)region)[offset]  = amount->shortAmount;     return;
			case GEN_UINT_ADD:   ((unsigned int*)region)[offset] += amount->shortAmount;     return;
			case GEN_UINT_ADD15: ((unsigned int*)region)[offset] += amount->shortAmount<<15; return;
			case GEN_KEYRANGE:   region->lokey = amount->range.lo; region->hikey = amount->range.hi; return;
			case GEN_VELRANGE:   region->lovel = amount->range.lo; region->hivel = amount->range.hi; return;
			case GEN_LOOPMODE:   region->loop_mode       = ((amount->wordAmount&3) == 3 ? TSF_LOOPMODE_SUSTAIN : ((amount->wordAmount&3) == 1 ? TSF_LOOPMODE_CONTINUOUS : TSF_LOOPMODE_NONE)); return;
			case GEN_GROUP:      region->group           = amount->wordAmount;  return;
			case GEN_KEYCENTER:  region->pitch_keycenter = amount->shortAmount; return;
		}
	}
	else //merge regions and clamp values
	{
		for (genOper = 0; genOper != _GEN_MAX; genOper++)
		{
			int offset = genMetas[genOper].offset;
			switch (genMetas[genOper].mode & _GEN_TYPE_MASK)
			{
				case GEN_FLOAT:
				{
					float *val = &((float*)region)[offset], vfactor, vmin, vmax;
					*val += ((float*)merge_region)[offset];
					switch (genMetas[genOper].mode & _GEN_LIMIT_MASK)
					{
						case GEN_FLOAT_LIMIT12K5K: vfactor =   1.0f; vmin = -12000.0f; vmax = 5000.0f; break;
						case GEN_FLOAT_LIMIT12K8K: vfactor =   1.0f; vmin = -12000.0f; vmax = 8000.0f; break;
						case GEN_FLOAT_LIMIT1200:  vfactor =   1.0f; vmin =  -1200.0f; vmax = 1200.0f; break;
						case GEN_FLOAT_LIMITPAN:   vfactor = 0.001f; vmin =     -0.5f; vmax =    0.5f; break;
						case GEN_FLOAT_LIMITATTN:  vfactor =  0.04f; vmin =  -1000.0f; vmax = 1000.0f; break;
						case GEN_FLOAT_MAX1000:    vfactor =   1.0f; vmin =      0.0f; vmax = 1000.0f; break;
						case GEN_FLOAT_MAX1440:    vfactor =   1.0f; vmin =      0.0f; vmax = 1440.0f; break;
						case GEN_FLOAT_LIMITSEND:  vfactor =   1.0f; vmin =  -1000.0f; vmax = 1000.0f; break;
						default: continue;
					}
					*val *= vfactor;
					if      (*val < vmin) *val = vmin;
					else if (*val > vmax) *val = vmax;
					continue;
				}
				case GEN_INT:
				{
					int *val = &((int*)region)[offset], vmin, vmax;
					*val += ((int*)merge_region)[offset];
					switch (genMetas[genOper].mode & _GEN_LIMIT_MASK)
					{
						case GEN_INT_LIMIT12K:     vmin = -12000; vmax = 12000; break;
						case GEN_INT_LIMITFC:      vmin =   1500; vmax = 13500; break;
						case GEN_INT_LIMITQ:       vmin =      0; vmax =   960; break;
						case GEN_INT_LIMIT960:     vmin =   -960; vmax =   960; break;
						case GEN_INT_LIMIT16K4500: vmin = -16000; vmax =  4500; break;
						default: continue;
					}
					if      (*val < vmin) *val = vmin;
					else if (*val > vmax) *val = vmax;
					continue;
				}
				case GEN_UINT_ADD:
				{
					((unsigned int*)region)[offset] += ((unsigned int*)merge_region)[offset];
					continue;
				}
			}
		}
	}
}

static void tsf_region_envtosecs(struct tsf_envelope* p, TSF_BOOL sustainIsGain)
{
	// EG times need to be converted from timecents to seconds.
	// Pin very short EG segments.  Timecents don't get to zero, and our EG is
	// happier with zero values.
	p->delay   = (p->delay   < -11950.0f ? 0.0f : tsf_timecents2Secsf(p->delay));
	p->attack  = (p->attack  < -11950.0f ? 0.0f : tsf_timecents2Secsf(p->attack));
	p->release = (p->release < -11950.0f ? 0.0f : tsf_timecents2Secsf(p->release));

	// If we have dynamic hold or decay times depending on key number we need
	// to keep the values in timecents so we can calculate it during startNote
	if (!p->keynumToHold)  p->hold  = (p->hold  < -11950.0f ? 0.0f : tsf_timecents2Secsf(p->hold));
	if (!p->keynumToDecay) p->decay = (p->decay < -11950.0f ? 0.0f : tsf_timecents2Secsf(p->decay));

	if (p->sustain < 0.0f) p->sustain = 0.0f;
	else if (sustainIsGain) p->sustain = tsf_decibelsToGain(-p->sustain / 10.0f);
	else p->sustain = 1.0f - (p->sustain / 1000.0f);
}

// Modulator sources (SF2 8.2.1): the index and CC flag in the low 8 bits, then direction, polarity and type
#define TSF_MOD_IDENTICAL(a, b) ((a).src == (b).src && (a).amtSrc == (b).amtSrc && (a).dest == (b).dest)

static TSF_BOOL tsf_mod_source_valid(tsf_u16 src)
{
	int index = src & 0x7F;
	if (src & 0x80) return !(index == 0 || index == 32 || index == 6 || index == 38 || (index >= 98 && index <= 101) || index >= 120);
	return (index == 0 || index == 2 || index == 3 || index == 10 || index == 13 || index == 14 || index == 16);
}

// Reads the modulators of a zone like FluidSynth: modulators with invalid sources are dropped, of identical
// ones the last counts, and those of the global zone count where the zone has no identical one.
static int tsf_zone_mods(struct tsf_modulator* out, const struct tsf_hydra_pmod* mods, int num, const struct tsf_hydra_pmod* globalMods, int globalNum)
{
	int n = 0, localNum = 0, pass, i, j;
	for (pass = 0; pass != 2; pass++)
	{
		const struct tsf_hydra_pmod *list = (pass ? globalMods : mods);
		int listNum = (pass ? globalNum : num);
		if (pass) localNum = n;
		for (i = 0; i != listNum; i++)
		{
			struct tsf_modulator m;
			m.src = list[i].modSrcOper, m.dest = list[i].modDestOper, m.amtSrc = list[i].modAmtSrcOper, m.trans = list[i].modTransOper;
			m.amount = list[i].modAmount;
			if (m.dest & 0x8000) continue; // linked modulators are not supported (FluidSynth neither)
			if (m.dest > 60) continue;
			// src1 "none" makes a constant modulator, then the amount source isn't checked
			if (!tsf_mod_source_valid(m.src & 0x3FF) || ((m.src & 0xFF) && !tsf_mod_source_valid(m.amtSrc & 0x3FF))) continue;
			if ((m.src >> 10) > 3 || (m.amtSrc >> 10) > 3) m.amount = 0; // unknown curve type
			if (m.trans != 0 && m.trans != 2) m.amount = 0, m.trans = 0;
			for (j = 0; j != localNum; j++) // the zone's own modulator wins over an identical global one
				if (TSF_MOD_IDENTICAL(out[j], m)) break;
			if (j != localNum) continue;
			for (j = localNum; j != n; j++) // of identical ones in a zone the last counts
				if (TSF_MOD_IDENTICAL(out[j], m)) break;
			if (j != n) out[j] = m;
			else if (n < 64) out[n++] = m;
		}
	}
	return n;
}

// SF2 default modulators that tsf handles itself or that can't do anything here are left out:
// velocity to filter cutoff (FluidSynth ignores it), MIDI volume, expression and pan (tsf_channel),
// chorus send (no chorus), pitch wheel (tsf_channel), channel pressure (not sent).
static const struct tsf_modulator tsf_sf2_default_mods[] =
{
	{ 0x0502,  48, 0, 0, 960.0f }, // velocity (negative concave) to attenuation
	{ 0x0081,   6, 0, 0,  50.0f }, // modulation wheel to vibrato LFO pitch depth
	{ 0x00DB,  16, 0, 0, 200.0f }, // reverb depth (CC 91) to reverb send
};

// The modulators of a region: the default ones, those of the instrument replace them, those of the preset add.
static int tsf_region_mods(tsf* res, struct tsf_region* region, const struct tsf_modulator* defaults, int defaultNum, const struct tsf_modulator* imods, int imodNum, const struct tsf_modulator* pmods, int pmodNum)
{
	struct tsf_modulator mods[4 + 64 + 64];
	int num = 0, i, j, limit;
	for (i = 0; i != defaultNum && i != 4; i++) mods[num++] = defaults[i];
	for (limit = num, i = 0; i != imodNum; i++)
	{
		for (j = 0; j != limit; j++)
			if (TSF_MOD_IDENTICAL(mods[j], imods[i])) break;
		if (j != limit) mods[j].amount = imods[i].amount;
		else if (num < 64) mods[num++] = imods[i];
	}
	for (limit = num, i = 0; i != pmodNum; i++)
	{
		if (!pmods[i].amount) continue;
		for (j = 0; j != limit; j++)
			if (TSF_MOD_IDENTICAL(mods[j], pmods[i])) break;
		if (j != limit) mods[j].amount += pmods[i].amount;
		else if (num < 64) mods[num++] = pmods[i];
	}

	region->modIndex = res->modNum;
	region->modNum = 0;
	for (i = 0; i != num; i++)
	{
		const struct tsf_modulator* m = &mods[i];
		if (!m->amount) continue;
		if (m->dest == 15) continue; // chorus send
		if (m->dest == 8 && m->src == 0x0102 && m->amtSrc == 0x0C02) continue; // FluidSynth: no velocity to filter cutoff
		if (m->amtSrc == 0 && ((m->src == 0x0587 && m->dest == 48) || (m->src == 0x058B && m->dest == 48) || (m->src == 0x028A && m->dest == 17))) continue; // tsf_channel
		if (m->src == 0x020E && m->amtSrc == 0x0010 && m->dest == 52) continue; // pitch wheel: tsf_channel
		if (res->modNum % 256 == 0)
		{
			struct tsf_modulator* grown = (struct tsf_modulator*)TSF_REALLOC(res->mods, (res->modNum + 256) * sizeof(struct tsf_modulator));
			if (!grown) return 0;
			res->mods = grown;
		}
		res->mods[res->modNum++] = *m;
		region->modNum++;
	}
	return 1;
}

static int tsf_load_presets(tsf* res, struct tsf_hydra *hydra, unsigned int fontSampleCount)
{
	enum { GenInstrument = 41, GenKeyRange = 43, GenVelRange = 44, GenSampleID = 53 };
	// Read each preset.
	struct tsf_hydra_phdr *pphdr, *pphdrMax;
	res->presetNum = hydra->phdrNum - 1;
	res->presets = (struct tsf_preset*)TSF_MALLOC(res->presetNum * sizeof(struct tsf_preset));
	if (!res->presets) return 0;
	else { int i; for (i = 0; i != res->presetNum; i++) res->presets[i].regions = TSF_NULL; }
	for (pphdr = hydra->phdrs, pphdrMax = pphdr + hydra->phdrNum - 1; pphdr != pphdrMax; pphdr++)
	{
		int sortedIndex = 0, region_index = 0;
		struct tsf_hydra_phdr *otherphdr;
		struct tsf_preset* preset;
		struct tsf_hydra_pbag *ppbag, *ppbagEnd;
		struct tsf_region globalRegion;
		const struct tsf_hydra_pmod *globalPmods = TSF_NULL; int globalPmodNum = 0;
		for (otherphdr = hydra->phdrs; otherphdr != pphdrMax; otherphdr++)
		{
			if (otherphdr == pphdr || otherphdr->bank > pphdr->bank) continue;
			else if (otherphdr->bank < pphdr->bank) sortedIndex++;
			else if (otherphdr->preset > pphdr->preset) continue;
			else if (otherphdr->preset < pphdr->preset) sortedIndex++;
			else if (otherphdr < pphdr) sortedIndex++;
		}

		preset = &res->presets[sortedIndex];
		TSF_MEMCPY(preset->presetName, pphdr->presetName, sizeof(preset->presetName));
		preset->presetName[sizeof(preset->presetName)-1] = '\0'; //should be zero terminated in source file but make sure
		preset->bank = pphdr->bank;
		preset->preset = pphdr->preset;
		preset->regionNum = 0;

		//count regions covered by this preset
		for (ppbag = hydra->pbags + pphdr->presetBagNdx, ppbagEnd = hydra->pbags + pphdr[1].presetBagNdx; ppbag != ppbagEnd; ppbag++)
		{
			unsigned char plokey = 0, phikey = 127, plovel = 0, phivel = 127;
			struct tsf_hydra_pgen *ppgen, *ppgenEnd; struct tsf_hydra_inst *pinst; struct tsf_hydra_ibag *pibag, *pibagEnd; struct tsf_hydra_igen *pigen, *pigenEnd;
			for (ppgen = hydra->pgens + ppbag->genNdx, ppgenEnd = hydra->pgens + ppbag[1].genNdx; ppgen != ppgenEnd; ppgen++)
			{
				if (ppgen->genOper == GenKeyRange) { plokey = ppgen->genAmount.range.lo; phikey = ppgen->genAmount.range.hi; continue; }
				if (ppgen->genOper == GenVelRange) { plovel = ppgen->genAmount.range.lo; phivel = ppgen->genAmount.range.hi; continue; }
				if (ppgen->genOper != GenInstrument) continue;
				if (ppgen->genAmount.wordAmount >= hydra->instNum) continue;
				pinst = hydra->insts + ppgen->genAmount.wordAmount;
				for (pibag = hydra->ibags + pinst->instBagNdx, pibagEnd = hydra->ibags + pinst[1].instBagNdx; pibag != pibagEnd; pibag++)
				{
					unsigned char ilokey = 0, ihikey = 127, ilovel = 0, ihivel = 127;
					for (pigen = hydra->igens + pibag->instGenNdx, pigenEnd = hydra->igens + pibag[1].instGenNdx; pigen != pigenEnd; pigen++)
					{
						if (pigen->genOper == GenKeyRange) { ilokey = pigen->genAmount.range.lo; ihikey = pigen->genAmount.range.hi; continue; }
						if (pigen->genOper == GenVelRange) { ilovel = pigen->genAmount.range.lo; ihivel = pigen->genAmount.range.hi; continue; }
						if (pigen->genOper == GenSampleID && ihikey >= plokey && ilokey <= phikey && ihivel >= plovel && ilovel <= phivel) preset->regionNum++;
					}
				}
			}
		}

		preset->regions = (struct tsf_region*)TSF_MALLOC(preset->regionNum * sizeof(struct tsf_region));
		if (!preset->regions)
		{
			int i; for (i = 0; i != res->presetNum; i++) TSF_FREE(res->presets[i].regions);
			TSF_FREE(res->presets);
			return 0;
		}
		tsf_region_clear(&globalRegion, TSF_TRUE);

		// Zones.
		for (ppbag = hydra->pbags + pphdr->presetBagNdx, ppbagEnd = hydra->pbags + pphdr[1].presetBagNdx; ppbag != ppbagEnd; ppbag++)
		{
			struct tsf_hydra_pgen *ppgen, *ppgenEnd; struct tsf_hydra_inst *pinst; struct tsf_hydra_ibag *pibag, *pibagEnd; struct tsf_hydra_igen *pigen, *pigenEnd;
			struct tsf_region presetRegion = globalRegion;
			int hadGenInstrument = 0;
			struct tsf_modulator pmods[64];
			const struct tsf_hydra_pmod *zonePmods = hydra->pmods + ppbag->modNdx;
			int zonePmodNum = (ppbag[1].modNdx <= hydra->pmodNum && ppbag->modNdx < ppbag[1].modNdx ? ppbag[1].modNdx - ppbag->modNdx : 0);
			int pmodNum = tsf_zone_mods(pmods, zonePmods, zonePmodNum, globalPmods, globalPmodNum);

			// Generators.
			for (ppgen = hydra->pgens + ppbag->genNdx, ppgenEnd = hydra->pgens + ppbag[1].genNdx; ppgen != ppgenEnd; ppgen++)
			{
				// Instrument.
				if (ppgen->genOper == GenInstrument)
				{
					struct tsf_region instRegion;
					tsf_u16 whichInst = ppgen->genAmount.wordAmount;
					if (whichInst >= hydra->instNum) continue;

					const struct tsf_hydra_imod *globalImods = TSF_NULL; int globalImodNum = 0;
					tsf_region_clear(&instRegion, TSF_FALSE);
					pinst = &hydra->insts[whichInst];
					for (pibag = hydra->ibags + pinst->instBagNdx, pibagEnd = hydra->ibags + pinst[1].instBagNdx; pibag != pibagEnd; pibag++)
					{
						// Generators.
						struct tsf_region zoneRegion = instRegion;
						int hadSampleID = 0;
						struct tsf_modulator imods[64];
						const struct tsf_hydra_imod *zoneImods = hydra->imods + pibag->instModNdx;
						int zoneImodNum = (pibag[1].instModNdx <= hydra->imodNum && pibag->instModNdx < pibag[1].instModNdx ? pibag[1].instModNdx - pibag->instModNdx : 0);
						int imodNum = tsf_zone_mods(imods, (const struct tsf_hydra_pmod*)zoneImods, zoneImodNum, (const struct tsf_hydra_pmod*)globalImods, globalImodNum);
						for (pigen = hydra->igens + pibag->instGenNdx, pigenEnd = hydra->igens + pibag[1].instGenNdx; pigen != pigenEnd; pigen++)
						{
							if (pigen->genOper == GenSampleID)
							{
								struct tsf_hydra_shdr* pshdr;

								//preset region key and vel ranges are a filter for the zone regions
								if (zoneRegion.hikey < presetRegion.lokey || zoneRegion.lokey > presetRegion.hikey) continue;
								if (zoneRegion.hivel < presetRegion.lovel || zoneRegion.lovel > presetRegion.hivel) continue;
								if (presetRegion.lokey > zoneRegion.lokey) zoneRegion.lokey = presetRegion.lokey;
								if (presetRegion.hikey < zoneRegion.hikey) zoneRegion.hikey = presetRegion.hikey;
								if (presetRegion.lovel > zoneRegion.lovel) zoneRegion.lovel = presetRegion.lovel;
								if (presetRegion.hivel < zoneRegion.hivel) zoneRegion.hivel = presetRegion.hivel;

								//sum regions
								tsf_region_operator(&zoneRegion, 0, TSF_NULL, &presetRegion);

								// EG times need to be converted from timecents to seconds.
								tsf_region_envtosecs(&zoneRegion.ampenv, TSF_TRUE);
								tsf_region_envtosecs(&zoneRegion.modenv, TSF_FALSE);

								// LFO times need to be converted from timecents to seconds.
								zoneRegion.delayModLFO = (zoneRegion.delayModLFO < -11950.0f ? 0.0f : tsf_timecents2Secsf(zoneRegion.delayModLFO));
								zoneRegion.delayVibLFO = (zoneRegion.delayVibLFO < -11950.0f ? 0.0f : tsf_timecents2Secsf(zoneRegion.delayVibLFO));

								// Fixup sample positions
								pshdr = &hydra->shdrs[pigen->genAmount.wordAmount];
								zoneRegion.offset += pshdr->start;
								zoneRegion.end += pshdr->end;
								zoneRegion.loop_start += pshdr->startLoop;
								zoneRegion.loop_end += pshdr->endLoop;
								if (pshdr->endLoop > 0) zoneRegion.loop_end -= 1;
								if (zoneRegion.loop_end > fontSampleCount) zoneRegion.loop_end = fontSampleCount;
								if (zoneRegion.pitch_keycenter == -1) zoneRegion.pitch_keycenter = pshdr->originalPitch;
								zoneRegion.tune += pshdr->pitchCorrection;
								zoneRegion.sample_rate = pshdr->sampleRate;
								if (zoneRegion.end && zoneRegion.end < fontSampleCount) zoneRegion.end++;
								else zoneRegion.end = fontSampleCount;

								if (!tsf_region_mods(res, &zoneRegion, tsf_sf2_default_mods, (int)(sizeof(tsf_sf2_default_mods) / sizeof(tsf_sf2_default_mods[0])), imods, imodNum, pmods, pmodNum)) return 0;

								preset->regions[region_index] = zoneRegion;
								region_index++;
								hadSampleID = 1;
							}
							else tsf_region_operator(&zoneRegion, pigen->genOper, &pigen->genAmount, TSF_NULL);
						}

						// Handle instrument's global zone.
						if (pibag == hydra->ibags + pinst->instBagNdx && !hadSampleID)
						{
							instRegion = zoneRegion;
							globalImods = zoneImods, globalImodNum = zoneImodNum;
						}
					}
					hadGenInstrument = 1;
				}
				else tsf_region_operator(&presetRegion, ppgen->genOper, &ppgen->genAmount, TSF_NULL);
			}

			// Handle preset's global zone.
			if (ppbag == hydra->pbags + pphdr->presetBagNdx && !hadGenInstrument)
			{
				globalRegion = presetRegion;
				globalPmods = zonePmods, globalPmodNum = zonePmodNum;
			}
		}
	}
	return 1;
}

#ifdef STB_VORBIS_INCLUDE_STB_VORBIS_H
static int tsf_decode_ogg(const tsf_u8 *pSmpl, const tsf_u8 *pSmplEnd, short** pRes, tsf_u32* pResNum, tsf_u32* pResMax, tsf_u32 resInitial)
{
	short *res = *pRes, *oldres; tsf_u32 resNum = *pResNum; tsf_u32 resMax = *pResMax; stb_vorbis *v; int i;

	// Use whatever stb_vorbis API that is available (either pull or push)
	#if !defined(STB_VORBIS_NO_PULLDATA_API) && !defined(STB_VORBIS_NO_FROMMEMORY)
	v = stb_vorbis_open_memory(pSmpl, (int)(pSmplEnd - pSmpl), TSF_NULL, TSF_NULL);
	#else
	{ int use, err; v = stb_vorbis_open_pushdata(pSmpl, (int)(pSmplEnd - pSmpl), &use, &err, TSF_NULL); pSmpl += use; }
	#endif
	if (v == TSF_NULL) return 0;

	for (;;)
	{
		float** outputs; int n_samples;

		// Decode one frame of vorbis samples with whatever stb_vorbis API that is available
		#if !defined(STB_VORBIS_NO_PULLDATA_API) && !defined(STB_VORBIS_NO_FROMMEMORY)
		n_samples = stb_vorbis_get_frame_float(v, TSF_NULL, &outputs);
		if (!n_samples) break;
		#else
		if (pSmpl >= pSmplEnd) break;
		{ int use = stb_vorbis_decode_frame_pushdata(v, pSmpl, (int)(pSmplEnd - pSmpl), TSF_NULL, &outputs, &n_samples); pSmpl += use; }
		if (!n_samples) continue;
		#endif

		// Expand our output buffer if necessary then copy over the decoded frame samples
		resNum += n_samples;
		if (resNum > resMax)
		{
			do { resMax += (resMax ? (resMax < 1048576 ? resMax : 1048576) : resInitial); } while (resNum > resMax);
			oldres = res;
			res = (short*)TSF_REALLOC(res, resMax * sizeof(short));
			if (!res) { *pRes = oldres; stb_vorbis_close(v); return 0; }
		}
		for (i = 0; i < n_samples; i++)
		{
			float s = outputs[0][i] * 32767.0f;
			res[resNum - n_samples + i] = (short)(s >= 32767.0f ? 32767 : s <= -32767.0f ? -32767 : (s < 0 ? s - 0.5f : s + 0.5f));
		}
	}
	stb_vorbis_close(v);
	*pRes = res; *pResNum = resNum; *pResMax = resMax;
	return 1;
}

static int tsf_decode_sf3_samples(const void* rawBuffer, short** pFloatBuffer, unsigned int* pSmplCount, struct tsf_hydra *hydra)
{
	const tsf_u8* smplBuffer = (const tsf_u8*)rawBuffer;
	tsf_u32 smplLength = *pSmplCount, resNum = 0, resMax = 0, resInitial = (smplLength > 0x100000 ? (smplLength & ~0xFFFFF) : 65536);
	short *res = TSF_NULL, *oldres;
	int i, shdrLast = hydra->shdrNum - 1, is_sf3 = 0;
	for (i = 0; i <= shdrLast; i++)
	{
		struct tsf_hydra_shdr *shdr = &hydra->shdrs[i];
		if (shdr->sampleType & 0x30) // compression flags (sometimes Vorbis flag)
		{
			const tsf_u8 *pSmpl = smplBuffer + shdr->start, *pSmplEnd = smplBuffer + shdr->end;
			if (pSmpl + 4 > pSmplEnd || !TSF_FourCCEquals(pSmpl, "OggS"))
			{
				shdr->start = shdr->end = shdr->startLoop = shdr->endLoop = 0;
				continue;
			}

			// Fix up sample indices in shdr (end index is set after decoding)
			shdr->start = resNum;
			shdr->startLoop += resNum;
			shdr->endLoop += resNum;
			if (!tsf_decode_ogg(pSmpl, pSmplEnd, &res, &resNum, &resMax, resInitial)) { TSF_FREE(res); return 0; }
			shdr->end = resNum;
			is_sf3 = 1;
		}
		else // raw PCM sample
		{
			short *out; short *in = (short*)smplBuffer + resNum, *inEnd; tsf_u32 oldResNum = resNum;
			if (is_sf3) // Fix up sample indices in shdr
			{
				tsf_u32 fix_offset = resNum - shdr->start;
				in -= fix_offset;
				shdr->start = resNum;
				shdr->end += fix_offset;
				shdr->startLoop += fix_offset;
				shdr->endLoop += fix_offset;
			}
			inEnd = in + ((shdr->end >= shdr->endLoop ? shdr->end : shdr->endLoop) - resNum);
			if (i == shdrLast || (tsf_u8*)inEnd > (smplBuffer + smplLength)) inEnd = (short*)(smplBuffer + smplLength);
			if (inEnd <= in) continue;

			// expand our output buffer if necessary then convert the PCM data from short to float
			resNum += (tsf_u32)(inEnd - in);
			if (resNum > resMax)
			{
				do { resMax += (resMax ? (resMax < 1048576 ? resMax : 1048576) : resInitial); } while (resNum > resMax);
				oldres = res;
				res = (short*)TSF_REALLOC(res, resMax * sizeof(short));
				if (!res) { TSF_FREE(oldres); return 0; }
			}

			// Copy the samples
			for (out = res + oldResNum; in < inEnd;)
				*(out++) = *(in++);
		}
	}

	// Trim the sample buffer down then return success (unless out of memory)
	if (!(*pFloatBuffer = (short*)TSF_REALLOC(res, resNum * sizeof(short)))) *pFloatBuffer = res;
	*pSmplCount = resNum;
	return (res ? 1 : 0);
}
#endif

static int tsf_load_samples(void** pRawBuffer, short** pFloatBuffer, unsigned int* pSmplCount, struct tsf_riffchunk *chunkSmpl, struct tsf_stream* stream)
{
	#ifdef STB_VORBIS_INCLUDE_STB_VORBIS_H
	// With OGG Vorbis support we cannot pre-allocate the memory for tsf_decode_sf3_samples
	tsf_u32 resNum, resMax; short* oldres;
	*pSmplCount = chunkSmpl->size;
	*pRawBuffer = (void*)TSF_MALLOC(*pSmplCount);
	if (!*pRawBuffer || !stream->read(stream->data, *pRawBuffer, chunkSmpl->size)) return 0;
	if (chunkSmpl->id[3] != 'o') return 1;

	// Decode custom .sfo 'smpo' format where all samples are in a single ogg stream
	resNum = resMax = 0;
	if (!tsf_decode_ogg((tsf_u8*)*pRawBuffer, (tsf_u8*)*pRawBuffer + chunkSmpl->size, pFloatBuffer, &resNum, &resMax, 65536)) return 0;
	oldres = *pFloatBuffer;
	if (!(*pFloatBuffer = (short*)TSF_REALLOC(*pFloatBuffer, resNum * sizeof(short)))) *pFloatBuffer = oldres;
	*pSmplCount = resNum;
	return (*pFloatBuffer ? 1 : 0);
	#else
	// The samples are used as they are
	(void)pRawBuffer;
	*pSmplCount = chunkSmpl->size / (unsigned int)sizeof(short);
	*pFloatBuffer = (short*)TSF_MALLOC(*pSmplCount * sizeof(short));
	if (!*pFloatBuffer || !stream->read(stream->data, *pFloatBuffer, *pSmplCount * sizeof(short))) return 0;
	return 1;
	#endif
}

static int tsf_voice_envelope_release_samples(struct tsf_voice_envelope* e, float outSampleRate)
{
	return (int)((e->parameters.release <= 0 ? TSF_FASTRELEASETIME : e->parameters.release) * outSampleRate);
}

static void tsf_voice_envelope_nextsegment(struct tsf_voice_envelope* e, short active_segment, float outSampleRate)
{
	switch (active_segment)
	{
		case TSF_SEGMENT_NONE:
			e->samplesUntilNextSegment = (int)(e->parameters.delay * outSampleRate);
			if (e->samplesUntilNextSegment > 0)
			{
				e->segment = TSF_SEGMENT_DELAY;
				e->segmentIsExponential = TSF_FALSE;
				e->level = 0.0;
				e->slope = 0.0;
				return;
			}
			/* fall through */
		case TSF_SEGMENT_DELAY:
			e->samplesUntilNextSegment = (int)(e->parameters.attack * outSampleRate);
			if (e->samplesUntilNextSegment > 0)
			{
				e->segment = TSF_SEGMENT_ATTACK;
				e->segmentIsExponential = TSF_FALSE;
				e->level = 0.0f;
				e->slope = 1.0f / e->samplesUntilNextSegment;
				return;
			}
			/* fall through */
		case TSF_SEGMENT_ATTACK:
			e->samplesUntilNextSegment = (int)(e->parameters.hold * outSampleRate);
			if (e->samplesUntilNextSegment > 0)
			{
				e->segment = TSF_SEGMENT_HOLD;
				e->segmentIsExponential = TSF_FALSE;
				e->level = 1.0f;
				e->slope = 0.0f;
				return;
			}
			/* fall through */
		case TSF_SEGMENT_HOLD:
			e->samplesUntilNextSegment = (int)(e->parameters.decay * outSampleRate);
			if (e->samplesUntilNextSegment > 0)
			{
				e->segment = TSF_SEGMENT_DECAY;
				e->level = 1.0f;
				if (e->isAmpEnv)
				{
					// Falls by 96 dB in the decay time (SF2 and DLS, FluidSynth; LinuxSampler: 80 dB)
					float mysterySlope = -11.0524f / e->samplesUntilNextSegment;
					e->slope = TSF_EXPF(mysterySlope);
					e->segmentIsExponential = TSF_TRUE;
					if (e->parameters.sustain > 0.0f)
					{
						// Again, this is following LinuxSampler's example, which is similar to
						// SF2-style decay, where "decay" specifies the time it would take to
						// get to zero, not to the sustain level.  The SFZ spec is not that
						// specific about what "decay" means, so perhaps it's really supposed
						// to specify the time to reach the sustain level.
						e->samplesUntilNextSegment = (int)(TSF_LOG(e->parameters.sustain) / mysterySlope);
					}
				}
				else
				{
					e->slope = -1.0f / e->samplesUntilNextSegment;
					e->samplesUntilNextSegment = (int)(e->parameters.decay * (1.0f - e->parameters.sustain) * outSampleRate);
					e->segmentIsExponential = TSF_FALSE;
				}
				return;
			}
			/* fall through */
		case TSF_SEGMENT_DECAY:
			e->segment = TSF_SEGMENT_SUSTAIN;
			e->level = e->parameters.sustain;
			e->slope = 0.0f;
			e->samplesUntilNextSegment = 0x7FFFFFFF;
			e->segmentIsExponential = TSF_FALSE;
			return;
		case TSF_SEGMENT_SUSTAIN:
			e->segment = TSF_SEGMENT_RELEASE;
			e->samplesUntilNextSegment = tsf_voice_envelope_release_samples(e, outSampleRate);
			if (e->isAmpEnv)
			{
				// Falls by 96 dB in the release time (SF2 and DLS, FluidSynth; LinuxSampler: 80 dB)
				float mysterySlope = -11.0524f / e->samplesUntilNextSegment;
				e->slope = TSF_EXPF(mysterySlope);
				e->segmentIsExponential = TSF_TRUE;
			}
			else
			{
				e->slope = -e->level / e->samplesUntilNextSegment;
				e->segmentIsExponential = TSF_FALSE;
			}
			return;
		case TSF_SEGMENT_RELEASE:
		default:
			e->segment = TSF_SEGMENT_DONE;
			e->segmentIsExponential = TSF_FALSE;
			e->level = e->slope = 0.0f;
			e->samplesUntilNextSegment = 0x7FFFFFF;
	}
}

static void tsf_voice_envelope_setup(struct tsf_voice_envelope* e, struct tsf_envelope* new_parameters, int midiNoteNumber, short midiVelocity, TSF_BOOL isAmpEnv, float outSampleRate)
{
	e->parameters = *new_parameters;
	if (e->parameters.keynumToHold)
	{
		e->parameters.hold += e->parameters.keynumToHold * (60.0f - midiNoteNumber);
		e->parameters.hold = (e->parameters.hold < -10000.0f ? 0.0f : tsf_timecents2Secsf(e->parameters.hold));
	}
	if (e->parameters.keynumToDecay)
	{
		e->parameters.decay += e->parameters.keynumToDecay * (60.0f - midiNoteNumber);
		e->parameters.decay = (e->parameters.decay < -10000.0f ? 0.0f : tsf_timecents2Secsf(e->parameters.decay));
	}
	e->midiVelocity = midiVelocity;
	e->isAmpEnv = isAmpEnv;
	tsf_voice_envelope_nextsegment(e, TSF_SEGMENT_NONE, outSampleRate);
}

static void tsf_voice_envelope_process(struct tsf_voice_envelope* e, int numSamples, float outSampleRate)
{
	if (e->slope)
	{
		if (e->segmentIsExponential) e->level *= TSF_POWF(e->slope, (float)numSamples);
		else e->level += (e->slope * numSamples);
	}
	if ((e->samplesUntilNextSegment -= numSamples) <= 0)
		tsf_voice_envelope_nextsegment(e, e->segment, outSampleRate);
}

static void tsf_voice_lowpass_setup(struct tsf_voice_lowpass* e, float Fc)
{
	// Lowpass filter from http://www.earlevel.com/main/2012/11/26/biquad-c-source-code/
	double K = TSF_TAN(TSF_PI * Fc), KK = K * K;
	double norm = 1 / (1 + K * e->QInv + KK);
	e->a0 = KK * norm;
	e->a1 = 2 * e->a0;
	e->b1 = 2 * (KK - 1) * norm;
	e->b2 = (1 - K * e->QInv + KK) * norm;
}

// Cutoff in cents to a fraction of the sample rate: FluidSynth keeps it from 5 Hz to 0.45 times the sample rate
// (at 0.45 the filter is left out here)
static float tsf_lowpass_fc(float cents, float outSampleRate)
{
	float fc = tsf_cents2Hertz(cents < 13500.0f ? cents : 13500.0f) / outSampleRate;
	if (fc < 5.0f / outSampleRate) fc = 5.0f / outSampleRate;
	return (fc < 0.45f ? fc : 0.45f);
}

static float tsf_voice_lowpass_process(struct tsf_voice_lowpass* e, double In)
{
	double Out = In * e->a0 + e->z1; e->z1 = In * e->a1 + e->z2 - e->b1 * Out; e->z2 = In * e->a0 - e->b2 * Out; return (float)Out;
}

static void tsf_voice_lfo_setup(struct tsf_voice_lfo* e, float delay, int freqCents, float outSampleRate)
{
	e->samplesUntil = (int)(delay * outSampleRate);
	e->delta = (4.0f * tsf_cents2Hertz((float)freqCents) / outSampleRate);
	e->level = 0;
}

static void tsf_voice_lfo_process(struct tsf_voice_lfo* e, int blockSamples)
{
	if (e->samplesUntil > blockSamples) { e->samplesUntil -= blockSamples; return; }
	e->level += e->delta * blockSamples;
	if      (e->level >  1.0f) { e->delta = -e->delta; e->level =  2.0f - e->level; }
	else if (e->level < -1.0f) { e->delta = -e->delta; e->level = -2.0f - e->level; }
}

static void tsf_voice_kill(struct tsf_voice* v)
{
	v->playingPreset = -1;
}

static void tsf_voice_end(tsf* f, struct tsf_voice* v)
{
	// if maxVoiceNum is set, assume that voice rendering and note queuing are on separate threads
	// so to minimize the chance that voice rendering would advance the segment at the same time
	// we just do it twice here and hope that it sticks
	int repeats = (f->maxVoiceNum ? 2 : 1);
	while (repeats--)
	{
		tsf_voice_envelope_nextsegment(&v->ampenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
		tsf_voice_envelope_nextsegment(&v->modenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
		if (v->region.loop_mode == TSF_LOOPMODE_SUSTAIN)
		{
			// Continue playing, but stop looping.
			v->loopEnd = v->loopStart;
		}
	}
}

static void tsf_voice_endquick(tsf* f, struct tsf_voice* v)
{
	// if maxVoiceNum is set, assume that voice rendering and note queuing are on separate threads
	// so to minimize the chance that voice rendering would advance the segment at the same time
	// we just do it twice here and hope that it sticks
	int repeats = (f->maxVoiceNum ? 2 : 1);
	while (repeats--)
	{
		v->ampenv.parameters.release = 0.0f; tsf_voice_envelope_nextsegment(&v->ampenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
		v->modenv.parameters.release = 0.0f; tsf_voice_envelope_nextsegment(&v->modenv, TSF_SEGMENT_SUSTAIN, f->outSampleRate);
	}
}

static void tsf_voice_calcpitchratio(struct tsf_voice* v, float pitchShift, float outSampleRate)
{
	double note = v->playingKey + v->region.transpose + v->region.tune / 100.0;
	double adjustedPitch = v->region.pitch_keycenter + (note - v->region.pitch_keycenter) * (v->region.pitch_keytrack / 100.0);
	if (pitchShift) adjustedPitch += pitchShift;
	v->pitchInputTimecents = adjustedPitch * 100.0;
	v->pitchOutputFactor = v->region.sample_rate / (tsf_timecents2Secsd(v->region.pitch_keycenter * 100.0) * outSampleRate);
}

static void tsf_voice_render(tsf* f, struct tsf_voice* v, float* outputBuffer, int numSamples)
{
	struct tsf_region* region = &v->region;
	const short* input = f->fontSamples;
	float* rev = (region->reverbSend > 0.0f ? f->reverbInput : TSF_NULL);
	float* outL = outputBuffer;
	float* outR = (f->outputmode == TSF_STEREO_UNWEAVED ? outL + numSamples : TSF_NULL);

	// Cache some values, to give them at least some chance of ending up in registers.
	TSF_BOOL updateModEnv = (region->modEnvToPitch || region->modEnvToFilterFc);
	TSF_BOOL updateModLFO = (v->modlfo.delta && (region->modLfoToPitch || region->modLfoToFilterFc || region->modLfoToVolume));
	TSF_BOOL updateVibLFO = (v->viblfo.delta && (region->vibLfoToPitch));
	TSF_BOOL isLooping    = (v->loopStart < v->loopEnd);
	unsigned int tmpLoopStart = v->loopStart, tmpLoopEnd = v->loopEnd;
	double tmpSampleEndDbl = (double)region->end, tmpLoopEndDbl = (double)tmpLoopEnd + 1.0;
	double tmpSourceSamplePosition = v->sourceSamplePosition;
	struct tsf_voice_lowpass tmpLowpass = v->lowpass;

	TSF_BOOL dynamicLowpass = (region->modLfoToFilterFc || region->modEnvToFilterFc);
	float tmpSampleRate = f->outSampleRate, tmpInitialFilterFc, tmpModLfoToFilterFc, tmpModEnvToFilterFc;

	TSF_BOOL dynamicPitchRatio = (region->modLfoToPitch || region->modEnvToPitch || region->vibLfoToPitch);
	double pitchRatio;
	float tmpModLfoToPitch, tmpVibLfoToPitch, tmpModEnvToPitch;

	TSF_BOOL dynamicGain = (region->modLfoToVolume != 0);
	float noteGain = 0, tmpModLfoToVolume;

	if (dynamicLowpass) tmpInitialFilterFc = (float)region->initialFilterFc, tmpModLfoToFilterFc = (float)region->modLfoToFilterFc, tmpModEnvToFilterFc = (float)region->modEnvToFilterFc;
	else tmpInitialFilterFc = 0, tmpModLfoToFilterFc = 0, tmpModEnvToFilterFc = 0;

	if (dynamicPitchRatio) pitchRatio = 0, tmpModLfoToPitch = (float)region->modLfoToPitch, tmpVibLfoToPitch = (float)region->vibLfoToPitch, tmpModEnvToPitch = (float)region->modEnvToPitch;
	else pitchRatio = tsf_timecents2Secsd(v->pitchInputTimecents) * v->pitchOutputFactor, tmpModLfoToPitch = 0, tmpVibLfoToPitch = 0, tmpModEnvToPitch = 0;

	if (dynamicGain) tmpModLfoToVolume = (float)region->modLfoToVolume * 0.1f;
	else noteGain = tsf_decibelsToGain(v->noteGainDB), tmpModLfoToVolume = 0;

	while (numSamples)
	{
		float gainMono, gainLeft, gainRight, gainReverb;
		int blockSamples = (numSamples > TSF_RENDER_EFFECTSAMPLEBLOCK ? TSF_RENDER_EFFECTSAMPLEBLOCK : numSamples);
		numSamples -= blockSamples;

		if (dynamicLowpass)
		{
			float fres = tmpInitialFilterFc + v->modlfo.level * tmpModLfoToFilterFc + v->modenv.level * tmpModEnvToFilterFc;
			float lowpassFc = tsf_lowpass_fc(fres, tmpSampleRate);
			tmpLowpass.active = (lowpassFc < 0.45f);
			if (tmpLowpass.active) tsf_voice_lowpass_setup(&tmpLowpass, lowpassFc);
		}

		if (dynamicPitchRatio)
			pitchRatio = tsf_timecents2Secsd(v->pitchInputTimecents + (v->modlfo.level * tmpModLfoToPitch + v->viblfo.level * tmpVibLfoToPitch + v->modenv.level * tmpModEnvToPitch)) * v->pitchOutputFactor;

		if (dynamicGain)
			noteGain = tsf_decibelsToGain(v->noteGainDB + (v->modlfo.level * tmpModLfoToVolume));

		gainMono = noteGain * v->ampenv.level;
		gainReverb = gainMono * region->reverbSend;

		// Update EG.
		tsf_voice_envelope_process(&v->ampenv, blockSamples, tmpSampleRate);
		if (updateModEnv) tsf_voice_envelope_process(&v->modenv, blockSamples, tmpSampleRate);

		// Update LFOs.
		if (updateModLFO) tsf_voice_lfo_process(&v->modlfo, blockSamples);
		if (updateVibLFO) tsf_voice_lfo_process(&v->viblfo, blockSamples);

		switch (f->outputmode)
		{
			case TSF_STEREO_INTERLEAVED:
				gainLeft = gainMono * v->panFactorLeft, gainRight = gainMono * v->panFactorRight;
				while (blockSamples-- && tmpSourceSamplePosition < tmpSampleEndDbl)
				{
					unsigned int pos = (unsigned int)tmpSourceSamplePosition, nextPos = (pos >= tmpLoopEnd && isLooping ? tmpLoopStart : pos + 1);

					// Simple linear interpolation.
					float alpha = (float)(tmpSourceSamplePosition - pos), val = (input[pos] * (1.0f - alpha) + input[nextPos] * alpha) * (1.0f / 32767.0f);

					// Low-pass filter.
					if (tmpLowpass.active) val = tsf_voice_lowpass_process(&tmpLowpass, val);
					if (rev) *rev++ += val * gainReverb;

					*outL++ += val * gainLeft;
					*outL++ += val * gainRight;

					// Next sample.
					tmpSourceSamplePosition += pitchRatio;
					if (tmpSourceSamplePosition >= tmpLoopEndDbl && isLooping) tmpSourceSamplePosition -= (tmpLoopEnd - tmpLoopStart + 1.0);
				}
				break;

			case TSF_STEREO_UNWEAVED:
				gainLeft = gainMono * v->panFactorLeft, gainRight = gainMono * v->panFactorRight;
				while (blockSamples-- && tmpSourceSamplePosition < tmpSampleEndDbl)
				{
					unsigned int pos = (unsigned int)tmpSourceSamplePosition, nextPos = (pos >= tmpLoopEnd && isLooping ? tmpLoopStart : pos + 1);

					// Simple linear interpolation.
					float alpha = (float)(tmpSourceSamplePosition - pos), val = (input[pos] * (1.0f - alpha) + input[nextPos] * alpha) * (1.0f / 32767.0f);

					// Low-pass filter.
					if (tmpLowpass.active) val = tsf_voice_lowpass_process(&tmpLowpass, val);
					if (rev) *rev++ += val * gainReverb;

					*outL++ += val * gainLeft;
					*outR++ += val * gainRight;

					// Next sample.
					tmpSourceSamplePosition += pitchRatio;
					if (tmpSourceSamplePosition >= tmpLoopEndDbl && isLooping) tmpSourceSamplePosition -= (tmpLoopEnd - tmpLoopStart + 1.0);
				}
				break;

			case TSF_MONO:
				while (blockSamples-- && tmpSourceSamplePosition < tmpSampleEndDbl)
				{
					unsigned int pos = (unsigned int)tmpSourceSamplePosition, nextPos = (pos >= tmpLoopEnd && isLooping ? tmpLoopStart : pos + 1);

					// Simple linear interpolation.
					float alpha = (float)(tmpSourceSamplePosition - pos), val = (input[pos] * (1.0f - alpha) + input[nextPos] * alpha) * (1.0f / 32767.0f);

					// Low-pass filter.
					if (tmpLowpass.active) val = tsf_voice_lowpass_process(&tmpLowpass, val);
					if (rev) *rev++ += val * gainReverb;

					*outL++ += val * gainMono;

					// Next sample.
					tmpSourceSamplePosition += pitchRatio;
					if (tmpSourceSamplePosition >= tmpLoopEndDbl && isLooping) tmpSourceSamplePosition -= (tmpLoopEnd - tmpLoopStart + 1.0);
				}
				break;
		}

		if (tmpSourceSamplePosition >= tmpSampleEndDbl || v->ampenv.segment == TSF_SEGMENT_DONE)
		{
			tsf_voice_kill(v);
			return;
		}
	}

	v->sourceSamplePosition = tmpSourceSamplePosition;
	if (tmpLowpass.active || dynamicLowpass) v->lowpass = tmpLowpass;
}

TSFDEF tsf* tsf_load(struct tsf_stream* stream)
{
	tsf* res = TSF_NULL;
	struct tsf_riffchunk chunkHead;
	struct tsf_riffchunk chunkList;
	struct tsf_hydra hydra;
	void* rawBuffer = TSF_NULL;
	short* floatBuffer = TSF_NULL;
	tsf_u32 smplCount = 0;

	if (!tsf_riffchunk_read(TSF_NULL, &chunkHead, stream) || !TSF_FourCCEquals(chunkHead.id, "sfbk"))
	{
		//if (e) *e = TSF_INVALID_NOSF2HEADER;
		return res;
	}

	// Read hydra and locate sample data.
	TSF_MEMSET(&hydra, 0, sizeof(hydra));
	while (tsf_riffchunk_read(&chunkHead, &chunkList, stream))
	{
		struct tsf_riffchunk chunk;
		if (TSF_FourCCEquals(chunkList.id, "pdta"))
		{
			while (tsf_riffchunk_read(&chunkList, &chunk, stream))
			{
				#define HandleChunk(chunkName) (TSF_FourCCEquals(chunk.id, #chunkName) && !(chunk.size % chunkName##SizeInFile)) \
					{ \
						int num = chunk.size / chunkName##SizeInFile, i; \
						hydra.chunkName##Num = num; \
						hydra.chunkName##s = (struct tsf_hydra_##chunkName*)TSF_MALLOC(num * sizeof(struct tsf_hydra_##chunkName)); \
						if (!hydra.chunkName##s) goto out_of_memory; \
						for (i = 0; i < num; ++i) tsf_hydra_read_##chunkName(&hydra.chunkName##s[i], stream); \
					}
				enum
				{
					phdrSizeInFile = 38, pbagSizeInFile =  4, pmodSizeInFile = 10,
					pgenSizeInFile =  4, instSizeInFile = 22, ibagSizeInFile =  4,
					imodSizeInFile = 10, igenSizeInFile =  4, shdrSizeInFile = 46
				};
				if      HandleChunk(phdr) else if HandleChunk(pbag) else if HandleChunk(pmod)
				else if HandleChunk(pgen) else if HandleChunk(inst) else if HandleChunk(ibag)
				else if HandleChunk(imod) else if HandleChunk(igen) else if HandleChunk(shdr)
				else stream->skip(stream->data, chunk.size);
				#undef HandleChunk
			}
		}
		else if (TSF_FourCCEquals(chunkList.id, "sdta"))
		{
			while (tsf_riffchunk_read(&chunkList, &chunk, stream))
			{
				if ((TSF_FourCCEquals(chunk.id, "smpl")
						#ifdef STB_VORBIS_INCLUDE_STB_VORBIS_H
						|| TSF_FourCCEquals(chunk.id, "smpo")
						#endif
					) && !rawBuffer && !floatBuffer && chunk.size >= sizeof(short))
				{
					if (!tsf_load_samples(&rawBuffer, &floatBuffer, &smplCount, &chunk, stream)) goto out_of_memory;
				}
				else stream->skip(stream->data, chunk.size);
			}
		}
		else stream->skip(stream->data, chunkList.size);
	}
	if (!hydra.phdrs || !hydra.pbags || !hydra.pmods || !hydra.pgens || !hydra.insts || !hydra.ibags || !hydra.imods || !hydra.igens || !hydra.shdrs)
	{
		//if (e) *e = TSF_INVALID_INCOMPLETE;
	}
	else if (!rawBuffer && !floatBuffer)
	{
		//if (e) *e = TSF_INVALID_NOSAMPLEDATA;
	}
	else
	{
		#ifdef STB_VORBIS_INCLUDE_STB_VORBIS_H
		if (!floatBuffer && !tsf_decode_sf3_samples(rawBuffer, &floatBuffer, &smplCount, &hydra)) goto out_of_memory;
		#endif
		res = (tsf*)TSF_MALLOC(sizeof(tsf));
		if (res) TSF_MEMSET(res, 0, sizeof(tsf));
		if (!res || !tsf_load_presets(res, &hydra, smplCount)) goto out_of_memory;
		res->outSampleRate = 44100.0f;
		res->fontSamples = floatBuffer;
		floatBuffer = TSF_NULL; // don't free below
	}
	if (0)
	{
		out_of_memory:
		TSF_FREE(res);
		res = TSF_NULL;
		//if (e) *e = TSF_OUT_OF_MEMORY;
	}
	TSF_FREE(hydra.phdrs); TSF_FREE(hydra.pbags); TSF_FREE(hydra.pmods);
	TSF_FREE(hydra.pgens); TSF_FREE(hydra.insts); TSF_FREE(hydra.ibags);
	TSF_FREE(hydra.imods); TSF_FREE(hydra.igens); TSF_FREE(hydra.shdrs);
	TSF_FREE(rawBuffer);   TSF_FREE(floatBuffer);
	return res;
}

// DLS --------------------------------------------------------------------------------------------
// Downloadable Sounds level 1 (Windows' gm.dls) and 2, read like FluidSynth 2.6's fluid_dls.cpp:
// the articulation of an instrument or of a region becomes SF2 generators and modulators.

#define TSF_DLS_U16(p) ((tsf_u16)((p)[0] | ((p)[1] << 8)))
#define TSF_DLS_U32(p) ((tsf_u32)(p)[0] | ((tsf_u32)(p)[1] << 8) | ((tsf_u32)(p)[2] << 16) | ((tsf_u32)(p)[3] << 24))
// Moves the transform of the control to the source (DLS 2 transform bits: source in 10-15, control in 4-9)
#define TSF_DLS_CTL_TO_SRC(trn) ((tsf_u16)((((trn) << 6) & 0xFC00) | ((trn) & 0xF)))
#define TSF_DLS_SAMPLE_PADDING 8 // silence after each wave: the interpolation reads one sample past the end

struct tsf_dls_chunk { const tsf_u8 *id, *type, *data; tsf_u32 size; };
struct tsf_dls_wsmp { TSF_BOOL present, loop; int unityNote, fineTune, gain; tsf_u32 loopType, loopStart, loopLength; };
struct tsf_dls_wave { const tsf_u8* data; int bits; tsf_u32 start, length, sampleRate; struct tsf_dls_wsmp wsmp; };
struct tsf_dls_art
{
	float gen[61]; // SF2 generators the articulation sets (the DLS defaults of the LFOs if it doesn't)
	TSF_BOOL set[61];
	struct tsf_modulator mods[64];
	int modNum;
	float keyToPitch; // cents per 128 keys (12800: the usual 100 per key)
};

// The next chunk of [*pos, end): LIST and RIFF chunks have a type and the data after it
static TSF_BOOL tsf_dls_next(const tsf_u8** pos, const tsf_u8* end, struct tsf_dls_chunk* c)
{
	tsf_u32 size;
	if (end - *pos < 8) return TSF_FALSE;
	size = TSF_DLS_U32(*pos + 4);
	if (size > (tsf_u32)(end - *pos) - 8) return TSF_FALSE;
	c->id = *pos, c->data = *pos + 8, c->size = size, c->type = TSF_NULL;
	if ((TSF_FourCCEquals(c->id, "LIST") || TSF_FourCCEquals(c->id, "RIFF")) && size >= 4) c->type = c->data, c->data += 4, c->size -= 4;
	*pos += 8 + size;
	if ((size & 1) && *pos < end) (*pos)++;
	return TSF_TRUE;
}

static TSF_BOOL tsf_dls_is(const struct tsf_dls_chunk* c, const char* fourcc)
{
	const tsf_u8* id = (c->type ? c->type : c->id);
	return TSF_FourCCEquals(id, fourcc);
}

static void tsf_dls_read_wsmp(const struct tsf_dls_chunk* c, struct tsf_dls_wsmp* w)
{
	tsf_u32 cbSize;
	if (c->size < 20) return;
	cbSize = TSF_DLS_U32(c->data);
	if (cbSize < 20) cbSize = 20;
	w->present = TSF_TRUE;
	w->unityNote = TSF_DLS_U16(c->data + 4);
	w->fineTune = (short)TSF_DLS_U16(c->data + 6);
	w->gain = (int)TSF_DLS_U32(c->data + 8); // 1/655360 dB
	w->loop = (TSF_DLS_U32(c->data + 16) != 0 && cbSize <= c->size && c->size - cbSize >= 16);
	if (w->loop)
	{
		const tsf_u8* l = c->data + cbSize;
		w->loopType = TSF_DLS_U32(l + 4), w->loopStart = TSF_DLS_U32(l + 8), w->loopLength = TSF_DLS_U32(l + 12);
	}
}

// A wave of the pool: mono 8 or 16-bit PCM (others are left out)
static void tsf_dls_read_wave(const tsf_u8* pos, const tsf_u8* end, struct tsf_dls_wave* w)
{
	struct tsf_dls_chunk wave, c;
	tsf_u32 format = 0, channels = 0, bytes = 0;
	if (!tsf_dls_next(&pos, end, &wave) || !tsf_dls_is(&wave, "wave")) return;
	for (pos = wave.data; tsf_dls_next(&pos, wave.data + wave.size, &c);)
	{
		if (tsf_dls_is(&c, "fmt ") && c.size >= 16)
			format = TSF_DLS_U16(c.data), channels = TSF_DLS_U16(c.data + 2), w->sampleRate = TSF_DLS_U32(c.data + 4), w->bits = TSF_DLS_U16(c.data + 14);
		else if (tsf_dls_is(&c, "wsmp")) tsf_dls_read_wsmp(&c, &w->wsmp);
		else if (tsf_dls_is(&c, "data")) w->data = c.data, bytes = c.size;
	}
	if (format != 1 || channels != 1 || (w->bits != 8 && w->bits != 16) || !w->data || !w->sampleRate) { w->data = TSF_NULL; return; }
	w->length = bytes / (w->bits / 8);
}

static void tsf_dls_art_init(struct tsf_dls_art* a)
{
	TSF_MEMSET(a, 0, sizeof(*a));
	a->keyToPitch = 12800.0f;
}

// What an articulation doesn't set is the DLS default: for the LFOs 5 Hz after 10 ms (SF2: 8.2 Hz at once).
// FluidSynth adds what an articulation sets to these, the DLS specification replaces them.
static void tsf_dls_art_defaults(struct tsf_dls_art* a)
{
	if (!a->set[22]) a->gen[22] = -851.3179f, a->set[22] = TSF_TRUE;
	if (!a->set[24]) a->gen[24] = -851.3179f, a->set[24] = TSF_TRUE;
	if (!a->set[21]) a->gen[21] = -7972.6274f, a->set[21] = TSF_TRUE;
	if (!a->set[23]) a->gen[23] = -7972.6274f, a->set[23] = TSF_TRUE;
}

// A DLS source with its transform as SF2 modulator source, -1 if not supported
static int tsf_dls_mod_source(tsf_u16 src, int curve, TSF_BOOL bipolar, TSF_BOOL inverted)
{
	int index;
	switch (src)
	{
		case 0x0000: return 0;                                                         // none
		case 0x0002: index = 2; break;                                                 // velocity
		case 0x0003: index = 3; break;                                                 // key number
		case 0x0007: index = 10; break;                                                // poly pressure
		case 0x0008: index = 13; break;                                                // channel pressure
		case 0x0006: index = 14; break;                                                // pitch wheel
		case 0x0100: index = 16; break;                                                // RPN 0: pitch bend range
		case 0x0081: case 0x0087: case 0x008A: case 0x008B: case 0x00DB: case 0x00DD: // CC 1, 7, 10, 11, 91, 93
			index = src; break;
		default: return -1;
	}
	if (curve > 3) return -1;
	return index | (inverted ? 0x100 : 0) | (bipolar ? 0x200 : 0) | (curve << 10);
}

// Adds a connection to a generator: its value if it has no source, else a modulator
static void tsf_dls_art_add(struct tsf_dls_art* a, int gen, tsf_u16 src, tsf_u16 ctl, tsf_u16 trn, float scale)
{
	struct tsf_modulator m;
	int s1, s2, i;
	if (!src && !ctl) { a->gen[gen] += scale; a->set[gen] = TSF_TRUE; return; } // one more of a kind adds (FluidSynth)
	// DLS 2 has no output transforms: one without a control is taken for the source's
	if ((trn & 0xF) && !((trn >> 10) & 0xF) && !ctl) trn = (tsf_u16)((trn & ~0x3C00) | ((trn & 0xF) << 10));
	s1 = tsf_dls_mod_source(src, (trn >> 10) & 0xF, (trn & 0x4000) != 0, (trn & 0x8000) != 0);
	s2 = tsf_dls_mod_source(ctl, (trn >> 4) & 0xF, (trn & 0x100) != 0, (trn & 0x200) != 0);
	if (s1 < 0 || s2 < 0) return;
	// MIDI volume, expression, pan and the pitch wheel are tsf_channel's
	if ((s1 & 0xFF) == 0x87 || (s1 & 0xFF) == 0x8A || (s1 & 0xFF) == 0x8B || (s1 & 0xFF) == 14 || (s1 & 0xFF) == 16) return;
	m.src = (tsf_u16)s1, m.amtSrc = (tsf_u16)s2, m.dest = (tsf_u16)gen, m.trans = 0, m.amount = scale;
	// Velocity to attenuation is meant inverted where a bank doesn't say so (FluidSynth)
	if ((m.src & 0xFF) == 2 && gen == 48 && ((m.src >> 10) & 1)) m.src |= 0x100;
	if (m.src == 0x0003 && !m.amtSrc && gen == 52) { a->keyToPitch = scale; return; }
	for (i = 0; i != a->modNum; i++)
		if (TSF_MOD_IDENTICAL(a->mods[i], m)) { a->mods[i].amount = scale; return; }
	if (a->modNum < 64) a->mods[a->modNum++] = m;
}

// A connection block (FluidSynth's convert_dls_connectionblock_to_art)
static void tsf_dls_art_block(struct tsf_dls_art* a, tsf_u16 src, tsf_u16 ctl, tsf_u16 dst, tsf_u16 trn, int scale16)
{
	float scale = scale16 / 65536.0f;
	int gen;
	if (dst == 0x0000 || dst == 0x0002 || dst == 0x0208 || dst == 0x030C) return; // none and reserved (gm.dls has those)
	if (!src && ctl) src = ctl, ctl = 0, trn = TSF_DLS_CTL_TO_SRC(trn);
	if (src == 0x0101 || src == 0x0102 || src == 0x0004) return; // RPN 1 and 2, EG1: not supported (FluidSynth neither)
	if (src == 0x0003 && !ctl && dst == 0x0005 && !trn) return; // key number generator: not supported
	// The LFOs and the second envelope are no modulator sources but generators of SF2, the control the source
	if (src == 0x0001 || src == 0x0009 || src == 0x0005)
	{
		if (src == 0x0001) gen = (dst == 0x0003 ? 5 : (dst == 0x0500 ? 10 : (dst == 0x0001 ? 13 : -1)));
		else if (src == 0x0009) gen = (dst == 0x0003 ? 6 : -1);
		else gen = (dst == 0x0003 ? 7 : (dst == 0x0500 ? 11 : -1));
		if (gen >= 0) tsf_dls_art_add(a, gen, ctl, 0, TSF_DLS_CTL_TO_SRC(trn), scale);
		return;
	}
	switch (dst)
	{
		case 0x0001: gen = 48; scale = -scale; break;                                    // gain: attenuation
		case 0x020A: gen = 37; a->gen[37] += 960.0f; a->set[37] = TSF_TRUE; scale *= -0.96f; break; // EG1 sustain level
		case 0x030E: gen = 29; a->gen[29] += 1000.0f; a->set[29] = TSF_TRUE; scale = -scale; break; // EG2 sustain level
		case 0x0003: gen = 52; break; // pitch (fine tune)
		case 0x0004: gen = 17; break; // pan
		case 0x0080: gen = 15; break; // chorus send
		case 0x0081: gen = 16; break; // reverb send
		case 0x0104: gen = 22; break; // LFO frequency
		case 0x0105: gen = 21; break; // LFO delay
		case 0x0114: gen = 24; break; // vibrato LFO frequency
		case 0x0115: gen = 23; break; // vibrato LFO delay
		case 0x0206: gen = 34; break; // EG1 attack
		case 0x0207: gen = 36; break; // EG1 decay
		case 0x0209: gen = 38; break; // EG1 release
		case 0x020B: gen = 33; break; // EG1 delay
		case 0x020C: gen = 35; break; // EG1 hold
		case 0x030A: gen = 26; break; // EG2 attack
		case 0x030B: gen = 28; break; // EG2 decay
		case 0x030D: gen = 30; break; // EG2 release
		case 0x030F: gen = 25; break; // EG2 delay
		case 0x0310: gen = 27; break; // EG2 hold
		case 0x0500: gen = 8; break;  // filter cutoff
		case 0x0501: gen = 9; break;  // filter resonance
		default: return;
	}
	tsf_dls_art_add(a, gen, src, ctl, trn, scale);
}

// The connection blocks of a lart or lar2 list
static void tsf_dls_read_lart(const struct tsf_dls_chunk* lart, struct tsf_dls_art* a)
{
	const tsf_u8* pos;
	struct tsf_dls_chunk c;
	for (pos = lart->data; tsf_dls_next(&pos, lart->data + lart->size, &c);)
	{
		TSF_BOOL art1 = tsf_dls_is(&c, "art1");
		tsf_u32 cbSize, num, i;
		if ((!art1 && !tsf_dls_is(&c, "art2")) || c.size < 8) continue;
		cbSize = TSF_DLS_U32(c.data), num = TSF_DLS_U32(c.data + 4);
		if (cbSize < 8 || cbSize > c.size || num > (c.size - cbSize) / 12) continue;
		for (i = 0; i != num; i++)
		{
			const tsf_u8* b = c.data + cbSize + 12 * i;
			tsf_u16 src = TSF_DLS_U16(b), ctl = TSF_DLS_U16(b + 2), dst = TSF_DLS_U16(b + 4), trn = TSF_DLS_U16(b + 6);
			if (art1) // DLS 1: one transform for source and control, the LFO is bipolar
			{
				trn = (tsf_u16)(((trn & 0xF) << 10) | ((trn & 0xF) << 4));
				if (src == 0x0001 || src == 0x0009) trn |= 0x4000;
				if (ctl == 0x0001 || ctl == 0x0009) trn |= 0x0100;
			}
			tsf_dls_art_block(a, src, ctl, dst, trn, (int)TSF_DLS_U32(b + 8));
		}
	}
}

// The generators an articulation sets (SF2 units), limited to their ranges like a SoundFont's
static void tsf_dls_region_gens(struct tsf_region* r, const struct tsf_dls_art* art)
{
	struct tsf_region none;
	int i;
	for (i = 0; i != 61; i++)
	{
		union tsf_hydra_genamount amount;
		float v = art->gen[i];
		if (!art->set[i]) continue;
		amount.shortAmount = (tsf_s16)(v < -32768.0f ? -32768 : (v > 32767.0f ? 32767 : (int)(v < 0 ? v - 0.5f : v + 0.5f)));
		tsf_region_operator(r, (tsf_u16)i, &amount, TSF_NULL);
	}
	TSF_MEMSET(&none, 0, sizeof(none));
	tsf_region_operator(r, 0, TSF_NULL, &none);
	// cB to dB without the EMU factor of SoundFont attenuation generators (FluidSynth neither)
	r->attenuation = (art->set[48] ? art->gen[48] * 0.1f : 0.0f);
}

// A region: 1 if made, 0 if it plays no wave, -1 if out of memory
static int tsf_dls_region(tsf* res, struct tsf_region* r, const struct tsf_dls_chunk* rgn, const struct tsf_dls_art* insArt, const struct tsf_dls_wave* waves, tsf_u32 waveNum)
{
	// Default modulators of FluidSynth's DLS reader that tsf doesn't handle itself (see tsf_sf2_default_mods)
	static const struct tsf_modulator defaults[] =
	{
		{ 0x0502,  48, 0, 0,  960.0f }, // velocity (negative concave) to attenuation
		{ 0x0081,   6, 0, 0,   50.0f }, // modulation wheel to vibrato LFO pitch depth
		{ 0x00DB,  16, 0, 0, 1000.0f }, // reverb depth (CC 91) to reverb send
	};
	struct tsf_dls_art rgnArt;
	const struct tsf_dls_art* art = insArt;
	const struct tsf_dls_wave* wave;
	struct tsf_dls_wsmp rgnWsmp, w;
	struct tsf_dls_chunk c;
	const tsf_u8* pos;
	TSF_BOOL hasRgnArt = TSF_FALSE;
	tsf_u32 waveIndex = 0xFFFFFFFF;

	tsf_region_clear(r, TSF_FALSE);
	TSF_MEMSET(&rgnWsmp, 0, sizeof(rgnWsmp));
	for (pos = rgn->data; tsf_dls_next(&pos, rgn->data + rgn->size, &c);)
	{
		if (tsf_dls_is(&c, "rgnh") && c.size >= 12)
		{
			tsf_u16 v;
			v = TSF_DLS_U16(c.data);     r->lokey = (unsigned char)(v > 127 ? 127 : v);
			v = TSF_DLS_U16(c.data + 2); r->hikey = (unsigned char)(v > 127 ? 127 : v);
			v = TSF_DLS_U16(c.data + 4); r->lovel = (unsigned char)(v > 127 ? 127 : v);
			v = TSF_DLS_U16(c.data + 6); r->hivel = (unsigned char)(v > 127 ? 127 : v);
			r->group = TSF_DLS_U16(c.data + 10); // key group: exclusive class
		}
		else if (tsf_dls_is(&c, "wlnk") && c.size >= 12) waveIndex = TSF_DLS_U32(c.data + 8);
		else if (tsf_dls_is(&c, "wsmp")) tsf_dls_read_wsmp(&c, &rgnWsmp);
		else if (tsf_dls_is(&c, "lart") || tsf_dls_is(&c, "lar2"))
		{
			if (!hasRgnArt) tsf_dls_art_init(&rgnArt), hasRgnArt = TSF_TRUE;
			tsf_dls_read_lart(&c, &rgnArt);
		}
	}
	if (hasRgnArt) tsf_dls_art_defaults(&rgnArt);
	if (waveIndex >= waveNum || !waves[waveIndex].data || !waves[waveIndex].length) return 0;
	wave = &waves[waveIndex];
	if (hasRgnArt) art = &rgnArt; // a region's articulation replaces the instrument's

	if (art) tsf_dls_region_gens(r, art);
	tsf_region_envtosecs(&r->ampenv, TSF_TRUE);
	tsf_region_envtosecs(&r->modenv, TSF_FALSE);
	r->delayModLFO = (r->delayModLFO < -11950.0f ? 0.0f : tsf_timecents2Secsf(r->delayModLFO));
	r->delayVibLFO = (r->delayVibLFO < -11950.0f ? 0.0f : tsf_timecents2Secsf(r->delayVibLFO));
	r->pitch_keytrack = (art ? (int)(art->keyToPitch / 128.0f + (art->keyToPitch < 0 ? -0.5f : 0.5f)) : 100);

	// The region's wave sample settings, else the wave's own
	w = (rgnWsmp.present ? rgnWsmp : wave->wsmp);
	if (!w.present) w.unityNote = 60;
	r->pitch_keycenter = (w.unityNote > 127 ? 127 : w.unityNote);
	r->tune += w.fineTune;
	r->attenuation -= w.gain / 655360.0f;
	r->sample_rate = wave->sampleRate;
	r->offset = wave->start;
	r->end = wave->start + wave->length;
	r->loop_mode = TSF_LOOPMODE_NONE;
	if (w.loop && w.loopLength && w.loopStart < wave->length)
	{
		tsf_u32 loopEnd = (w.loopLength > wave->length - w.loopStart ? wave->length : w.loopStart + w.loopLength);
		r->loop_mode = (w.loopType == 0 ? TSF_LOOPMODE_CONTINUOUS : TSF_LOOPMODE_SUSTAIN); // 1: loop until release
		r->loop_start = wave->start + w.loopStart;
		r->loop_end = wave->start + loopEnd - 1;
	}
	if (!tsf_region_mods(res, r, defaults, (int)(sizeof(defaults) / sizeof(defaults[0])), (art ? art->mods : TSF_NULL), (art ? art->modNum : 0), TSF_NULL, 0)) return -1;
	return 1;
}

// An instrument: 1 if made, 0 if out of memory
static int tsf_dls_instrument(tsf* res, const struct tsf_dls_chunk* ins, struct tsf_preset* preset, const struct tsf_dls_wave* waves, tsf_u32 waveNum)
{
	struct tsf_dls_art art;
	struct tsf_dls_chunk c, lrgn, info;
	const tsf_u8* pos;
	TSF_BOOL hasArt = TSF_FALSE;
	tsf_u32 bank = 0, program = 0;
	int regionNum = 0;

	TSF_MEMSET(&lrgn, 0, sizeof(lrgn));
	for (pos = ins->data; tsf_dls_next(&pos, ins->data + ins->size, &c);)
	{
		if (tsf_dls_is(&c, "insh") && c.size >= 12) bank = TSF_DLS_U32(c.data + 4), program = TSF_DLS_U32(c.data + 8);
		else if (tsf_dls_is(&c, "lrgn")) lrgn = c;
		else if (tsf_dls_is(&c, "lart") || tsf_dls_is(&c, "lar2"))
		{
			if (!hasArt) tsf_dls_art_init(&art), hasArt = TSF_TRUE;
			tsf_dls_read_lart(&c, &art);
		}
		else if (tsf_dls_is(&c, "INFO"))
		{
			const tsf_u8* ipos;
			for (ipos = c.data; tsf_dls_next(&ipos, c.data + c.size, &info);)
				if (tsf_dls_is(&info, "INAM"))
				{
					tsf_u32 n = (info.size < sizeof(preset->presetName) - 1 ? info.size : (tsf_u32)sizeof(preset->presetName) - 1);
					TSF_MEMCPY(preset->presetName, info.data, n);
				}
		}
	}
	// Drum kits are bank 128 for tsf_channel_set_presetnumber, a melodic bank is the bank select MSB (and LSB)
	preset->preset = (tsf_u16)(program & 0x7F);
	if (bank & 0x80000000) preset->bank = 128;
	else if (bank & 0x7F) preset->bank = (tsf_u16)((((bank >> 8) & 0x7F) << 7) | (bank & 0x7F));
	else preset->bank = (tsf_u16)((bank >> 8) & 0x7F);

	if (hasArt) tsf_dls_art_defaults(&art);
	if (lrgn.data)
		for (pos = lrgn.data; tsf_dls_next(&pos, lrgn.data + lrgn.size, &c);)
			if (tsf_dls_is(&c, "rgn ") || tsf_dls_is(&c, "rgn2")) regionNum++;
	preset->regions = (struct tsf_region*)TSF_MALLOC((regionNum ? regionNum : 1) * sizeof(struct tsf_region));
	if (!preset->regions) return 0;
	if (lrgn.data)
		for (pos = lrgn.data; tsf_dls_next(&pos, lrgn.data + lrgn.size, &c);)
			if (tsf_dls_is(&c, "rgn ") || tsf_dls_is(&c, "rgn2"))
			{
				int made = tsf_dls_region(res, &preset->regions[preset->regionNum], &c, (hasArt ? &art : TSF_NULL), waves, waveNum);
				if (made < 0) return 0;
				preset->regionNum += made;
			}
	return 1;
}

TSFDEF tsf* tsf_load_dls_memory(const void* buffer, int size)
{
	const tsf_u8 *file = (const tsf_u8*)buffer, *pos;
	struct tsf_dls_chunk riff, c, lins, ptbl, wvpl;
	struct tsf_dls_wave* waves = TSF_NULL;
	tsf_u32 waveNum, cbSize, i, sampleCount = 0;
	short* samples;
	tsf* res;
	int presetNum = 0;

	if (!buffer || size < 12) return TSF_NULL;
	pos = file;
	if (!tsf_dls_next(&pos, file + size, &riff) || !TSF_FourCCEquals(riff.id, "RIFF") || !tsf_dls_is(&riff, "DLS ")) return TSF_NULL;
	TSF_MEMSET(&lins, 0, sizeof(lins)); TSF_MEMSET(&ptbl, 0, sizeof(ptbl)); TSF_MEMSET(&wvpl, 0, sizeof(wvpl));
	for (pos = riff.data; tsf_dls_next(&pos, riff.data + riff.size, &c);)
	{
		if (tsf_dls_is(&c, "lins")) lins = c;
		else if (tsf_dls_is(&c, "ptbl")) ptbl = c;
		else if (tsf_dls_is(&c, "wvpl")) wvpl = c;
	}
	if (!lins.data || !ptbl.data || !wvpl.data || ptbl.size < 8) return TSF_NULL;

	// Waves: the pool table has the offset of each in the wave pool
	cbSize = TSF_DLS_U32(ptbl.data), waveNum = TSF_DLS_U32(ptbl.data + 4);
	if (cbSize < 8 || cbSize > ptbl.size || waveNum > (ptbl.size - cbSize) / 4) return TSF_NULL;
	waves = (struct tsf_dls_wave*)TSF_MALLOC((waveNum ? waveNum : 1) * sizeof(struct tsf_dls_wave));
	if (!waves) return TSF_NULL;
	TSF_MEMSET(waves, 0, (waveNum ? waveNum : 1) * sizeof(struct tsf_dls_wave));
	for (i = 0; i != waveNum; i++)
	{
		tsf_u32 offset = TSF_DLS_U32(ptbl.data + cbSize + 4 * i);
		if (offset < wvpl.size) tsf_dls_read_wave(wvpl.data + offset, wvpl.data + wvpl.size, &waves[i]);
		if (waves[i].length > 0x7FFFFFF - sampleCount) waves[i].data = TSF_NULL, waves[i].length = 0;
		if (waves[i].data) waves[i].start = sampleCount, sampleCount += waves[i].length + TSF_DLS_SAMPLE_PADDING;
	}
	samples = (short*)TSF_MALLOC((sampleCount ? sampleCount : 1) * sizeof(short));
	if (!samples) { TSF_FREE(waves); return TSF_NULL; }
	for (i = 0; i != waveNum; i++)
	{
		const struct tsf_dls_wave* w = &waves[i];
		short* out = samples + w->start;
		tsf_u32 j;
		if (!w->data) continue;
		if (w->bits == 16) for (j = 0; j != w->length; j++) out[j] = (short)TSF_DLS_U16(w->data + 2 * j);
		else for (j = 0; j != w->length; j++) out[j] = (short)((w->data[j] - 128) * 256); // 8-bit is unsigned
		TSF_MEMSET(out + w->length, 0, TSF_DLS_SAMPLE_PADDING * sizeof(short));
	}

	res = (tsf*)TSF_MALLOC(sizeof(tsf));
	if (!res) { TSF_FREE(samples); TSF_FREE(waves); return TSF_NULL; }
	TSF_MEMSET(res, 0, sizeof(tsf));
	res->fontSamples = samples;
	res->outSampleRate = 44100.0f;

	// Instruments
	for (pos = lins.data; tsf_dls_next(&pos, lins.data + lins.size, &c);)
		if (tsf_dls_is(&c, "ins ")) presetNum++;
	res->presets = (struct tsf_preset*)TSF_MALLOC((presetNum ? presetNum : 1) * sizeof(struct tsf_preset));
	if (!res->presets) { tsf_close(res); TSF_FREE(waves); return TSF_NULL; }
	TSF_MEMSET(res->presets, 0, (presetNum ? presetNum : 1) * sizeof(struct tsf_preset));
	for (pos = lins.data; tsf_dls_next(&pos, lins.data + lins.size, &c);)
		if (tsf_dls_is(&c, "ins "))
		{
			if (!tsf_dls_instrument(res, &c, &res->presets[res->presetNum++], waves, waveNum)) { tsf_close(res); TSF_FREE(waves); return TSF_NULL; }
		}
	TSF_FREE(waves);
	return res;
}

#ifndef TSF_NO_STDIO
TSFDEF tsf* tsf_load_dls_filename(const char* filename)
{
	tsf* res = TSF_NULL;
	void* buffer;
	long size;
	#if __STDC_WANT_SECURE_LIB__
	FILE* f = TSF_NULL; fopen_s(&f, filename, "rb");
	#else
	FILE* f = fopen(filename, "rb");
	#endif
	if (!f) return TSF_NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size < 0x7FFFFFFF && fseek(f, 0, SEEK_SET) == 0 && (buffer = TSF_MALLOC(size)) != TSF_NULL)
	{
		if (fread(buffer, 1, size, f) == (size_t)size) res = tsf_load_dls_memory(buffer, (int)size);
		TSF_FREE(buffer);
	}
	fclose(f);
	return res;
}
#endif

TSFDEF tsf* tsf_copy(tsf* f)
{
	tsf* res;
	if (!f) return TSF_NULL;
	if (!f->refCount)
	{
		f->refCount = (int*)TSF_MALLOC(sizeof(int));
		if (!f->refCount) return TSF_NULL;
		*f->refCount = 1;
	}
	res = (tsf*)TSF_MALLOC(sizeof(tsf));
	if (!res) return TSF_NULL;
	TSF_MEMCPY(res, f, sizeof(tsf));
	res->voices = TSF_NULL;
	res->voiceNum = 0;
	res->channels = TSF_NULL;
	(*res->refCount)++;
	return res;
}

TSFDEF void tsf_close(tsf* f)
{
	if (!f) return;
	if (!f->refCount || !--(*f->refCount))
	{
		struct tsf_preset *preset = f->presets, *presetEnd = preset + f->presetNum;
		for (; preset != presetEnd; preset++) TSF_FREE(preset->regions);
		TSF_FREE(f->presets);
		TSF_FREE(f->fontSamples);
		TSF_FREE(f->mods);
		TSF_FREE(f->refCount);
	}
	TSF_FREE(f->channels);
	TSF_FREE(f->voices);
	TSF_FREE(f);
}

TSFDEF void tsf_reset(tsf* f)
{
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++)
		if (v->playingPreset != -1 && (v->ampenv.segment < TSF_SEGMENT_RELEASE || v->ampenv.parameters.release))
			tsf_voice_endquick(f, v);
	if (f->channels) { TSF_FREE(f->channels); f->channels = TSF_NULL; }
}

TSFDEF int tsf_get_presetindex(const tsf* f, int bank, int preset_number)
{
	const struct tsf_preset *presets;
	int i, iMax;
	for (presets = f->presets, i = 0, iMax = f->presetNum; i < iMax; i++)
		if (presets[i].preset == preset_number && presets[i].bank == bank)
			return i;
	return -1;
}

TSFDEF int tsf_get_presetcount(const tsf* f)
{
	return f->presetNum;
}

TSFDEF const char* tsf_get_presetname(const tsf* f, int preset)
{
	return (preset < 0 || preset >= f->presetNum ? TSF_NULL : f->presets[preset].presetName);
}

TSFDEF const char* tsf_bank_get_presetname(const tsf* f, int bank, int preset_number)
{
	return tsf_get_presetname(f, tsf_get_presetindex(f, bank, preset_number));
}

TSFDEF void tsf_set_output(tsf* f, enum TSFOutputMode outputmode, int samplerate, float global_gain_db)
{
	f->outputmode = outputmode;
	f->outSampleRate = (float)(samplerate >= 1 ? samplerate : 44100.0f);
	f->globalGainDB = global_gain_db;
}

TSFDEF void tsf_set_volume(tsf* f, float global_volume)
{
	f->globalGainDB = (global_volume == 1.0f ? 0 : -tsf_gainToDecibels(1.0f / global_volume));
}

TSFDEF int tsf_set_max_voices(tsf* f, int max_voices)
{
	int i = f->voiceNum;
	int newVoiceNum = (f->voiceNum > max_voices ? f->voiceNum : max_voices);
	struct tsf_voice *newVoices = (struct tsf_voice*)TSF_REALLOC(f->voices, newVoiceNum * sizeof(struct tsf_voice));
	if (!newVoices) return 0;
	f->voices = newVoices;
	f->voiceNum = f->maxVoiceNum = newVoiceNum;
	for (; i < max_voices; i++)
		f->voices[i].playingPreset = -1;
	return 1;
}

// FluidSynth's concave and convex curves (SF2 8.2.4), x from 0 to 127
static float tsf_mod_curve_point(int i, TSF_BOOL convex)
{
	if (i <= 0) return 0.0f;
	if (i >= 127) return 1.0f;
	return (float)(convex ? 1.0 + (400.0 / 960.0) * TSF_LOG10(i / 127.0) : -(400.0 / 960.0) * TSF_LOG10((127 - i) / 127.0));
}

static float tsf_mod_curve(float x, TSF_BOOL convex)
{
	int i = (int)x;
	if (x < 0.0f) return 0.0f;
	if (i >= 127) return 1.0f;
	return tsf_mod_curve_point(i, convex) + (tsf_mod_curve_point(i + 1, convex) - tsf_mod_curve_point(i, convex)) * (x - i);
}

// The value of a modulator source like FluidSynth's fluid_mod_transform_source_value
static float tsf_mod_source(tsf_u16 src, const struct tsf_channel* c, int key, int vel)
{
	float val, range = 128.0f, norm, inv;
	int index = src & 0x7F, type = src >> 10;
	TSF_BOOL negative = (src & 0x100) != 0, bipolar = (src & 0x200) != 0;
	if (src & 0x80) val = (c ? c->cc[index] : 0);
	else switch (index)
	{
		case 0: return 1.0f; // no source
		case 2: val = (float)vel; break;
		case 3: val = (float)key; break;
		case 14: val = (c ? c->pitchWheel : 8192); range = 16384.0f; break;
		case 16: val = (c ? c->pitchRange : 2.0f); break;
		default: val = 0.0f; break; // key and channel pressure
	}
	norm = val / range;
	inv = 1.0f - 1.0f / range - norm;
	val = (negative ? inv : norm);
	if (!bipolar)
	{
		if (type == 3) return (val >= 0.5f ? 1.0f : 0.0f);
		if (type == 1 || type == 2)
		{
			val = tsf_mod_curve(128.0f * val, type == 2);
			if (val > (range - 1.0f) / range) val = (range - 1.0f) / range;
		}
		return val;
	}
	if (val != (range - 1.0f) / range) val = -1.0f + 2.0f * val;
	if (type == 3) return (val >= 0.0f ? 1.0f : -1.0f);
	if (type == 1 || type == 2)
	{
		if (val >= 0.0f)
		{
			val = tsf_mod_curve(128.0f * val, type == 2);
			if (val > (range - 1.0f) / range) val = (range - 1.0f) / range;
		}
		else val = -tsf_mod_curve(-128.0f * val, type == 2);
	}
	return val;
}

// Seconds of an envelope or LFO time (0 stands for the shortest), changed by timecents
static float tsf_secs_add_timecents(float secs, float timecents, float maxTimecents)
{
	float tc = (secs > 0.0f ? (float)(1200.0 / 0.69314718055994531 * TSF_LOG(secs)) : -12000.0f) + timecents;
	if (tc > maxTimecents) tc = maxTimecents;
	return (tc < -11950.0f ? 0.0f : tsf_timecents2Secsf(tc));
}

static int tsf_clamp_int(float val, int vmin, int vmax)
{
	int res = (int)(val < 0 ? val - 0.5f : val + 0.5f);
	return (res < vmin ? vmin : (res > vmax ? vmax : res));
}

// Applies the region's modulators to a copy of it for one note (the sum per generator like FluidSynth,
// in the units of tsf_region)
static void tsf_region_modulate(struct tsf_region* r, const struct tsf_modulator* mods, const struct tsf_channel* c, int key, int vel)
{
	float sum[61];
	int i;
	TSF_MEMSET(sum, 0, sizeof(sum));
	for (i = 0; i != r->modNum; i++)
	{
		const struct tsf_modulator* m = &mods[i];
		float v1 = tsf_mod_source(m->src, c, key, vel), v2 = tsf_mod_source(m->amtSrc, c, key, vel);
		float val = m->amount * v1 * v2;
		sum[m->dest] += (m->trans == 2 && val < 0 ? -val : val);
	}
	r->modLfoToPitch    = tsf_clamp_int(r->modLfoToPitch    + sum[ 5], -12000, 12000);
	r->vibLfoToPitch    = tsf_clamp_int(r->vibLfoToPitch    + sum[ 6], -12000, 12000);
	r->modEnvToPitch    = tsf_clamp_int(r->modEnvToPitch    + sum[ 7], -12000, 12000);
	r->initialFilterFc  = tsf_clamp_int(r->initialFilterFc  + sum[ 8],   1500, 13500);
	r->initialFilterQ   = tsf_clamp_int(r->initialFilterQ   + sum[ 9],      0,   960);
	r->modLfoToFilterFc = tsf_clamp_int(r->modLfoToFilterFc + sum[10], -12000, 12000);
	r->modEnvToFilterFc = tsf_clamp_int(r->modEnvToFilterFc + sum[11], -12000, 12000);
	r->modLfoToVolume   = tsf_clamp_int(r->modLfoToVolume   + sum[13],   -960,   960);
	r->pan += sum[17] * 0.001f;
	if (r->pan < -0.5f) r->pan = -0.5f; else if (r->pan > 0.5f) r->pan = 0.5f;
	if (sum[21]) r->delayModLFO = tsf_secs_add_timecents(r->delayModLFO, sum[21], 5000.0f);
	r->freqModLFO = tsf_clamp_int(r->freqModLFO + sum[22], -16000, 4500);
	if (sum[23]) r->delayVibLFO = tsf_secs_add_timecents(r->delayVibLFO, sum[23], 5000.0f);
	r->freqVibLFO = tsf_clamp_int(r->freqVibLFO + sum[24], -16000, 4500);
	if (sum[25]) r->modenv.delay = tsf_secs_add_timecents(r->modenv.delay, sum[25], 5000.0f);
	if (sum[26]) r->modenv.attack = tsf_secs_add_timecents(r->modenv.attack, sum[26], 8000.0f);
	if (sum[27]) r->modenv.hold = (r->modenv.keynumToHold ? r->modenv.hold + sum[27] : tsf_secs_add_timecents(r->modenv.hold, sum[27], 5000.0f));
	if (sum[28]) r->modenv.decay = (r->modenv.keynumToDecay ? r->modenv.decay + sum[28] : tsf_secs_add_timecents(r->modenv.decay, sum[28], 8000.0f));
	if (sum[29]) { r->modenv.sustain -= sum[29] / 1000.0f; if (r->modenv.sustain < 0.0f) r->modenv.sustain = 0.0f; else if (r->modenv.sustain > 1.0f) r->modenv.sustain = 1.0f; }
	if (sum[30]) r->modenv.release = tsf_secs_add_timecents(r->modenv.release, sum[30], 8000.0f);
	if (sum[33]) r->ampenv.delay = tsf_secs_add_timecents(r->ampenv.delay, sum[33], 5000.0f);
	if (sum[34]) r->ampenv.attack = tsf_secs_add_timecents(r->ampenv.attack, sum[34], 8000.0f);
	if (sum[35]) r->ampenv.hold = (r->ampenv.keynumToHold ? r->ampenv.hold + sum[35] : tsf_secs_add_timecents(r->ampenv.hold, sum[35], 5000.0f));
	if (sum[36]) r->ampenv.decay = (r->ampenv.keynumToDecay ? r->ampenv.decay + sum[36] : tsf_secs_add_timecents(r->ampenv.decay, sum[36], 8000.0f));
	if (sum[37]) { r->ampenv.sustain *= tsf_decibelsToGain(-sum[37] / 10.0f); if (r->ampenv.sustain > 1.0f) r->ampenv.sustain = 1.0f; }
	if (sum[38]) r->ampenv.release = tsf_secs_add_timecents(r->ampenv.release, sum[38], 8000.0f);
	r->reverbSend = (r->reverbSend + sum[16]) * 0.001f;
	if (r->reverbSend < 0.0f) r->reverbSend = 0.0f; else if (r->reverbSend > 1.0f) r->reverbSend = 1.0f;
	r->attenuation += sum[48] * 0.1f;
	if (r->attenuation < 0.0f) r->attenuation = 0.0f; else if (r->attenuation > 144.0f) r->attenuation = 144.0f;
	r->transpose += tsf_clamp_int(sum[51], -120, 120);
	r->tune += tsf_clamp_int(sum[52], -12000, 12000);
	r->pitch_keytrack = tsf_clamp_int(r->pitch_keytrack + sum[56], 0, 1200);
}

TSFDEF int tsf_note_on(tsf* f, int preset_index, int key, float vel)
{
	short midiVelocity = (short)(vel * 127);
	unsigned int voicePlayIndex;
	struct tsf_region *region, *regionEnd;

	if (preset_index < 0 || preset_index >= f->presetNum) return 1;
	if (vel <= 0.0f) { tsf_note_off(f, preset_index, key); return 1; }

	// Play all matching regions.
	voicePlayIndex = f->voicePlayIndex++;
	for (region = f->presets[preset_index].regions, regionEnd = region + f->presets[preset_index].regionNum; region != regionEnd; region++)
	{
		struct tsf_voice *voice, *v, *vEnd; TSF_BOOL doLoop; float lowpassFilterQDB, lowpassFc;
		if (key < region->lokey || key > region->hikey || midiVelocity < region->lovel || midiVelocity > region->hivel) continue;

		voice = TSF_NULL, v = f->voices, vEnd = v + f->voiceNum;
		if (region->group)
		{
			for (; v != vEnd; v++)
				if (v->playingPreset == preset_index && v->region.group == region->group) tsf_voice_endquick(f, v);
				else if (v->playingPreset == -1 && !voice) voice = v;
		}
		else for (; v != vEnd; v++) if (v->playingPreset == -1) { voice = v; break; }

		if (!voice)
		{
			if (f->maxVoiceNum)
			{
				// Voices have been pre-allocated and limited to a maximum, try to kill a voice off in its release envelope
				int bestKillReleaseSamplePos = -999999999;
				for (v = f->voices; v != vEnd; v++)
				{
					if (v->ampenv.segment == TSF_SEGMENT_RELEASE)
					{
						// We're looking for the voice furthest into its release
						int releaseSamplesDone = tsf_voice_envelope_release_samples(&v->ampenv, f->outSampleRate) - v->ampenv.samplesUntilNextSegment;
						if (releaseSamplesDone > bestKillReleaseSamplePos)
						{
							bestKillReleaseSamplePos = releaseSamplesDone;
							voice = v;
						}
					}
				}
				if (!voice)
					continue;
				tsf_voice_kill(voice);
			}
			else
			{
				// Allocate more voices so we don't need to kill one off.
				struct tsf_voice* newVoices;
				f->voiceNum += 4;
				newVoices = (struct tsf_voice*)TSF_REALLOC(f->voices, f->voiceNum * sizeof(struct tsf_voice));
				if (!newVoices) return 0;
				f->voices = newVoices;
				voice = &f->voices[f->voiceNum - 4];
				voice[1].playingPreset = voice[2].playingPreset = voice[3].playingPreset = -1;
			}
		}

		voice->region = *region;
		voice->playingPreset = preset_index;
		voice->playingKey = key;
		voice->playIndex = voicePlayIndex;
		voice->heldSustain = 0;
		tsf_region_modulate(&voice->region, f->mods + region->modIndex, (f->channels ? &f->channels->channels[f->channels->activeChannel] : TSF_NULL), key, midiVelocity);
		// The filter's gain is lowered by half its resonance (SF2 8.1.3 initialFilterQ), like FluidSynth does
		lowpassFilterQDB = voice->region.initialFilterQ / 10.0f - 3.01f;
		voice->noteGainDB = f->globalGainDB - voice->region.attenuation - lowpassFilterQDB * 0.5f;

		if (f->channels)
		{
			f->channels->setupVoice(f, voice);
		}
		else
		{
			tsf_voice_calcpitchratio(voice, 0, f->outSampleRate);
			// The SFZ spec is silent about the pan curve, but a 3dB pan law seems common. This sqrt() curve matches what Dimension LE does; Alchemy Free seems closer to sin(adjustedPan * pi/2).
			voice->panFactorLeft  = TSF_SQRTF(0.5f - voice->region.pan);
			voice->panFactorRight = TSF_SQRTF(0.5f + voice->region.pan);
		}

		// Offset/end.
		voice->sourceSamplePosition = voice->region.offset;

		// Loop.
		doLoop = (voice->region.loop_mode != TSF_LOOPMODE_NONE && voice->region.loop_start < voice->region.loop_end);
		voice->loopStart = (doLoop ? voice->region.loop_start : 0);
		voice->loopEnd = (doLoop ? voice->region.loop_end : 0);

		// Setup envelopes.
		tsf_voice_envelope_setup(&voice->ampenv, &voice->region.ampenv, key, midiVelocity, TSF_TRUE, f->outSampleRate);
		tsf_voice_envelope_setup(&voice->modenv, &voice->region.modenv, key, midiVelocity, TSF_FALSE, f->outSampleRate);

		// Setup lowpass filter.
		lowpassFc = tsf_lowpass_fc((float)voice->region.initialFilterFc, f->outSampleRate);
		voice->lowpass.QInv = 1.0 / TSF_POW(10.0, (lowpassFilterQDB / 20.0));
		voice->lowpass.z1 = voice->lowpass.z2 = 0;
		voice->lowpass.active = (lowpassFc < 0.45f);
		if (voice->lowpass.active) tsf_voice_lowpass_setup(&voice->lowpass, lowpassFc);

		// Setup LFO filters.
		tsf_voice_lfo_setup(&voice->modlfo, voice->region.delayModLFO, voice->region.freqModLFO, f->outSampleRate);
		tsf_voice_lfo_setup(&voice->viblfo, voice->region.delayVibLFO, voice->region.freqVibLFO, f->outSampleRate);
	}
	return 1;
}

TSFDEF int tsf_bank_note_on(tsf* f, int bank, int preset_number, int key, float vel)
{
	int preset_index = tsf_get_presetindex(f, bank, preset_number);
	if (preset_index == -1) return 0;
	return tsf_note_on(f, preset_index, key, vel);
}

TSFDEF void tsf_note_off(tsf* f, int preset_index, int key)
{
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum, *vMatchFirst = TSF_NULL, *vMatchLast = TSF_NULL;
	for (; v != vEnd; v++)
	{
		//Find the first and last entry in the voices list with matching preset, key and look up the smallest play index
		if (v->playingPreset != preset_index || v->playingKey != key || v->ampenv.segment >= TSF_SEGMENT_RELEASE) continue;
		else if (!vMatchFirst || v->playIndex < vMatchFirst->playIndex) vMatchFirst = vMatchLast = v;
		else if (v->playIndex == vMatchFirst->playIndex) vMatchLast = v;
	}
	if (!vMatchFirst) return;
	for (v = vMatchFirst; v <= vMatchLast; v++)
	{
		//Stop all voices with matching preset, key and the smallest play index which was enumerated above
		if (v != vMatchFirst && v != vMatchLast &&
			(v->playIndex != vMatchFirst->playIndex || v->playingPreset != preset_index || v->playingKey != key || v->ampenv.segment >= TSF_SEGMENT_RELEASE)) continue;
		tsf_voice_end(f, v);
	}
}

TSFDEF int tsf_bank_note_off(tsf* f, int bank, int preset_number, int key)
{
	int preset_index = tsf_get_presetindex(f, bank, preset_number);
	if (preset_index == -1) return 0;
	tsf_note_off(f, preset_index, key);
	return 1;
}

TSFDEF void tsf_note_off_all(tsf* f)
{
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++) if (v->playingPreset != -1 && v->ampenv.segment < TSF_SEGMENT_RELEASE)
		tsf_voice_end(f, v);
}

TSFDEF int tsf_active_voice_count(tsf* f)
{
	int count = 0;
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++) if (v->playingPreset != -1) count++;
	return count;
}

TSFDEF void tsf_render_short(tsf* f, short* buffer, int samples, int flag_mixing)
{
	float outputSamples[TSF_RENDER_SHORTBUFFERBLOCK];
	int channels = (f->outputmode == TSF_MONO ? 1 : 2), maxChannelSamples = TSF_RENDER_SHORTBUFFERBLOCK / channels;
	while (samples > 0)
	{
		int channelSamples = (samples > maxChannelSamples ? maxChannelSamples : samples);
		short* bufferEnd = buffer + channelSamples * channels;
		float *floatSamples = outputSamples;
		tsf_render_float(f, floatSamples, channelSamples, TSF_FALSE);
		samples -= channelSamples;

		if (flag_mixing)
			while (buffer != bufferEnd)
			{
				float v = *floatSamples++;
				int vi = *buffer + (v < -1.00004566f ? (int)-32768 : (v > 1.00001514f ? (int)32767 : (int)(v * 32767.5f)));
				*buffer++ = (vi < -32768 ? (short)-32768 : (vi > 32767 ? (short)32767 : (short)vi));
			}
		else
			while (buffer != bufferEnd)
			{
				float v = *floatSamples++;
				*buffer++ = (v < -1.00004566f ? (short)-32768 : (v > 1.00001514f ? (short)32767 : (short)(v * 32767.5f)));
			}
	}
}

TSFDEF void tsf_render_float(tsf* f, float* buffer, int samples, int flag_mixing)
{
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	if (!flag_mixing) TSF_MEMSET(buffer, 0, (f->outputmode == TSF_MONO ? 1 : 2) * sizeof(float) * samples);
	for (; v != vEnd; v++)
		if (v->playingPreset != -1)
			tsf_voice_render(f, v, buffer, samples);
}

static void tsf_channel_setup_voice(tsf* f, struct tsf_voice* v)
{
	struct tsf_channel* c = &f->channels->channels[f->channels->activeChannel];
	float newpan = v->region.pan + c->panOffset;
	v->playingChannel = f->channels->activeChannel;
	v->noteGainDB += c->gainDB;
	tsf_voice_calcpitchratio(v, (c->pitchWheel == 8192 ? c->tuning : ((c->pitchWheel / 16383.0f * c->pitchRange * 2.0f) - c->pitchRange + c->tuning)), f->outSampleRate);
	if      (newpan <= -0.5f) { v->panFactorLeft = 1.0f; v->panFactorRight = 0.0f; }
	else if (newpan >=  0.5f) { v->panFactorLeft = 0.0f; v->panFactorRight = 1.0f; }
	else { v->panFactorLeft = TSF_SQRTF(0.5f - newpan); v->panFactorRight = TSF_SQRTF(0.5f + newpan); }
}

static struct tsf_channel* tsf_channel_init(tsf* f, int channel)
{
	int i;
	if (f->channels && channel < f->channels->channelNum) return &f->channels->channels[channel];
	if (!f->channels)
	{
		f->channels = (struct tsf_channels*)TSF_MALLOC(sizeof(struct tsf_channels) + sizeof(struct tsf_channel) * channel);
		if (!f->channels) return TSF_NULL;
		f->channels->setupVoice = &tsf_channel_setup_voice;
		f->channels->channelNum = 0;
		f->channels->activeChannel = 0;
	}
	else
	{
		struct tsf_channels *newChannels = (struct tsf_channels*)TSF_REALLOC(f->channels, sizeof(struct tsf_channels) + sizeof(struct tsf_channel) * channel);
		if (!newChannels) return TSF_NULL;
		f->channels = newChannels;
	}
	i = f->channels->channelNum;
	f->channels->channelNum = channel + 1;
	for (; i <= channel; i++)
	{
		struct tsf_channel* c = &f->channels->channels[i];
		c->presetIndex = c->bank = 0;
		c->pitchWheel = c->midiPan = 8192;
		c->midiVolume = 100 << 7; // the General MIDI default (FluidSynth too)
		c->midiExpression = 16383;
		c->midiRPN = 0xFFFF;
		c->midiData = c->sustain = 0;
		c->panOffset = 0.0f;
		c->gainDB = tsf_gainToDecibels(TSF_POWF(100.0f / 127.0f, 2.0f)); // see TCMC_SET_VOLUME
		c->pitchRange = 2.0f;
		c->tuning = 0.0f;
		TSF_MEMSET(c->cc, 0, sizeof(c->cc));
		c->cc[7] = 100;
		c->cc[11] = 127;
		c->cc[8] = c->cc[10] = 64;
		TSF_MEMSET(c->cc + 70, 64, 10);
		c->cc[98] = c->cc[99] = c->cc[100] = c->cc[101] = 127;
	}
	return &f->channels->channels[channel];
}

static void tsf_channel_applypitch(tsf* f, int channel, struct tsf_channel* c)
{
	struct tsf_voice *v, *vEnd;
	float pitchShift = (c->pitchWheel == 8192 ? c->tuning : ((c->pitchWheel / 16383.0f * c->pitchRange * 2.0f) - c->pitchRange + c->tuning));
	for (v = f->voices, vEnd = v + f->voiceNum; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel)
			tsf_voice_calcpitchratio(v, pitchShift, f->outSampleRate);
}

TSFDEF int tsf_channel_set_presetindex(tsf* f, int channel, int preset_index)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	c->presetIndex = (unsigned short)preset_index;
	return 1;
}

TSFDEF int tsf_channel_set_presetnumber(tsf* f, int channel, int preset_number, int flag_mididrums)
{
	int preset_index;
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (flag_mididrums)
	{
		preset_index = tsf_get_presetindex(f, 128 | (c->bank & 0x7FFF), preset_number);
		if (preset_index == -1) preset_index = tsf_get_presetindex(f, 128, preset_number);
		if (preset_index == -1) preset_index = tsf_get_presetindex(f, 128, 0);
		if (preset_index == -1) preset_index = tsf_get_presetindex(f, (c->bank & 0x7FFF), preset_number);
	}
	else preset_index = tsf_get_presetindex(f, (c->bank & 0x7FFF), preset_number);
	if (preset_index == -1) preset_index = tsf_get_presetindex(f, 0, preset_number);
	if (preset_index != -1)
	{
		c->presetIndex = (unsigned short)preset_index;
		return 1;
	}
	return 0;
}

TSFDEF int tsf_channel_set_bank(tsf* f, int channel, int bank)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	c->bank = (unsigned short)bank;
	return 1;
}

TSFDEF int tsf_channel_set_bank_preset(tsf* f, int channel, int bank, int preset_number)
{
	int preset_index;
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	preset_index = tsf_get_presetindex(f, bank, preset_number);
	if (preset_index == -1) return 0;
	c->presetIndex = (unsigned short)preset_index;
	c->bank = (unsigned short)bank;
	return 1;
}

TSFDEF int tsf_channel_set_pan(tsf* f, int channel, float pan)
{
	struct tsf_voice *v, *vEnd;
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	for (v = f->voices, vEnd = v + f->voiceNum; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel)
		{
			float newpan = v->region.pan + pan - 0.5f;
			if      (newpan <= -0.5f) { v->panFactorLeft = 1.0f; v->panFactorRight = 0.0f; }
			else if (newpan >=  0.5f) { v->panFactorLeft = 0.0f; v->panFactorRight = 1.0f; }
			else { v->panFactorLeft = TSF_SQRTF(0.5f - newpan); v->panFactorRight = TSF_SQRTF(0.5f + newpan); }
		}
	c->panOffset = pan - 0.5f;
	return 1;
}

TSFDEF int tsf_channel_set_volume(tsf* f, int channel, float volume)
{
	float gainDB = tsf_gainToDecibels(volume), gainDBChange;
	struct tsf_voice *v, *vEnd;
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (gainDB == c->gainDB) return 1;
	for (v = f->voices, vEnd = v + f->voiceNum, gainDBChange = gainDB - c->gainDB; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel)
			v->noteGainDB += gainDBChange;
	c->gainDB = gainDB;
	return 1;
}

TSFDEF int tsf_channel_set_pitchwheel(tsf* f, int channel, int pitch_wheel)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (c->pitchWheel == pitch_wheel) return 1;
	c->pitchWheel = (unsigned short)pitch_wheel;
	tsf_channel_applypitch(f, channel, c);
	return 1;
}

TSFDEF int tsf_channel_set_pitchrange(tsf* f, int channel, float pitch_range)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (c->pitchRange == pitch_range) return 1;
	c->pitchRange = pitch_range;
	if (c->pitchWheel != 8192) tsf_channel_applypitch(f, channel, c);
	return 1;
}

TSFDEF int tsf_channel_set_tuning(tsf* f, int channel, float tuning)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (c->tuning == tuning) return 1;
	c->tuning = tuning;
	tsf_channel_applypitch(f, channel, c);
	return 1;
}

TSFDEF int tsf_channel_set_sustain(tsf* f, int channel, int flag_sustain)
{
	struct tsf_channel *c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (!c->sustain == !flag_sustain) return 1;
	c->sustain = (unsigned short)(flag_sustain != 0);
	//Turning on sustain does no action now, just starts note_off behaving differently
	if (flag_sustain) return 1;
	//Turning off sustain, actually end voices that got a note_off and were set to heldSustain status
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel && v->ampenv.segment < TSF_SEGMENT_RELEASE && v->heldSustain)
			tsf_voice_end(f, v);
	return 1;
}

TSFDEF int tsf_channel_note_on(tsf* f, int channel, int key, float vel)
{
	if (!f->channels || channel >= f->channels->channelNum) return 1;
	f->channels->activeChannel = channel;
	if (!vel)
	{
		tsf_channel_note_off(f, channel, key);
		return 1;
	}
	return tsf_note_on(f, f->channels->channels[channel].presetIndex, key, vel);
}

TSFDEF void tsf_channel_note_off(tsf* f, int channel, int key)
{
	unsigned sustain;
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum, *vMatchFirst = TSF_NULL, *vMatchLast = TSF_NULL;
	for (; v != vEnd; v++)
	{
		//Find the first and last entry in the voices list with matching channel, key and look up the smallest play index
		if (v->playingPreset == -1 || v->playingChannel != channel || v->playingKey != key || v->ampenv.segment >= TSF_SEGMENT_RELEASE || v->heldSustain) continue;
		else if (!vMatchFirst || v->playIndex < vMatchFirst->playIndex) vMatchFirst = vMatchLast = v;
		else if (v->playIndex == vMatchFirst->playIndex) vMatchLast = v;
	}
	if (!vMatchFirst) return;
	for (sustain = f->channels->channels[channel].sustain, v = vMatchFirst; v <= vMatchLast; v++)
	{
		//Stop all voices with matching channel, key and the smallest play index which was enumerated above
		if (v != vMatchFirst && v != vMatchLast &&
			(v->playIndex != vMatchFirst->playIndex || v->playingPreset == -1 || v->playingChannel != channel || v->playingKey != key || v->ampenv.segment >= TSF_SEGMENT_RELEASE)) continue;
		//Don't turn off if sustain is active, just mark as held by sustain so we don't forget it
		if (sustain)
			v->heldSustain = 1;
		else
			tsf_voice_end(f, v);
	}
}

TSFDEF void tsf_channel_note_off_all(tsf* f, int channel)
{
	//Ignore sustain channel settings, note_off_all overrides
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel && v->ampenv.segment < TSF_SEGMENT_RELEASE)
			tsf_voice_end(f, v);
}

TSFDEF void tsf_channel_sounds_off_all(tsf* f, int channel)
{
	struct tsf_voice *v = f->voices, *vEnd = v + f->voiceNum;
	for (; v != vEnd; v++)
		if (v->playingPreset != -1 && v->playingChannel == channel && (v->ampenv.segment < TSF_SEGMENT_RELEASE || v->ampenv.parameters.release))
			tsf_voice_endquick(f, v);
}

TSFDEF int tsf_channel_midi_control(tsf* f, int channel, int controller, int control_value)
{
	struct tsf_channel* c = tsf_channel_init(f, channel);
	if (!c) return 0;
	if (controller >= 0 && controller < 120) c->cc[controller] = (unsigned char)(control_value & 0x7F);
	switch (controller)
	{
		case   7 /*VOLUME_MSB*/      : c->midiVolume     = (unsigned short)((c->midiVolume     & 0x7F  ) | (control_value << 7)); goto TCMC_SET_VOLUME;
		case  39 /*VOLUME_LSB*/      : c->midiVolume     = (unsigned short)((c->midiVolume     & 0x3F80) |  control_value);       goto TCMC_SET_VOLUME;
		case  11 /*EXPRESSION_MSB*/  : c->midiExpression = (unsigned short)((c->midiExpression & 0x7F  ) | (control_value << 7)); goto TCMC_SET_VOLUME;
		case  43 /*EXPRESSION_LSB*/  : c->midiExpression = (unsigned short)((c->midiExpression & 0x3F80) |  control_value);       goto TCMC_SET_VOLUME;
		case  10 /*PAN_MSB*/         : c->midiPan        = (unsigned short)((c->midiPan        & 0x7F  ) | (control_value << 7)); goto TCMC_SET_PAN;
		case  42 /*PAN_LSB*/         : c->midiPan        = (unsigned short)((c->midiPan        & 0x3F80) |  control_value);       goto TCMC_SET_PAN;
		case   6 /*DATA_ENTRY_MSB*/  : c->midiData       = (unsigned short)((c->midiData       & 0x7F)   | (control_value << 7)); goto TCMC_SET_DATA;
		case  38 /*DATA_ENTRY_LSB*/  : c->midiData       = (unsigned short)((c->midiData       & 0x3F80) |  control_value);       goto TCMC_SET_DATA;
		case   0 /*BANK_SELECT_MSB*/ : c->bank = (unsigned short)(0x8000 | control_value); return 1; //bank select MSB alone acts like LSB
		case  32 /*BANK_SELECT_LSB*/ : c->bank = (unsigned short)((c->bank & 0x8000 ? ((c->bank & 0x7F) << 7) : 0) | control_value); return 1;
		case 101 /*RPN_MSB*/         : c->midiRPN = (unsigned short)(((c->midiRPN == 0xFFFF ? 0 : c->midiRPN) & 0x7F  ) | (control_value << 7)); return 1;
		case 100 /*RPN_LSB*/         : c->midiRPN = (unsigned short)(((c->midiRPN == 0xFFFF ? 0 : c->midiRPN) & 0x3F80) |  control_value); return 1;
		case  98 /*NRPN_LSB*/        : c->midiRPN = 0xFFFF; return 1;
		case  99 /*NRPN_MSB*/        : c->midiRPN = 0xFFFF; return 1;
		case  64 /*SUSTAIN*/         : tsf_channel_set_sustain(f, channel, (int)(control_value >= 64)); return 1;
		case 120 /*ALL_SOUND_OFF*/   : tsf_channel_sounds_off_all(f, channel); return 1;
		case 123 /*ALL_NOTES_OFF*/   : tsf_channel_note_off_all(f, channel);   return 1;
		case 121 /*ALL_CTRL_OFF*/    :
		{
			// MIDI RP-015 (FluidSynth too): bank, volume, pan, balance, sound controllers, effect depths,
			// the pitch bend range and the tuning stay
			int j;
			for (j = 0; j < 120; j++)
				if (!(j == 0 || j == 32 || j == 7 || j == 39 || j == 10 || j == 42 || j == 8 || j == 40 || (j >= 70 && j <= 79) || (j >= 91 && j <= 95)))
					c->cc[j] = 0;
			c->cc[11] = c->cc[43] = 127;
			c->cc[98] = c->cc[99] = c->cc[100] = c->cc[101] = 127;
			c->midiExpression = 16383;
			c->midiRPN = 0xFFFF;
			c->midiData = 0;
			tsf_channel_set_pitchwheel(f, channel, 8192);
			tsf_channel_set_sustain(f, channel, 0);
			goto TCMC_SET_VOLUME;
		}
	}
	return 1;
TCMC_SET_VOLUME:
	//Like the SoundFont default modulators of MIDI volume and expression (each 40*log10 of the 7-bit value)
	tsf_channel_set_volume(f, channel, TSF_POWF((c->midiVolume >> 7) / 127.0f * ((c->midiExpression >> 7) / 127.0f), 2.0f));
	return 1;
TCMC_SET_PAN:
	tsf_channel_set_pan(f, channel, c->midiPan / 16383.0f);
	return 1;
TCMC_SET_DATA:
	if      (c->midiRPN == 0) tsf_channel_set_pitchrange(f, channel, (c->midiData >> 7) + 0.01f * (c->midiData & 0x7F));
	else if (c->midiRPN == 1) tsf_channel_set_tuning(f, channel, (int)c->tuning + ((float)c->midiData - 8192.0f) / 8192.0f); //fine tune
	else if (c->midiRPN == 2 && controller == 6) tsf_channel_set_tuning(f, channel, ((float)control_value - 64.0f) + (c->tuning - (int)c->tuning)); //coarse tune
	return 1;
}

TSFDEF int tsf_channel_get_preset_index(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->channels->channels[channel].presetIndex : 0);
}

TSFDEF int tsf_channel_get_preset_bank(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? (f->channels->channels[channel].bank & 0x7FFF) : 0);
}

TSFDEF int tsf_channel_get_preset_number(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->presets[f->channels->channels[channel].presetIndex].preset : 0);
}

TSFDEF float tsf_channel_get_pan(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->channels->channels[channel].panOffset - 0.5f : 0.5f);
}

TSFDEF float tsf_channel_get_volume(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? tsf_decibelsToGain(f->channels->channels[channel].gainDB) : 1.0f);
}

TSFDEF int tsf_channel_get_pitchwheel(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->channels->channels[channel].pitchWheel : 8192);
}

TSFDEF float tsf_channel_get_pitchrange(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->channels->channels[channel].pitchRange : 2.0f);
}

TSFDEF float tsf_channel_get_tuning(tsf* f, int channel)
{
	return (f->channels && channel < f->channels->channelNum ? f->channels->channels[channel].tuning : 0.0f);
}

#ifdef __cplusplus
}
#endif

#endif //TSF_IMPLEMENTATION
