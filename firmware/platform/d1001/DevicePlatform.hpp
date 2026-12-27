#pragma once

#include <Arduino.h>
#include <M5GFX.h>
#include <WiFi.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "D1001OrientationImu.hpp"
#include "PlatformTypes.hpp"
#include "LcdTransferState.hpp"
#include "display.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp32_p4_re_terminal_d1001.h"
#include "esp_heap_caps.h"
#include "esp_io_expander.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_wifi.h"
#include "freertos/semphr.h"
#include "touch.h"

// The pinned Seeed BSP owns this I/O expander handle after bsp_power_init.
extern "C" esp_io_expander_handle_t io_expander;
extern "C" esp_err_t bsp_pixovue_lte_set_level(uint32_t, uint8_t);
extern "C" void pixovue_battery_estimate_read(int* millivolts, int* percent);

namespace miruba {

// Use the same USB Serial/JTAG driver for provisioning and ESP-IDF boot logs.
class UsbProvisioningConsole {
 public:
  bool begin() {
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = 2048;
    config.tx_buffer_size = 2048;
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) return false;
    usb_serial_jtag_vfs_use_driver();
    return true;
  }
  int available() {
    if (pending_ >= 0) return 1;
    uint8_t byte;
    if (usb_serial_jtag_read_bytes(&byte, 1, 0) != 1) return 0;
    pending_ = byte;
    return 1;
  }
  int read() {
    if (!available()) return -1;
    const int byte = pending_;
    pending_ = -1;
    return byte;
  }
  int printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    char buffer[768];
    const int result = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (result <= 0 || result >= int(sizeof(buffer))) return -1;
    return usb_serial_jtag_write_bytes(buffer, result, pdMS_TO_TICKS(100));
  }
  void println(const char* value) { printf("%s\n", value); }

 private:
  int pending_ = -1;
};

class DevicePlatform {
 public:
  using UpdateResult = d1001::LcdUpdateResult;

  bool begin() {
    if (!serial_.begin()) return false;
    ESP_LOGI("miruba-d1001", "power initialization");
    if (bsp_power_init() != ESP_OK) return false;
    ESP_LOGI("miruba-d1001", "display initialization");
    esp_lcd_panel_io_handle_t panel_io = nullptr;
    if (bsp_display_new(nullptr, &panel_, &panel_io) != ESP_OK || panel_ == nullptr) return false;
    ESP_LOGI("miruba-d1001", "touch initialization");
    // The touch controller retains RAM firmware across P4 warm resets.
    // Pulse its dedicated reset line before the BSP loads firmware again.
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_pixovue_lte_set_level(BSP_LCD_TOUCH_RST, 0));
    delay(30);
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_pixovue_lte_set_level(BSP_LCD_TOUCH_RST, 1));
    delay(120);
    const esp_err_t touchResult = bsp_touch_new(nullptr, &touch_);
    if (touchResult != ESP_OK) {
      touch_ = nullptr;
      ESP_LOGW("miruba-d1001", "Touch initialization failed: %s", esp_err_to_name(touchResult));
    }
    transferDone_ = xSemaphoreCreateBinary();
    if (!transferDone_) return false;
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    callbacks.on_color_trans_done = transferComplete;
    if (esp_lcd_dpi_panel_register_event_callbacks(panel_, &callbacks, this) != ESP_OK) return false;

    ESP_LOGI("miruba-d1001", "framebuffer allocation");
    sprite_.setPsram(true);
#if CONFIG_BSP_LCD_COLOR_FORMAT_RGB888
    // ESP DPI and LVGL use the native little-endian packed RGB888 representation (B,G,R).
    sprite_.setColorDepth(lgfx::color_depth_t::rgb888_nonswapped);
#else
    sprite_.setColorDepth(lgfx::color_depth_t::rgb565_nonswapped);
#endif
    if (sprite_.createSprite(pixovue::kPhysicalDisplayWidth, pixovue::kPhysicalDisplayHeight) == nullptr)
      return false;
    sprite_.setRotation(spriteRotation(orientation_));
    sprite_.fillScreen(TFT_BLACK);
    sprite_.setSwapBytes(false);
    if (esp_lcd_panel_disp_on_off(panel_, true) != ESP_OK) return false;
    ESP_LOGI("miruba-d1001", "display ready, %dx%d %d-bit", int(sprite_.width()), int(sprite_.height()),
             colorBits());
    return setBrightness(13);
  }

  UsbProvisioningConsole& serial() { return serial_; }
  lgfx::LovyanGFX& display() {
    dirty_ = true;
    return sprite_;
  }

  static constexpr int colorBits() {
#if CONFIG_BSP_LCD_COLOR_FORMAT_RGB888
    return 24;
#else
    return 16;
#endif
  }
  static constexpr int bytesPerPixel() { return colorBits() / 8; }
  static constexpr size_t framebufferBytes() {
    return size_t(pixovue::kPhysicalDisplayWidth) * pixovue::kPhysicalDisplayHeight * bytesPerPixel();
  }
  void* framebuffer() { return sprite_.getBuffer(); }
  const void* framebuffer() const { return sprite_.getBuffer(); }
  pixovue::DisplayOrientation orientation() const { return orientation_; }
  uint32_t orientationGeneration() const { return orientationGeneration_; }
  int width() const { return transform().width(); }
  int height() const { return transform().height(); }

  bool setOrientation(pixovue::DisplayOrientation orientation) {
    if (!pixovue::isFixedOrientation(orientation)) return false;
    if (orientation_ == orientation) return true;
    if (!canRender()) return false;
    sprite_.setRotation(spriteRotation(orientation));
    if (sprite_.width() != pixovue::orientationWidth(orientation) ||
        sprite_.height() != pixovue::orientationHeight(orientation)) {
      sprite_.setRotation(spriteRotation(orientation_));
      return false;
    }
    orientation_ = orientation;
    ++orientationGeneration_;
    dirty_ = true;
    fullRedrawPending_ = true;
    previousPressed_ = false;
    waitForTouchRelease_ = true;
    lastX_ = lastY_ = -1;
    return true;
  }

  void setOrientationMonitoring(bool enabled) { orientationImu_.setMonitoring(enabled); }
  pixovue::OrientationSample orientationSample() const { return orientationImu_.latest(); }

  size_t pixelIndex(int x, int y) const { return transform().pixelIndex({x, y}); }
  uint32_t readRgb(int x, int y) const {
    if (!transform().containsLogical({x, y})) return 0;
    const size_t i = pixelIndex(x, y);
    if constexpr (colorBits() == 24) {
      const auto* b = static_cast<const uint8_t*>(framebuffer()) + i * 3;
      return uint32_t(b[2]) << 16 | uint32_t(b[1]) << 8 | b[0];
    } else {
      const auto v = static_cast<const uint16_t*>(framebuffer())[i];
      const uint32_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
      return ((r << 3) | (r >> 2)) << 16 | ((g << 2) | (g >> 4)) << 8 | ((b << 3) | (b >> 2));
    }
  }
  void writeRgb(int x, int y, uint32_t rgb) {
    if (!transform().containsLogical({x, y})) return;
    const size_t i = pixelIndex(x, y);
    if constexpr (colorBits() == 24) {
      auto* b = static_cast<uint8_t*>(framebuffer()) + i * 3;
      b[0] = rgb;
      b[1] = rgb >> 8;
      b[2] = rgb >> 16;
    } else
      static_cast<uint16_t*>(framebuffer())[i] = lgfx::color565(rgb >> 16, rgb >> 8, rgb);
  }
  void write565(int x, int y, uint16_t value) {
    if constexpr (colorBits() == 16) {
      if (transform().containsLogical({x, y}))
        static_cast<uint16_t*>(framebuffer())[pixelIndex(x, y)] = value;
    } else {
      const uint32_t r = (value >> 11) & 31, g = (value >> 5) & 63, b = value & 31;
      writeRgb(x, y, ((r << 3) | (r >> 2)) << 16 | ((g << 2) | (g >> 4)) << 8 | ((b << 3) | (b >> 2)));
    }
  }
  uint32_t transferMicros() const { return transferMicros_; }
  size_t transferredBytes() const { return transferBytes_; }
  // A logical rectangle is rotated into physical portrait coordinates. The DPI
  // API requires packed rows; partial rectangles use an aligned PSRAM snapshot.
  bool canRender() {
    consumeTransferCompletion();
    return panel_ != nullptr && framebuffer() != nullptr && !transferState_.inFlight() &&
           !completionAmbiguous_;
  }
  bool lastUpdateOk() const { return lastUpdateOk_; }
  uint32_t lcdSubmitCount() const { return transferState_.submittedCount(); }
  uint32_t lcdCompleteCount() const { return transferState_.completedCount(); }
  uint32_t lcdTimeoutCount() const { return transferState_.timeoutCount(); }
  uint32_t lcdStaleCompletionCount() const { return transferState_.staleCompletionCount(); }

  UpdateResult update() { return update(0, 0, width(), height()); }

  UpdateResult update(int x, int y, int w, int h) {
    lastUpdateOk_ = false;
    if (panel_ == nullptr || !framebuffer()) return UpdateResult::recovery_failed;
    consumeTransferCompletion();
    if (completionAmbiguous_) return UpdateResult::recovery_failed;
    // A previous transfer still owns its source. Keep dirty_ so the newest
    // framebuffer is submitted after the callback releases the snapshot.
    if (transferState_.inFlight()) return UpdateResult::in_flight;
    if (!dirty_) {
      lastUpdateOk_ = true;
      return UpdateResult::no_change;
    }

    const auto region = transform().toPhysicalRect({x, y, w, h});
    if (region.empty()) {
      lastUpdateOk_ = true;
      return UpdateResult::no_change;
    }
    const bool isFullFrame = region.w == pixovue::kPhysicalDisplayWidth &&
                             region.h == pixovue::kPhysicalDisplayHeight;
    if (fullRedrawPending_ && !isFullFrame) return UpdateResult::in_flight;
    auto* source = static_cast<const uint8_t*>(framebuffer());
    int sx = region.x, sy = region.y, sw = region.w, sh = region.h;
    bool renderBufferPinned = true;
    if (!isFullFrame) {
      // Align rectangles to four physical pixels for DMA2D bursts.
      const auto aligned = pixovue::alignDisplayTransferRect(region);
      sx = aligned.x;
      sw = aligned.w;
      const size_t size = size_t(sw) * sh * bytesPerPixel();
      if (ensurePartialCapacity(size)) {
        for (int row = 0; row < sh; ++row)
          memcpy(partial_ + size_t(row) * sw * bytesPerPixel(),
                 source + (size_t(sy + row) * pixovue::kPhysicalDisplayWidth + sx) * bytesPerPixel(), size_t(sw) * bytesPerPixel());
        source = partial_;
        renderBufferPinned = false;
      } else {
        // Fall back to a whole-frame zero-copy submit; the sprite stays owned
        // by DMA until the callback, so rendering is gated by canRender().
        sx = sy = 0;
        sw = pixovue::kPhysicalDisplayWidth;
        sh = pixovue::kPhysicalDisplayHeight;
      }
    }
    const size_t bytes = size_t(sw) * sh * bytesPerPixel();
    const auto started = static_cast<uint32_t>(esp_timer_get_time());
    // A completion token from a timed out transfer can remain in the semaphore
    // after its counter has already been consumed.
    while (xSemaphoreTake(transferDone_, 0) == pdTRUE) {
    }
    // Publish the generation before draw_bitmap; a very fast completion may
    // interrupt before the function returns.
    const uint32_t generation = transferState_.begin(started, bytes, renderBufferPinned);
    if (generation == 0) return UpdateResult::in_flight;
    const auto result = esp_lcd_panel_draw_bitmap(panel_, sx, sy, sx + sw, sy + sh, source);
    if (result != ESP_OK) {
      transferState_.reject(generation);
      ESP_LOGE("pixovue-display", "LCD update failed: %s", esp_err_to_name(result));
      return UpdateResult::submit_error;
    }

    if (fullRedrawPending_) orientationFrameGeneration_ = generation;
    dirty_ = false;
    xSemaphoreTake(transferDone_, pdMS_TO_TICKS(kTransferTimeoutMs));
    consumeTransferCompletion();
    if (completionAmbiguous_) return UpdateResult::recovery_failed;
    if (transferState_.inFlight()) {
      transferState_.poll(static_cast<uint32_t>(esp_timer_get_time()), kTransferTimeoutUs);
      ESP_LOGE("pixovue-display", "LCD transfer timed out (generation %u)",
               static_cast<unsigned>(generation));
      return UpdateResult::timeout;
    }
    lastUpdateOk_ = true;
    transferMicros_ = transferState_.elapsedUs();
    transferBytes_ = transferState_.completedBytes();
    return UpdateResult::completed;
  }

  TouchSample touch() {
    TouchSample sample{};
    touchCancelled_ = false;
    if (!touch_) return sample;

    esp_lcd_touch_point_data_t points[5]{};
    uint8_t count = 0;
    if (esp_lcd_touch_read_data(touch_) != ESP_OK ||
        esp_lcd_touch_get_data(touch_, points, &count, 5) != ESP_OK) {
      cancelTouch();
      touchActive_ = false;
      return sample;
    }
    touchActive_ = count != 0;
    if (fullRedrawPending_ || waitForTouchRelease_) {
      waitForTouchRelease_ = touchActive_;
      return sample;
    }
    if (count == 0) {
      sample.released = previousPressed_;
      sample.x = lastX_;
      sample.y = lastY_;
      previousPressed_ = false;
      return sample;
    }

    // esp_lcd_touch_get_data has already applied the BSP mirror flags.
    const auto mapping = transform();
    const pixovue::DisplayPoint raw{points[0].x, points[0].y};
    if (!mapping.containsPhysical(raw)) {
      cancelTouch();
      return sample;
    }
    const auto first = mapping.toLogical(raw);
    sample.rawX = raw.x;
    sample.rawY = raw.y;
    sample.x = first.x;
    sample.y = first.y;
    if (count >= 2) {
      const pixovue::DisplayPoint rawSecond{points[1].x, points[1].y};
      if (mapping.containsPhysical(rawSecond)) {
        const auto second = mapping.toLogical(rawSecond);
        sample.x2 = second.x;
        sample.y2 = second.y;
      }
    }
    sample.count = count;
    sample.pressed = true;
    lastX_ = sample.x;
    lastY_ = sample.y;
    previousPressed_ = true;
    return sample;
  }

  bool touchEnabled() const { return touch_ != nullptr; }
  bool touchActive() const { return touchActive_; }
  bool touchCancelled() const { return touchCancelled_; }
  BatteryState battery() const {
    int millivolts = 0;
    int percent = -1;
    pixovue_battery_estimate_read(&millivolts, &percent);
    const int usbMillivolts = bsp_usb_voltage_read();
    const bool externalPower = usbMillivolts > 4000;  // Same threshold as the D1001 BSP.
    // The BSP's static voltage begins at zero before the first task sample.
    // Report unknown until a plausible cell voltage is available.
    return {millivolts >= 2500 && millivolts <= 5000 && percent >= 0 && percent <= 100 ? percent : -1,
            externalPower && bsp_battery_charge_status_read(), millivolts, usbMillivolts, externalPower};
  }
  bool setBrightness(int value) {
    const int percent = (std::clamp(value, 0, 255) * 100 + 127) / 255;
    return bsp_display_brightness_set(percent) == ESP_OK;
  }

  // Override the generic Arduino P4 variant with the D1001 BSP pins. The
  // Hosted constructor already uses these same sdkconfig values.
  void beginWireless() {
    WiFi.setPins(BSP_WIFI_SDIO_CLK, BSP_WIFI_SDIO_CMD, BSP_WIFI_SDIO_D0, BSP_WIFI_SDIO_D1, BSP_WIFI_SDIO_D2,
                 BSP_WIFI_SDIO_D3, BSP_WIFI_CHIP_PU);
    // Miruba stores its own network configuration. Avoid the C6's saved
    // station configuration and use RAM storage for this session.
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    if (WiFi.STA.begin(false)) {
      esp_wifi_disconnect();
      WiFi.disconnect(false, true);
    }
  }

  bool beginKeyboard() { return false; }
  KeyboardStatus keyboardStatus() const { return {}; }
  bool nextKey(KeyEvent&) { return false; }

 private:
  UsbProvisioningConsole serial_;
  lgfx::LGFX_Sprite sprite_;
  esp_lcd_panel_handle_t panel_ = nullptr;
  esp_lcd_touch_handle_t touch_ = nullptr;
  pixovue::DisplayOrientation orientation_ = pixovue::DisplayOrientation::Landscape0;
  d1001::OrientationImu orientationImu_;
  uint32_t orientationGeneration_ = 0;
  uint32_t orientationFrameGeneration_ = 0;
  bool fullRedrawPending_ = false;
  bool waitForTouchRelease_ = false;
  bool touchActive_ = false;
  bool touchCancelled_ = false;
  bool previousPressed_ = false;
  int lastX_ = -1;
  int lastY_ = -1;
  bool dirty_ = true;
  uint8_t* partial_ = nullptr;
  size_t partialCapacity_ = 0;
  uint32_t transferMicros_ = 0;
  size_t transferBytes_ = 0;
  bool lastUpdateOk_ = false;
  bool completionAmbiguous_ = false;
  SemaphoreHandle_t transferDone_ = nullptr;
  d1001::LcdTransferState transferState_;
  std::atomic<uint32_t> callbackCount_{0};
  std::atomic<uint32_t> callbackAtUs_{0};
  uint32_t consumedCallbackCount_ = 0;

  static constexpr uint32_t kTransferTimeoutMs = 1000;
  static constexpr uint32_t kTransferTimeoutUs = kTransferTimeoutMs * 1000;
  static_assert(std::atomic<uint32_t>::is_always_lock_free, "LCD ISR counters must be lock-free");

  constexpr pixovue::DisplayTransform transform() const { return pixovue::DisplayTransform(orientation_); }

  static constexpr uint8_t spriteRotation(pixovue::DisplayOrientation orientation) {
    return pixovue::d1001SpriteRotation(orientation);
  }

  void cancelTouch() {
    touchCancelled_ = previousPressed_;
    waitForTouchRelease_ |= previousPressed_ || touchActive_;
    previousPressed_ = false;
  }

  bool ensurePartialCapacity(size_t bytes) {
    if (bytes <= partialCapacity_ && partial_) return true;
    if (transferState_.inFlight()) return false;
    auto* replacement = static_cast<uint8_t*>(
        heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!replacement) return false;
    if (partial_) heap_caps_free(partial_);
    partial_ = replacement;
    partialCapacity_ = bytes;
    return true;
  }

  void consumeTransferCompletion() {
    const uint32_t count = callbackCount_.load(std::memory_order_acquire);
    if (count == consumedCallbackCount_) return;
    const uint32_t arrived = count - consumedCallbackCount_;
    // Only one accepted generation may be active. A completion received while
    // idle is stale and never changes ownership of a future buffer.
    if (transferState_.inFlight()) {
      if (arrived != 1) {
        // The callback API has no transfer cookie. More than one callback for
        // a single outstanding submit is ambiguous, so retain buffer ownership.
        transferState_.noteStaleCallbacks(arrived);
        completionAmbiguous_ = true;
        consumedCallbackCount_ = count;
        return;
      }
      const auto completedAt = callbackAtUs_.load(std::memory_order_relaxed);
      const auto generation = transferState_.activeGeneration();
      transferState_.complete(generation, completedAt);
      if (generation == orientationFrameGeneration_) {
        fullRedrawPending_ = false;
        orientationFrameGeneration_ = 0;
      }
      transferMicros_ = transferState_.elapsedUs();
      transferBytes_ = transferState_.completedBytes();
      lastUpdateOk_ = true;
    } else {
      transferState_.noteStaleCallbacks(arrived);
    }
    consumedCallbackCount_ = count;
  }

  static bool IRAM_ATTR transferComplete(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void* context) {
    auto* self = static_cast<DevicePlatform*>(context);
    self->callbackAtUs_.store(static_cast<uint32_t>(esp_timer_get_time()), std::memory_order_relaxed);
    self->callbackCount_.fetch_add(1, std::memory_order_release);
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(self->transferDone_, &wake);
    return wake == pdTRUE;
  }
};

}  // namespace miruba
