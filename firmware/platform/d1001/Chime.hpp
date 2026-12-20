#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "esp_codec_dev.h"
#include "esp32_p4_re_terminal_d1001.h"

namespace pixovue::d1001 {
// Lightweight optional speaker output for the D1001 ES8311. The BSP source is
// patched by patch_audio.cmake so failures return here rather than aborting.
class D1001Chime {
 public:
  bool begin() {
    if (opened_) return true;
    if (attempted_) return false;
    attempted_ = true;
    codec_ = bsp_audio_codec_speaker_init();
    if (!codec_) return false;
    esp_codec_dev_sample_info_t format{};
    format.bits_per_sample = 16;
    format.channel = 1;
    format.sample_rate = kSampleRate;
    if (esp_codec_dev_open(codec_, &format) != ESP_CODEC_DEV_OK) {
      codec_ = nullptr;
      return false;
    }
    opened_ = true;
    return true;
  }

  // Writes a short, three-note C major chime. Run this from a dedicated audio
  // task: codec writes are synchronous and take about half a second.
  bool play(uint8_t volumePct) {
    if (!opened_ || !codec_ || volumePct > 100) return false;
    if (volumePct == 0) return true;
    if (esp_codec_dev_set_out_vol(codec_, volumePct) != ESP_CODEC_DEV_OK) return false;
    std::array<int16_t, kFrameCount> pcm{};
    constexpr std::array<float, 3> notes{{523.25f, 659.25f, 783.99f}};
    constexpr int noteFrames = 2'240;  // 140ms
    constexpr int gapFrames = 320;     // 20ms
    constexpr int fadeFrames = 80;
    size_t frame = 0;
    for (float frequency : notes) {
      for (int i = 0; i < noteFrames; ++i, ++frame) {
        const int envelope = std::min({i + 1, noteFrames - i, fadeFrames});
        const float phase = 2.0f * 3.14159265358979323846f * frequency * i / kSampleRate;
        const float amplitude = 7200.0f * envelope / fadeFrames;
        pcm[frame] = static_cast<int16_t>(std::lround(std::sin(phase) * amplitude));
      }
      frame += gapFrames;  // pre-zeroed silence between notes
    }
    return esp_codec_dev_write(codec_, pcm.data(), static_cast<int>(pcm.size() * sizeof(pcm[0]))) ==
           ESP_CODEC_DEV_OK;
  }

 private:
  static constexpr uint32_t kSampleRate = 16'000;
  static constexpr size_t kFrameCount = 3 * (2'240 + 320);
  esp_codec_dev_handle_t codec_ = nullptr;
  bool attempted_ = false, opened_ = false;
};
}  // namespace pixovue::d1001
