# Keep optional chime initialization nonfatal. The pinned Seeed BSP currently
# uses ESP_ERROR_CHECK/assert in these paths, which would reboot the display if
# the codec or I2S peripheral is absent. Patch only the speaker path; do not
# initialize the unused microphone via bsp_extra_codec_init().
set(audio_source "$ENV{PIXOVUE_D1001_BSP}/components/esp32_p4_re_terminal_d1001/src/esp32_p4_re_terminal_d1001.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${audio_source}")
file(READ "${audio_source}" audio_code)

macro(audio_replace_required old_code new_code description)
    string(FIND "${audio_code}" "${old_code}" audio_position)
    if(audio_position EQUAL -1)
        message(FATAL_ERROR "Unexpected pinned Seeed audio initialization source: ${description}")
    endif()
    string(REPLACE "${old_code}" "${new_code}" audio_code "${audio_code}")
endmacro()

audio_replace_required(
    "esp_err_t bsp_audio_init(const i2s_std_config_t *i2s_adc_config, const i2s_std_config_t *i2s_dac_config)\n{\n    if (i2s_tx_chan && i2s_rx_chan) {"
    "esp_err_t bsp_audio_init(const i2s_std_config_t *i2s_adc_config, const i2s_std_config_t *i2s_dac_config)\n{\n    esp_err_t ret = ESP_OK;\n    if (i2s_tx_chan && i2s_rx_chan) {"
    "bsp_audio_init signature")
audio_replace_required("ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg_dac, &i2s_tx_chan, NULL));"
    "if ((ret = i2s_new_channel(&chan_cfg_dac, &i2s_tx_chan, NULL)) != ESP_OK) return ret;" "DAC I2S channel")
audio_replace_required("ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg_adc, NULL, &i2s_rx_chan));"
    "if ((ret = i2s_new_channel(&chan_cfg_adc, NULL, &i2s_rx_chan)) != ESP_OK) return ret;" "ADC I2S channel")
audio_replace_required("ESP_ERROR_CHECK(i2s_channel_init_std_mode(i2s_tx_chan, p_i2s_dac_cfg));"
    "if ((ret = i2s_channel_init_std_mode(i2s_tx_chan, p_i2s_dac_cfg)) != ESP_OK) return ret;" "DAC I2S mode")
audio_replace_required("ESP_ERROR_CHECK(i2s_channel_enable(i2s_tx_chan));"
    "if ((ret = i2s_channel_enable(i2s_tx_chan)) != ESP_OK) return ret;" "DAC I2S enable")
audio_replace_required("ESP_ERROR_CHECK(i2s_channel_init_tdm_mode(i2s_rx_chan, &tdm_cfg));"
    "if ((ret = i2s_channel_init_tdm_mode(i2s_rx_chan, &tdm_cfg)) != ESP_OK) return ret;" "ADC TDM mode")
audio_replace_required("ESP_ERROR_CHECK(i2s_channel_enable(i2s_rx_chan));"
    "if ((ret = i2s_channel_enable(i2s_rx_chan)) != ESP_OK) return ret;" "ADC I2S enable")
audio_replace_required("ESP_ERROR_CHECK(bsp_audio_init(NULL, NULL));"
    "if (bsp_audio_init(NULL, NULL) != ESP_OK) return NULL;" "speaker BSP call")
audio_replace_required("assert(i2s_dac_data_if);" "if (!i2s_dac_data_if) return NULL;" "speaker I2S handle")
audio_replace_required("const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();"
    "const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();\n    if (!gpio_if) return NULL;" "codec GPIO interface")
audio_replace_required("assert(i2c_ctrl_if);" "if (!i2c_ctrl_if) return NULL;" "speaker I2C interface")
audio_replace_required("assert(es8311_dev);" "if (!es8311_dev) return NULL;" "ES8311 device")

set(patched_file "${CMAKE_BINARY_DIR}/d1001_audio_nonfatal.c")
file(WRITE "${patched_file}" "${audio_code}")
idf_component_get_property(bsp_audio_lib esp32_p4_re_terminal_d1001 COMPONENT_LIB)
set_source_files_properties("${audio_source}" TARGET_DIRECTORY ${bsp_audio_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(${bsp_audio_lib} PRIVATE "${patched_file}")
