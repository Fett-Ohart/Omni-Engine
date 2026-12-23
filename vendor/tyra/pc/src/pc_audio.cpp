/*
# TyraX PC target (docs/pc-target.md) - audsrv, the PS2 audio library, on the
# PC's sound card through miniaudio (the same copy the editor uses).
# Licensed under Apache License 2.0
#
# The engine's audio code is unchanged. It sees the same two things the IOP
# gives it on a PS2:
#  - a PCM stream (music): a ring sized like audsrv's (10 x 512 output
#    samples), filled with audsrv_play_audio, with the same "fill buffer"
#    callback when there is room again;
#  - 48 ADPCM voices (sound effects), playing samples in the SPU2's own
#    4-bit ADPCM format, decoded here when they are loaded. A voice's pitch
#    means what it means on the SPU2: 0x1000 = 48 kHz.
# Everything is mixed at 48 kHz, the SPU2's rate.
*/

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#if defined(NXDK)
// The original Xbox has none of miniaudio's PC sound back ends: compile only
// the null one (its decoders are still used); the device is SDL's, below.
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_NULL
#endif
#if defined(TYRA_PS3)
// The PS3 (docs/ps3-target.md) plays through its own sound port and needs
// nothing of miniaudio but these names.
#include "ps3_sound.hpp"
#include <tamtypes.h>
typedef u32 ma_uint32;
struct ma_device {};
static inline void ma_device_uninit(ma_device*) { TyraPs3::closeSound(); }
#elif defined(TYRA_XBOX360)
// So does the Xbox 360 (docs/xbox360-target.md).
#include "x360_sound.hpp"
#include <tamtypes.h>
typedef u32 ma_uint32;
struct ma_device {};
static inline void ma_device_uninit(ma_device*) { TyraX360::closeSound(); }
#else
#define MA_IMPLEMENTATION
#include "miniaudio.h"
#endif
#if defined(NXDK)
#include <cstdlib>
#include <SDL.h>
#endif

#include <audsrv.h>
#include <libsd.h>
#include "platform/file_order.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr int kRate = 48000;
constexpr int kVoices = AUDSRV_ADPCM_CHANNELS;

// audsrv's volume curve (ee/src/audsrv_rpc.c), 0..0x3FFF per 4 % step.
const unsigned short kVolValues[26] = {
    0x0000, 0x0000, 0x0096, 0x0190, 0x0230, 0x0320, 0x042E, 0x0532, 0x05FA,
    0x06C2, 0x088E, 0x09F6, 0x0BC2, 0x0DC0, 0x0FF0, 0x118A, 0x1482, 0x1752,
    0x1B4E, 0x1F40, 0x2378, 0x28D2, 0x2EFE, 0x34F8, 0x3A5C, 0x3FFF};

float volume(int percent) {
  percent = std::clamp(percent, 0, 100);
  return kVolValues[percent / 4] / 16383.0F;
}

struct Sample {
  std::vector<int16_t> pcm;
  int loopStart = -1;  // sample index, or -1 for a one-shot
  int pitch = 0x1000;
};

struct Voice {
  const Sample* sample = nullptr;
  double pos = 0.0;
  float left = 1.0F, right = 1.0F;
};

std::mutex mixMutex;
std::condition_variable roomCv;
ma_device device;
std::atomic<bool> deviceUp{false};
int lastError = AUDSRV_ERR_NOERROR;

// --- the PCM stream ---
audsrv_fmt_t format{22050, 16, 2};
std::vector<uint8_t> ring;
size_t readPos = 0, queued = 0;
double streamFrac = 0.0;
float streamVolume = 1.0F;
audsrv_callback_t fillCb = nullptr;
void* fillArg = nullptr;
int fillThreshold = 0;

// --- ADPCM ---
std::map<const audsrv_adpcm_t*, Sample> samples;
Voice voices[kVoices];

size_t frameBytes() { return (format.bits / 8) * format.channels; }

void resizeRing() {
  // audsrv: feed = 512 output samples at the stream's rate, ring = 10 feeds.
  const size_t feed = (512u * format.freq / kRate) * frameBytes();
  ring.assign(feed * 10, 0);
  readPos = queued = 0;
  streamFrac = 0.0;
}

size_t available() { return ring.size() - queued; }

// One stream frame (as float stereo) at the read head; false if empty.
bool peekFrame(float& l, float& r) {
  if (queued < frameBytes()) return false;
  auto at = [&](size_t i) { return ring[(readPos + i) % ring.size()]; };
  if (format.bits == 16) {
    const int16_t a = (int16_t)(at(0) | (at(1) << 8));
    l = a / 32768.0F;
    if (format.channels == 2)
      r = (int16_t)(at(2) | (at(3) << 8)) / 32768.0F;
    else
      r = l;
  } else {
    l = (at(0) - 128) / 128.0F;
    r = format.channels == 2 ? (at(1) - 128) / 128.0F : l;
  }
  return true;
}

void popFrame() {
  readPos = (readPos + frameBytes()) % ring.size();
  queued -= frameBytes();
}

void mix(float* out, ma_uint32 frames) {
  std::memset(out, 0, sizeof(float) * 2 * frames);
  const double step = (double)format.freq / kRate;
  for (ma_uint32 i = 0; i < frames; ++i) {
    float l, r;
    if (peekFrame(l, r)) {
      out[i * 2] += l * streamVolume;
      out[i * 2 + 1] += r * streamVolume;
      streamFrac += step;
      while (streamFrac >= 1.0 && queued >= frameBytes()) {
        popFrame();
        streamFrac -= 1.0;
      }
    }
  }
  for (auto& v : voices) {
    if (!v.sample) continue;
    const auto& pcm = v.sample->pcm;
    const double vstep = v.sample->pitch / 4096.0;
    for (ma_uint32 i = 0; i < frames; ++i) {
      size_t idx = (size_t)v.pos;
      if (idx >= pcm.size()) {
        if (v.sample->loopStart < 0) {
          v.sample = nullptr;
          break;
        }
        v.pos = v.sample->loopStart + (v.pos - pcm.size());
        idx = (size_t)v.pos;
        if (idx >= pcm.size()) {
          v.sample = nullptr;
          break;
        }
      }
      const float s = pcm[idx] / 32768.0F;
      out[i * 2] += s * v.left;
      out[i * 2 + 1] += s * v.right;
      v.pos += vstep;
    }
  }
  for (ma_uint32 i = 0; i < frames * 2; ++i)
    out[i] = std::clamp(out[i], -1.0F, 1.0F);
}

void callback(ma_device*, void* output, const void*, ma_uint32 frames) {
  audsrv_callback_t cb = nullptr;
  void* arg = nullptr;
  {
    std::lock_guard<std::mutex> lock(mixMutex);
    mix(static_cast<float*>(output), frames);
    if (fillCb && fillThreshold > 0 && (int)available() >= fillThreshold) {
      cb = fillCb;
      arg = fillArg;
    }
  }
  roomCv.notify_all();
  if (cb) cb(arg);  // the engine passes iSignalSema: wakes its streamer
}

// The SPU2's ADPCM: 16-byte blocks of 28 samples, a filter + shift per block.
void decodeAdpcm(const uint8_t* data, size_t bytes, Sample& out) {
  static const int kF[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
  int h1 = 0, h2 = 0;
  for (size_t b = 0; b + 16 <= bytes; b += 16) {
    const uint8_t* blk = data + b;
    const int filter = std::min(blk[0] >> 4, 4), shift = blk[0] & 0x0F;
    const uint8_t flags = blk[1];
    if (flags & 0x04) out.loopStart = (int)out.pcm.size();
    for (int i = 0; i < 28; ++i) {
      const uint8_t byte = blk[2 + i / 2];
      int nib = (i & 1) ? (byte >> 4) : (byte & 0x0F);
      int s = (int16_t)(nib << 12) >> shift;
      s += (h1 * kF[filter][0] + h2 * kF[filter][1] + 32) / 64;
      s = std::clamp(s, -32768, 32767);
      out.pcm.push_back((int16_t)s);
      h2 = h1;
      h1 = s;
    }
    if (flags & 0x01) {  // loop end: repeat (bit 1) or stop
      if (!(flags & 0x02)) out.loopStart = -1;
      break;
    }
  }
}

#if defined(NXDK)
// The original Xbox: the same mixer, played through nxdk's SDL2 audio (the
// console's AC97 codec). miniaudio has no Xbox back end, and its own threads
// do not start under nxdk; SDL converts the float stereo to what the codec
// takes.
void sdlCallback(void*, Uint8* stream, int len) {
  callback(nullptr, stream, nullptr, static_cast<ma_uint32>(len / 8));
}

bool startDevice() {
  if (deviceUp) return true;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return false;
  SDL_AudioSpec want = {}, have = {};
  want.freq = kRate;
  want.format = AUDIO_F32SYS;
  want.channels = 2;
  want.samples = 512;
  want.callback = sdlCallback;
  const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (!dev) {
    printf("TyraX Xbox: no audio device (%s)\n", SDL_GetError());
    return false;
  }
  SDL_PauseAudioDevice(dev, 0);
  deviceUp = true;
  return true;
}
#elif defined(TYRA_PS3)
void ps3Callback(float* stereo, u32 frames) {
  callback(nullptr, stereo, nullptr, frames);
}

bool startDevice() {
  if (!deviceUp) deviceUp = TyraPs3::openSound(ps3Callback);
  return deviceUp;
}
#elif defined(TYRA_XBOX360)
void x360Callback(float* stereo, uint32_t frames) {
  callback(nullptr, stereo, nullptr, frames);
}

bool startDevice() {
  if (!deviceUp) deviceUp = TyraX360::openSound(x360Callback);
  return deviceUp;
}
#else
bool startDevice() {
  if (deviceUp) return true;
  ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
  cfg.playback.format = ma_format_f32;
  cfg.playback.channels = 2;
  cfg.sampleRate = kRate;
  cfg.periodSizeInFrames = 512;
  cfg.dataCallback = callback;
  // TYRA_PC_SILENT=1: as if there were no sound card.
  const char* silent = std::getenv("TYRA_PC_SILENT");
  if ((silent && *silent == '1') || ma_device_init(nullptr, &cfg, &device) != MA_SUCCESS) {
    // No sound card: miniaudio's null device still runs the callback in real
    // time, so music keeps streaming and every wait still ends - silently.
    static ma_context nullContext;
    const ma_backend nullOnly[] = {ma_backend_null};
    if (ma_context_init(nullOnly, 1, nullptr, &nullContext) != MA_SUCCESS ||
        ma_device_init(&nullContext, &cfg, &device) != MA_SUCCESS) {
      std::fprintf(stderr, "PC: no audio device at all\n");
      return false;
    }
    std::fprintf(stderr, "PC: no sound card - audio runs silent\n");
  }
  ma_device_start(&device);
  deviceUp = true;
  // Modified by TyraX Omni: stop the device before the program's statics go.
  // std::exit (window closed, TYRA_PC_SCREENSHOT) destroys the kernel
  // stand-in's semaphore table while the device thread could still be in
  // the callback signalling one (SignalSema), which crashed on exit now and
  // then. An atexit handler registered here runs before the statics built
  // earlier are destroyed.
  static bool exitHook = false;
  if (!exitHook) {
    exitHook = true;
    std::atexit([] {
      if (deviceUp) ma_device_uninit(&device);
      deviceUp = false;
    });
  }
  return true;
}
#endif

#if !defined(TYRA_XBOX) && !defined(TYRA_PS3) && !defined(TYRA_XBOX360)
// A sound system that never answers must not keep the game from starting: after
// a few seconds it goes on in silence, and the sound joins in if it still comes.
void startSound() {
  struct Start {
    std::mutex lock;
    std::condition_variable bell;
    bool done = false;
  };
  static std::atomic<bool> starting{false};
  if (deviceUp || starting.exchange(true)) return;
  const auto start = std::make_shared<Start>();
  std::thread([start] {
    startDevice();
    starting = false;
    const std::lock_guard<std::mutex> lock(start->lock);
    start->done = true;
    start->bell.notify_all();
  }).detach();
  std::unique_lock<std::mutex> lock(start->lock);
  if (!start->bell.wait_for(lock, std::chrono::seconds(4), [&] { return start->done; }))
    std::fprintf(stderr, "PC: the sound system doesn't answer, going on without sound\n");
}
#endif

}  // namespace

extern "C" {

int audsrv_init() {
  {
    std::lock_guard<std::mutex> lock(mixMutex);
    if (ring.empty()) resizeRing();
  }
  // NOT under mixMutex: PulseAudio and PipeWire ask for the first sound while
  // the device starts, and the callback takes that lock. Holding it here froze
  // the program on every PC with a desktop's sound system.
  // Xbox: SDL opens the sound chip at once, on this thread. From a thread of its
  // own (startSound) the console never got past its first black frame. The PS3's
  // sound port answers at once too.
#if defined(TYRA_XBOX) || defined(TYRA_PS3) || defined(TYRA_XBOX360)
  startDevice();
#else
  startSound();  // no sound card is not an error: the game keeps running
#endif
  return AUDSRV_ERR_NOERROR;
}

int audsrv_quit() {
  if (deviceUp) ma_device_uninit(&device);
  deviceUp = false;
  return AUDSRV_ERR_NOERROR;
}

int audsrv_set_format(audsrv_fmt_t* fmt) {
  if (!fmt || (fmt->bits != 8 && fmt->bits != 16) ||
      (fmt->channels != 1 && fmt->channels != 2) || fmt->freq <= 0)
    return lastError = AUDSRV_ERR_FORMAT_NOT_SUPPORTED;
  std::lock_guard<std::mutex> lock(mixMutex);
  format = *fmt;
  resizeRing();
  return AUDSRV_ERR_NOERROR;
}

int audsrv_set_volume(int vol) {
  std::lock_guard<std::mutex> lock(mixMutex);
  streamVolume = volume(vol);
  return AUDSRV_ERR_NOERROR;
}

int audsrv_play_audio(const char* chunk, int bytes) {
  std::lock_guard<std::mutex> lock(mixMutex);
  if (ring.empty()) resizeRing();
  const size_t n = std::min((size_t)std::max(bytes, 0), available());
  size_t w = (readPos + queued) % ring.size();
  for (size_t i = 0; i < n; ++i) {
    ring[w] = (uint8_t)chunk[i];
    w = (w + 1) % ring.size();
  }
  queued += n;
  return (int)n;
}

int audsrv_wait_audio(int bytes) {
  std::unique_lock<std::mutex> lock(mixMutex);
  if (bytes > (int)ring.size()) bytes = (int)ring.size();
  roomCv.wait(lock, [&] { return !deviceUp || (int)available() >= bytes; });
  return AUDSRV_ERR_NOERROR;
}

int audsrv_stop_audio() {
  std::lock_guard<std::mutex> lock(mixMutex);
  readPos = queued = 0;
  return AUDSRV_ERR_NOERROR;
}

int audsrv_available() {
  std::lock_guard<std::mutex> lock(mixMutex);
  return (int)available();
}

int audsrv_queued() {
  std::lock_guard<std::mutex> lock(mixMutex);
  return (int)queued;
}

int audsrv_on_fillbuf(int amount, audsrv_callback_t cb, void* arg) {
  std::lock_guard<std::mutex> lock(mixMutex);
  if (amount > (int)ring.size() / 2) return lastError = AUDSRV_ERR_ARGS;
  fillThreshold = amount;
  fillCb = cb;
  fillArg = arg;
  return AUDSRV_ERR_NOERROR;
}

int audsrv_get_error() { return lastError; }

const char* audsrv_get_error_string() {
  switch (lastError) {
    case AUDSRV_ERR_NOERROR: return "No error";
    case AUDSRV_ERR_FORMAT_NOT_SUPPORTED: return "Format not supported";
    case AUDSRV_ERR_ARGS: return "Invalid arguments";
    case AUDSRV_ERR_NO_MORE_CHANNELS: return "No more channels";
    case AUDSRV_ERR_FAILED_TO_LOAD_ADPCM: return "Failed to load ADPCM";
    default: return "Unknown error";
  }
}

int audsrv_adpcm_init() {
  std::lock_guard<std::mutex> lock(mixMutex);
  for (auto& v : voices) v = Voice{};
  samples.clear();
  return AUDSRV_ERR_NOERROR;
}

int audsrv_load_adpcm(audsrv_adpcm_t* adpcm, void* buffer, int size) {
  // The header audsrv's IOP side reads: "APCM", info (channels << 8, loop
  // << 16), pitch, reserved - then the SPU2 blocks.
  if (!adpcm || !buffer || size < 16) return -AUDSRV_ERR_ARGS;
  uint32_t words[3];
  std::memcpy(words, buffer, sizeof(words));
  Tyra::Platform::fromFile4(words, 3);
  Sample s;
  s.pitch = (int)words[2];
  decodeAdpcm(static_cast<const uint8_t*>(buffer) + 16, (size_t)size - 16, s);
  const int loop = (words[1] >> 16) & 0xFF;
  if (loop && s.loopStart < 0) s.loopStart = 0;
  std::lock_guard<std::mutex> lock(mixMutex);
  samples[adpcm] = std::move(s);
  adpcm->buffer = buffer;
  adpcm->size = size;
  adpcm->pitch = (int)words[2];
  adpcm->loop = loop;
  adpcm->channels = (words[1] >> 8) & 0xFF;
  return AUDSRV_ERR_NOERROR;
}

int audsrv_ch_play_adpcm(int ch, audsrv_adpcm_t* adpcm) {
  std::lock_guard<std::mutex> lock(mixMutex);
  auto it = samples.find(adpcm);
  if (it == samples.end()) return AUDSRV_ERR_ARGS;
  bool force = false;
  if (ch > 0 && (ch & AUDSRV_ADPCM_FORCE)) {
    force = true;
    ch &= ~AUDSRV_ADPCM_FORCE;
  }
  if (ch >= 0 && ch < kVoices) {
    if (voices[ch].sample && !force) return -AUDSRV_ERR_NO_MORE_CHANNELS;
  } else {
    ch = -1;
    for (int i = 0; i < kVoices && ch < 0; ++i)
      if (!voices[i].sample) ch = i;
    if (ch < 0) return -AUDSRV_ERR_NO_MORE_CHANNELS;
  }
  voices[ch].sample = &it->second;
  voices[ch].pos = 0.0;
  return ch;
}

int audsrv_is_adpcm_playing(int ch, audsrv_adpcm_t* adpcm) {
  std::lock_guard<std::mutex> lock(mixMutex);
  if (ch < 0 || ch >= kVoices) return 0;
  auto it = samples.find(adpcm);
  return voices[ch].sample && it != samples.end() &&
         voices[ch].sample == &it->second;
}

int audsrv_adpcm_set_volume_and_pan(int ch, int vol, int pan) {
  if (ch < 0 || ch >= kVoices) return -AUDSRV_ERR_ARGS;
  vol = std::clamp(vol, 0, 100);
  pan = std::clamp(pan, -100, 100);
  // The same pan law as audsrv: the far side is turned down linearly.
  int l = vol, r = vol;
  if (pan < 0) r = r * (100 + pan) / 100;
  if (pan > 0) l = l * (100 - pan) / 100;
  std::lock_guard<std::mutex> lock(mixMutex);
  voices[ch].left = volume(l);
  voices[ch].right = volume(r);
  return AUDSRV_ERR_NOERROR;
}

int audsrv_free_adpcm(audsrv_adpcm_t* adpcm) {
  std::lock_guard<std::mutex> lock(mixMutex);
  auto it = samples.find(adpcm);
  if (it == samples.end()) return AUDSRV_ERR_NOERROR;
  for (auto& v : voices)
    if (v.sample == &it->second) v.sample = nullptr;
  samples.erase(it);
  return AUDSRV_ERR_NOERROR;
}

// The SPU2's "this voice has ended" bits, which a game reads to find a free
// voice for a sound (AudioAdpcm::endedMask). Without them every voice looks
// busy and a sound of the lowest priority is never played.
u32 sceSdGetSwitch(u16 entry) {
  if ((entry & 0xFF00) != SD_SWITCH_ENDX) return 0;
  std::lock_guard<std::mutex> lock(mixMutex);
  u32 ended = 0;
  for (int ch = 0; ch < kVoices; ++ch)
    if (AUDSRV_ADPCM_CH_CORE(ch) == (entry & 1) && !voices[ch].sample) ended |= 1U << AUDSRV_ADPCM_CH_VOICE(ch);
  return ended;
}

}  // extern "C"
