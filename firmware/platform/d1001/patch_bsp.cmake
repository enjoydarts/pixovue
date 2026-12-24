# Keep optional chime initialization nonfatal. The pinned Seeed BSP currently
# uses ESP_ERROR_CHECK/assert in these paths, which would reboot the display if
# the codec or I2S peripheral is absent. Patch only the speaker path; do not
# initialize the unused microphone via bsp_extra_codec_init().
set(bsp_source "$ENV{PIXOVUE_D1001_BSP}/components/esp32_p4_re_terminal_d1001/src/esp32_p4_re_terminal_d1001.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${bsp_source}")
file(READ "${bsp_source}" bsp_code)

macro(bsp_replace_required old_code new_code description)
    string(FIND "${bsp_code}" "${old_code}" bsp_position)
    if(bsp_position EQUAL -1)
        message(FATAL_ERROR "Unexpected pinned Seeed BSP source: ${description}")
    endif()
    string(REPLACE "${old_code}" "${new_code}" bsp_code "${bsp_code}")
endmacro()

bsp_replace_required(
    "esp_err_t bsp_audio_init(const i2s_std_config_t *i2s_adc_config, const i2s_std_config_t *i2s_dac_config)\n{\n    if (i2s_tx_chan && i2s_rx_chan) {"
    "esp_err_t bsp_audio_init(const i2s_std_config_t *i2s_adc_config, const i2s_std_config_t *i2s_dac_config)\n{\n    esp_err_t ret = ESP_OK;\n    if (i2s_tx_chan && i2s_rx_chan) {"
    "bsp_audio_init signature")
bsp_replace_required("ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg_dac, &i2s_tx_chan, NULL));"
    "if ((ret = i2s_new_channel(&chan_cfg_dac, &i2s_tx_chan, NULL)) != ESP_OK) return ret;" "DAC I2S channel")
bsp_replace_required("ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg_adc, NULL, &i2s_rx_chan));"
    "if ((ret = i2s_new_channel(&chan_cfg_adc, NULL, &i2s_rx_chan)) != ESP_OK) return ret;" "ADC I2S channel")
bsp_replace_required("ESP_ERROR_CHECK(i2s_channel_init_std_mode(i2s_tx_chan, p_i2s_dac_cfg));"
    "if ((ret = i2s_channel_init_std_mode(i2s_tx_chan, p_i2s_dac_cfg)) != ESP_OK) return ret;" "DAC I2S mode")
bsp_replace_required("ESP_ERROR_CHECK(i2s_channel_enable(i2s_tx_chan));"
    "if ((ret = i2s_channel_enable(i2s_tx_chan)) != ESP_OK) return ret;" "DAC I2S enable")
bsp_replace_required("ESP_ERROR_CHECK(i2s_channel_init_tdm_mode(i2s_rx_chan, &tdm_cfg));"
    "if ((ret = i2s_channel_init_tdm_mode(i2s_rx_chan, &tdm_cfg)) != ESP_OK) return ret;" "ADC TDM mode")
bsp_replace_required("ESP_ERROR_CHECK(i2s_channel_enable(i2s_rx_chan));"
    "if ((ret = i2s_channel_enable(i2s_rx_chan)) != ESP_OK) return ret;" "ADC I2S enable")
bsp_replace_required("ESP_ERROR_CHECK(bsp_audio_init(NULL, NULL));"
    "if (bsp_audio_init(NULL, NULL) != ESP_OK) return NULL;" "speaker BSP call")
bsp_replace_required("assert(i2s_dac_data_if);" "if (!i2s_dac_data_if) return NULL;" "speaker I2S handle")
bsp_replace_required("const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();"
    "const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();\n    if (!gpio_if) return NULL;" "codec GPIO interface")
bsp_replace_required("assert(i2c_ctrl_if);" "if (!i2c_ctrl_if) return NULL;" "speaker I2C interface")
bsp_replace_required("assert(es8311_dev);" "if (!es8311_dev) return NULL;" "ES8311 device")

# Publish the filtered ADC sample before the BSP latches a discharging minimum.
# Retain the interpolated voltage estimate for the display.
bsp_replace_required("static int bsp_bat_volt = 0;"
    "static int bsp_bat_volt = 0;\nstatic int pixovue_display_bat_mv = 0;" "battery estimate storage")
bsp_replace_required("bsp_bat_volt_cur = volt_avg;"
    "bsp_bat_volt_cur = volt_avg;\n        __atomic_store_n(&pixovue_display_bat_mv, volt_avg, __ATOMIC_RELAXED);" "filtered battery sample")
bsp_replace_required("int bsp_usb_voltage_read(void)" [=[
void pixovue_battery_estimate_read(int *millivolts, int *percent)
{
    const int filtered = __atomic_load_n(&pixovue_display_bat_mv, __ATOMIC_RELAXED);
    *millivolts = filtered;
    *percent = vol_to_percentage((uint16_t)filtered);
}

int bsp_usb_voltage_read(void)]=] "battery display accessor")

set(patched_file "${CMAKE_BINARY_DIR}/d1001_bsp_patched.c")
file(WRITE "${patched_file}" "${bsp_code}")
set_source_files_properties("${bsp_source}" TARGET_DIRECTORY ${bsp_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(${bsp_lib} PRIVATE "${patched_file}")
