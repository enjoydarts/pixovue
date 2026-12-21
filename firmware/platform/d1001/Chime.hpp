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

  enum class Tone : uint8_t { Chime, Forecast, Warning, TsunamiWarning, TsunamiAdvisory };
  static int priority(Tone tone, bool preview=false) {
    if (preview) return 1;
    switch(tone) {
      case Tone::Warning: return 5;
      case Tone::TsunamiWarning: return 4;
      case Tone::Forecast: return 3;
      case Tone::TsunamiAdvisory: return 2;
      default: return 0;
    }
  }
  static bool tsunami(Tone tone) {return tone==Tone::TsunamiWarning||tone==Tone::TsunamiAdvisory;}
  template<typename Continue>
  bool play(uint8_t volumePct, Tone tone, Continue keepPlaying) {
    if (!opened_ || !codec_ || volumePct > 100) return false;
    if (!volumePct) return true;
    if (esp_codec_dev_set_out_vol(codec_, volumePct) != ESP_CODEC_DEV_OK) return false;
    constexpr float chime[] = {523.25f,659.25f,783.99f};
    constexpr float forecast[] = {440.f,587.33f,440.f};
    constexpr float warning[] = {880.f,660.f,880.f,660.f,880.f,660.f};
    constexpr float tsunamiWarning[] = {392.f,294.f,392.f,294.f,392.f,294.f};
    constexpr float tsunamiAdvisory[] = {330.f,392.f,330.f};
    const float* notes = tone==Tone::Chime?chime:tone==Tone::Forecast?forecast:tone==Tone::TsunamiWarning?tsunamiWarning:tone==Tone::TsunamiAdvisory?tsunamiAdvisory:warning;
    const size_t count=tone==Tone::Warning||tone==Tone::TsunamiWarning?6:3;
    constexpr int chunk=320, fade=80;
    int frames=tone==Tone::Chime?2240:tone==Tone::Forecast?2880:tone==Tone::TsunamiWarning?5120:3840;
    std::array<int16_t,chunk> pcm{};
    for(size_t note=0;note<count;++note){
      for(int offset=0;offset<frames;offset+=chunk){
        if(!keepPlaying())return true;
        for(int i=0;i<chunk;++i){
          int frame=offset+i;int envelope=std::min({frame+1,frames-frame,fade});
          float phase=2.0f*3.14159265358979323846f*notes[note]*frame/kSampleRate;
          pcm[i]=static_cast<int16_t>(std::lround(std::sin(phase)*7200.f*envelope/fade));
        }
        if(esp_codec_dev_write(codec_,pcm.data(),sizeof(pcm))!=ESP_CODEC_DEV_OK)return false;
      }
      if(!keepPlaying())return true;
      pcm.fill(0);if(esp_codec_dev_write(codec_,pcm.data(),sizeof(pcm))!=ESP_CODEC_DEV_OK)return false;
    }
    return true;
  }
  bool play(uint8_t volumePct) { return play(volumePct,Tone::Chime,[](){return true;}); }

 private:
  static constexpr uint32_t kSampleRate = 16'000;
  esp_codec_dev_handle_t codec_ = nullptr;
  bool attempted_ = false, opened_ = false;
};
}  // namespace pixovue::d1001
