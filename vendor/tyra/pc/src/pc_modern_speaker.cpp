// The sound card of pc_modern_sound.hpp, and the files the sounds are in. This
// mix goes out beside the engine's own (pc_audio.cpp), whose 48 voices are the
// PS2's: four bits a sample, a hundred steps of loudness and no distance.
// Licensed under Apache License 2.0
#include "pc_modern_sound.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !defined(TYRA_PS3) && !defined(TYRA_XBOX360)  // theirs are ps3_modern_speaker.cpp and x360_modern_speaker.cpp
#define MA_NO_DECODING  // all of these as pc_audio.cpp builds it
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"
#endif

#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#if !defined(__APPLE__) && !defined(TYRA_PS3)
#include <malloc.h>
#endif
// A game may have a copy of its own, so this one goes by other names.
#define stb_vorbis_close tyra_stb_vorbis_close
#define stb_vorbis_decode_memory tyra_stb_vorbis_decode_memory
#define stb_vorbis_get_comment tyra_stb_vorbis_get_comment
#define stb_vorbis_get_error tyra_stb_vorbis_get_error
#define stb_vorbis_get_file_offset tyra_stb_vorbis_get_file_offset
#define stb_vorbis_get_frame_float tyra_stb_vorbis_get_frame_float
#define stb_vorbis_get_frame_short tyra_stb_vorbis_get_frame_short
#define stb_vorbis_get_frame_short_interleaved tyra_stb_vorbis_get_frame_short_interleaved
#define stb_vorbis_get_info tyra_stb_vorbis_get_info
#define stb_vorbis_get_sample_offset tyra_stb_vorbis_get_sample_offset
#define stb_vorbis_get_samples_float tyra_stb_vorbis_get_samples_float
#define stb_vorbis_get_samples_float_interleaved tyra_stb_vorbis_get_samples_float_interleaved
#define stb_vorbis_get_samples_short tyra_stb_vorbis_get_samples_short
#define stb_vorbis_get_samples_short_interleaved tyra_stb_vorbis_get_samples_short_interleaved
#define stb_vorbis_open_memory tyra_stb_vorbis_open_memory
#define stb_vorbis_seek tyra_stb_vorbis_seek
#define stb_vorbis_seek_frame tyra_stb_vorbis_seek_frame
#define stb_vorbis_seek_start tyra_stb_vorbis_seek_start
#define stb_vorbis_stream_length_in_samples tyra_stb_vorbis_stream_length_in_samples
#define stb_vorbis_stream_length_in_seconds tyra_stb_vorbis_stream_length_in_seconds
namespace {
#include "stb_vorbis.c"
}

namespace Tyra::Platform::Modern::Sound {

std::vector<float> decodeOgg(const std::string& bytes) {
  int channels = 0, rate = 0;
  short* out = nullptr;
  const int n = stb_vorbis_decode_memory(reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()), &channels, &rate, &out);
  std::vector<float> s;
  if (n > 0 && channels > 0 && rate > 0) {
    // To one channel, and to the mixer's rate if it was another.
    const double step = static_cast<double>(rate) / kRate;
    const auto at = [&](int k) {
      float sum = 0;
      for (int c = 0; c < channels; c++) sum += out[std::min(k, n - 1) * channels + c];
      return sum / static_cast<float>(channels) / 32768.0F;
    };
    s.resize(static_cast<size_t>(n / step));
    for (size_t k = 0; k < s.size(); k++) {
      const double p = static_cast<double>(k) * step;
      const int i = static_cast<int>(p);
      s[k] = at(i) + (at(i + 1) - at(i)) * static_cast<float>(p - i);
    }
  }
  std::free(out);
  return s;
}

OggReader::OggReader(const std::string& bytes) {
  int why = 0;
  stb_vorbis* v = stb_vorbis_open_memory(reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()), &why, nullptr);
  if (!v) return;
  file = v, channels = stb_vorbis_get_info(v).channels;
  step = static_cast<double>(stb_vorbis_get_info(v).sample_rate) / kRate;
  if (channels > 0) frames = static_cast<size_t>(stb_vorbis_stream_length_in_samples(v) / step);
}
OggReader::~OggReader() {
  if (file) stb_vorbis_close(static_cast<stb_vorbis*>(file));
}
void OggReader::from(size_t frame) {
  auto* v = static_cast<stb_vorbis*>(file);
  if (!v) return;
  if (frame) stb_vorbis_seek(v, static_cast<unsigned>(static_cast<double>(frame) * step));
  else stb_vorbis_seek_start(v);
  given = frame, there = 0, at = 0, before = 0, fresh = true;
}
size_t OggReader::read(int16_t* to, size_t many) {
  size_t n = 0;
  many = std::min(many, frames - given);
  const auto mixed = [&](int k) {
    if (k < 0) return before;
    float sum = 0;
    for (int c = 0; c < channels; c++) sum += some[k * channels + c];
    return sum / static_cast<float>(channels);
  };
  while (n < many) {
    // `at` is where the next one lies, from the first of `some`: -1 to 0 is
    // between the last of the piece before and this one.
    if (at > there - 1) {
      if (there) before = mixed(there - 1);
      at -= there;
      there = stb_vorbis_get_samples_short_interleaved(static_cast<stb_vorbis*>(file), channels, some, 2048);
      if (there <= 0) {
        there = 0, std::fill(to + n, to + many, int16_t{0}), n = many;
        break;
      }
      if (fresh) before = mixed(0), fresh = false;
      continue;
    }
    const int i = static_cast<int>(std::floor(at));
    const float a = mixed(i), b = i + 1 < there ? mixed(i + 1) : a;
    to[n++] = static_cast<int16_t>(a + (b - a) * static_cast<float>(at - i)), at += step;
  }
  return given += n, n;
}

std::vector<int16_t> unpackOgg(const std::string& bytes) {
  std::vector<int16_t> s;
  OggReader file(bytes);
  // Asked for this way, too little memory is an answer and not the end.
  if (void* room = file.size() ? std::malloc(file.size() * sizeof(int16_t)) : nullptr) {
    std::free(room);
    s.resize(file.size());
    file.read(s.data(), s.size());
  }
  return s;
}

#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
Take takeOf(std::string bytes) {
  Take t;
  int why = 0;
  stb_vorbis* v = stb_vorbis_open_memory(reinterpret_cast<const unsigned char*>(bytes.data()), static_cast<int>(bytes.size()), &why, nullptr);
  if (!v) {
    std::printf("sound: a file of %u bytes can't be opened, reason %d (3 is too little memory)\n", static_cast<unsigned>(bytes.size()), why);
    return t;
  }
  const double frames = stb_vorbis_stream_length_in_samples(v), rate = stb_vorbis_get_info(v).sample_rate;
  stb_vorbis_close(v);
  t.in = std::make_shared<Take::Inside>();
  t.in->frames = static_cast<size_t>(frames / (rate / kRate)), t.in->packed = std::move(bytes);
  return t;
}
#else
Take takeOf(std::string bytes) { return decodeOgg(bytes); }

struct Speaker::Inside {
  ma_device device;
  bool up = false;
};

Speaker::Speaker() : in(std::make_unique<Inside>()) {}
Speaker::~Speaker() {
  if (in->up) ma_device_uninit(&in->device);
}
void Speaker::start(Mixer& from) {
  if (const char* silent = std::getenv("TYRA_PC_SILENT"); in->up || (silent && *silent == '1')) return;
  ma_device_config c = ma_device_config_init(ma_device_type_playback);
  c.playback.format = ma_format_f32, c.playback.channels = 2, c.sampleRate = kRate, c.periodSizeInFrames = 512, c.pUserData = &from;
  c.dataCallback = [](ma_device* d, void* out, const void*, ma_uint32 frames) { static_cast<Mixer*>(d->pUserData)->render(static_cast<float*>(out), static_cast<int>(frames)); };
  if (ma_device_init(nullptr, &c, &in->device) != MA_SUCCESS) return;
  in->up = ma_device_start(&in->device) == MA_SUCCESS;
  if (!in->up) ma_device_uninit(&in->device);
}
#endif

}  // namespace Tyra::Platform::Modern::Sound
