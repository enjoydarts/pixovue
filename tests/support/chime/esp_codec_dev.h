#pragma once
#include <cstddef>
using esp_codec_dev_handle_t=void*;
struct esp_codec_dev_sample_info_t {int bits_per_sample,channel,sample_rate;};
constexpr int ESP_CODEC_DEV_OK=0;
inline bool failOpen=false,failWrite=false;
inline size_t writes=0,closes=0;
inline int esp_codec_dev_open(esp_codec_dev_handle_t,esp_codec_dev_sample_info_t*){return failOpen?-1:0;}
inline int esp_codec_dev_set_out_vol(esp_codec_dev_handle_t,int){return 0;}
inline int esp_codec_dev_write(esp_codec_dev_handle_t,void*,size_t){++writes;return failWrite?-1:0;}
inline int esp_codec_dev_close(esp_codec_dev_handle_t){++closes;return 0;}
