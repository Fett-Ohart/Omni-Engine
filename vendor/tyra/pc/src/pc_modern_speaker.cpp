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

#define MA_NO_DECODING  // all of these as pc_audio.cpp builds it
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"

#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#ifndef __APPLE__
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

}  // namespace Tyra::Platform::Modern::Sound
