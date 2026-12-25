#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <esp_partition.h>

#include "esp_codec_dev.h"
#include "esp32_p4_re_terminal_d1001.h"

namespace pixovue::d1001 {
// Lightweight optional speaker output for the D1001 ES8311. The BSP source is
// patched by patch_bsp.cmake so failures return here rather than aborting.
class D1001Chime {
 public:
  bool begin() {
    if (opened_) return true;
    if (!codec_) codec_ = bsp_audio_codec_speaker_init();
    if (!codec_) return false;
    esp_codec_dev_sample_info_t format{};
    format.bits_per_sample = 16;
    format.channel = 1;
    format.sample_rate = kSampleRate;
    if (esp_codec_dev_open(codec_, &format) != ESP_CODEC_DEV_OK) {
      esp_codec_dev_close(codec_);
      return false;
    }
    opened_ = true;
    return true;
  }
  void recover() {
    if(opened_&&codec_)esp_codec_dev_close(codec_);
    opened_=false;
  }

  enum class Tone : uint8_t { Chime, Forecast, Warning, TsunamiWarning, TsunamiAdvisory, SpaceWeather };
  static int priority(Tone tone, bool preview=false) {
    if (preview) return 1;
    switch(tone) {
      case Tone::Warning: return 5;
      case Tone::TsunamiWarning: return 4;
      case Tone::Forecast: return 3;
      case Tone::TsunamiAdvisory: return 2;
      case Tone::SpaceWeather: return 1;
      default: return 0;
    }
  }
  static bool tsunami(Tone tone) {return tone==Tone::TsunamiWarning||tone==Tone::TsunamiAdvisory;}
  bool customWarningAvailable() { return validatePersonalWarning(); }
  uint32_t customWarningSamples() const { return warningSampleCount_; }
  bool lastWarningWasCustom() const { return lastWarningWasCustom_; }
  enum class Result { Completed, Interrupted, Failed };
  template<typename Continue, typename Started>
  Result playTracked(uint8_t volumePct, Tone tone, Continue keepPlaying, Started onStarted) {
    if (!opened_ || !codec_ || volumePct > 100) return Result::Failed;
    if (!volumePct || !keepPlaying()) return Result::Interrupted;
    if (esp_codec_dev_set_out_vol(codec_, volumePct) != ESP_CODEC_DEV_OK) return Result::Failed;
    bool started=false;
    auto write=[&](void* data,size_t size){
      if(esp_codec_dev_write(codec_,data,size)!=ESP_CODEC_DEV_OK)return false;
      if(!started){started=true;onStarted();}
      return true;
    };
    lastWarningWasCustom_ = false;
    if (tone == Tone::Warning && validatePersonalWarning()) {
      const auto result = playPersonalWarning(keepPlaying,write);
      if (result == PersonalWarningResult::Completed) {
        lastWarningWasCustom_ = true;
        return Result::Completed;
      }
      if (result == PersonalWarningResult::Interrupted) return Result::Interrupted;
      if (result == PersonalWarningResult::CodecFailed || started) return Result::Failed;
      warningAssetValid_ = false;
      warningSampleCount_ = 0;
    }
    constexpr float chime[] = {523.25f,659.25f,783.99f};
    constexpr float forecast[] = {440.f,587.33f,440.f};
    constexpr float warning[] = {880.f,660.f,880.f,660.f,880.f,660.f};
    constexpr float tsunamiWarning[] = {392.f,294.f,392.f,294.f,392.f,294.f};
    constexpr float tsunamiAdvisory[] = {330.f,392.f,330.f};
    constexpr float spaceWeather[] = {570.f, 810.f};
    const bool spaceCue = tone == Tone::SpaceWeather;
    const float* notes = spaceCue ? spaceWeather :
        tone==Tone::Chime?chime:tone==Tone::Forecast?forecast:tone==Tone::TsunamiWarning?tsunamiWarning:tone==Tone::TsunamiAdvisory?tsunamiAdvisory:warning;
    const size_t count = spaceCue ? 2 : tone==Tone::Warning||tone==Tone::TsunamiWarning?6:3;
    constexpr int chunk=320, fade=80;
    int frames=spaceCue?1920:tone==Tone::Chime?2240:tone==Tone::Forecast?2880:tone==Tone::TsunamiWarning?5120:3840;
    std::array<int16_t,chunk> pcm{};
    for(size_t note=0;note<count;++note){
      for(int offset=0;offset<frames;offset+=chunk){
        if(!keepPlaying())return Result::Interrupted;
        for(int i=0;i<chunk;++i){
          int frame=offset+i;int envelope=std::min({frame+1,frames-frame,fade});
          float phase=2.0f*3.14159265358979323846f*notes[note]*frame/kSampleRate;
          pcm[i]=static_cast<int16_t>(std::lround(std::sin(phase)*7200.f*envelope/fade));
        }
        if(!write(pcm.data(),sizeof(pcm)))return Result::Failed;
      }
      if(!keepPlaying())return Result::Interrupted;
      pcm.fill(0);if(!write(pcm.data(),sizeof(pcm)))return Result::Failed;
    }
    return Result::Completed;
  }
  template<typename Continue>
  bool play(uint8_t volumePct,Tone tone,Continue keepPlaying) {
    return playTracked(volumePct,tone,keepPlaying,[](){})!=Result::Failed;
  }
  bool play(uint8_t volumePct) { return play(volumePct,Tone::Chime,[](){return true;}); }

 private:
  static constexpr uint32_t kSampleRate = 16'000;
  enum class PersonalWarningResult { Completed, Interrupted, ReadFailed, CodecFailed };
  bool validatePersonalWarning() {
    if (warningValidated_) return warningAssetValid_;
    const auto* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_ANY, "alert_audio");
    if (!partition || partition->size < 20) { warningValidated_ = true; return false; }
    uint8_t header[20]{};
    if (esp_partition_read(partition, 0, header, sizeof(header)) != ESP_OK ||
        memcmp(header, "PVWAV16\0", 8) || header[8] != 1 || header[9] || header[10] || header[11]) { warningValidated_ = true; return false; }
    const uint32_t sampleCount = uint32_t(header[12]) | uint32_t(header[13]) << 8 |
        uint32_t(header[14]) << 16 | uint32_t(header[15]) << 24;
    const uint32_t expectedCrc = uint32_t(header[16]) | uint32_t(header[17]) << 8 |
        uint32_t(header[18]) << 16 | uint32_t(header[19]) << 24;
    if (!sampleCount || sampleCount > (partition->size - 20) / 2) { warningValidated_ = true; return false; }
    uint32_t crc = 0xffffffffu;
    std::array<uint8_t,640> bytes{};
    for (uint32_t offset = 0; offset < sampleCount * 2; ) {
      const size_t count = std::min<size_t>(bytes.size(), sampleCount * 2 - offset);
      if (esp_partition_read(partition, 20 + offset, bytes.data(), count) != ESP_OK) { warningValidated_ = true; return false; }
      for (size_t i=0;i<count;++i) { crc ^= bytes[i]; for(int bit=0;bit<8;++bit) crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u))); }
      offset += count;
    }
    if (~crc != expectedCrc) { warningValidated_ = true; return false; }
    warningAssetValid_ = true;
    warningValidated_ = true;
    warningSampleCount_ = sampleCount;
    return true;
  }
  template<typename Continue,typename Write>
  PersonalWarningResult playPersonalWarning(Continue keepPlaying,Write write) {
    const auto* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_ANY, "alert_audio");
    if (!partition || partition->size < 20) return PersonalWarningResult::ReadFailed;
    const uint32_t sampleCount = warningSampleCount_;
    std::array<int16_t,320> pcm{};
    for (uint32_t frame=0;frame<sampleCount;frame+=pcm.size()) {
      if(!keepPlaying())return PersonalWarningResult::Interrupted;
      const size_t samples=std::min<size_t>(pcm.size(),sampleCount-frame);
      if(esp_partition_read(partition,20+frame*2,pcm.data(),samples*2)!=ESP_OK)return PersonalWarningResult::ReadFailed;
      if(!write(pcm.data(),samples*2))return PersonalWarningResult::CodecFailed;
    }
    return PersonalWarningResult::Completed;
  }
  esp_codec_dev_handle_t codec_ = nullptr;
  bool opened_ = false;
  bool warningAssetValid_ = false;
  bool warningValidated_ = false, lastWarningWasCustom_ = false;
  uint32_t warningSampleCount_ = 0;
};
}  // namespace pixovue::d1001
