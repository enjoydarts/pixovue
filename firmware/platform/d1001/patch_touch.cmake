# The pinned BSP toggles the physical reset pin immediately after loading RAM
# firmware and then expects its 0xB0 signature. Preserve that firmware with the
# GSLx680 software-reset sequence and correct the touch-data clear register.
set(touch_source "$ENV{PIXOVUE_D1001_BSP}/components/esp_lcd_touch_gsl3670/esp_lcd_touch_gsl3670.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${touch_source}")
file(READ "${touch_source}" touch_code)
set(original_sequence [=[    esp_lcd_touch_gsl3670_startup_chip(tp);
    touch_gsl3670_reset(tp);
    esp_lcd_touch_gsl3670_startup_chip(tp);]=])
set(fixed_sequence [=[    ESP_RETURN_ON_ERROR(esp_lcd_touch_gsl3670_startup_chip(tp), TAG, "start firmware");
    uint8_t reset = 0x88;
    ESP_RETURN_ON_ERROR(touch_gsl3670_i2c_write(tp, 0xe0, &reset, 1), TAG, "software reset");
    vTaskDelay(pdMS_TO_TICKS(10));
    reset = 0x04;
    ESP_RETURN_ON_ERROR(touch_gsl3670_i2c_write(tp, 0xe4, &reset, 1), TAG, "software reset clock");
    vTaskDelay(pdMS_TO_TICKS(10));
    uint8_t clear[4] = {0};
    ESP_RETURN_ON_ERROR(touch_gsl3670_i2c_write(tp, 0xbc, clear, 4), TAG, "software reset status");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(esp_lcd_touch_gsl3670_startup_chip(tp), TAG, "restart firmware");]=])
string(FIND "${touch_code}" "${original_sequence}" sequence_position)
if(sequence_position EQUAL -1)
    message(FATAL_ERROR "Unexpected Seeed GSL3670 initialization sequence")
endif()
string(REPLACE "${original_sequence}" "${fixed_sequence}" touch_code "${touch_code}")
string(REPLACE "addr = 0x88;\n    wrbuf[0] = 0x01;" "addr = 0x80;\n    wrbuf[0] = 0x03;" touch_code "${touch_code}")
# The controller reports up to ten points in a 44-byte packet, while the
# pinned driver allocates only 24 bytes and exposes three points to callers.
string(REPLACE "uint8_t touch_data[24];" "uint8_t touch_data[44] = {0};" touch_code "${touch_code}")
string(REPLACE "touch_data, 44);\n    Finger_num = touch_data[0];" "touch_data, sizeof(touch_data));\n    ESP_RETURN_ON_ERROR(err, TAG, \"read touch report\");\n    Finger_num = touch_data[0] <= 10 ? touch_data[0] : 0;" touch_code "${touch_code}")
string(REPLACE "Finger_num = cinfo.finger_num;" "Finger_num = cinfo.finger_num > MAX_FINGER_NUM ? MAX_FINGER_NUM : cinfo.finger_num;" touch_code "${touch_code}")
string(REPLACE "// strength[i] = XY_Coordinate[i].finger_id;" "if (strength) strength[i] = 0;" touch_code "${touch_code}")
set(patched_file "${CMAKE_BINARY_DIR}/gsl3670_patched.c")
file(WRITE "${patched_file}" "${touch_code}")
idf_component_get_property(touch_lib esp_lcd_touch_gsl3670 COMPONENT_LIB)
set_source_files_properties("${touch_source}" TARGET_DIRECTORY ${touch_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(${touch_lib} PRIVATE "${patched_file}")
