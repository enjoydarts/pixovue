#pragma once

#include "D1001OrientationInput.hpp"
#include "bsp_lsm6ds3.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// The pinned Seeed BSP owns this device handle after bsp_power_init().
extern "C" lsm6ds3_handle_t lsm6ds3;

namespace miruba::d1001 {

class OrientationImu {
 public:
  void setMonitoring(bool enabled) {
    portENTER_CRITICAL(&mutex_);
    const bool changed = enabled_ != enabled;
    if (changed) {
      enabled_ = enabled;
      ++generation_;
      latest_ = {};
    }
    portEXIT_CRITICAL(&mutex_);
    if (task_) {
      if (changed) xTaskNotifyGive(task_);
      return;
    }
    if (!enabled || (!changed && nowMs() - lastStartAttempt_ < kRetryMs)) return;
    lastStartAttempt_ = nowMs();
    if (xTaskCreate(run, "pixovue-imu", 3072, this, tskIDLE_PRIORITY + 1, &task_) != pdPASS) {
      ESP_LOGW("pixovue-imu", "Unable to start orientation sampling");
    }
  }

  pixovue::OrientationSample latest() const {
    portENTER_CRITICAL(&mutex_);
    auto result = latest_;
    portEXIT_CRITICAL(&mutex_);
    if (result.available && nowMs() - result.atMs > pixovue::OrientationFilter::kSampleGapMs)
      result.available = false;
    return result;
  }

 private:
  static constexpr int kTransferTimeoutMs = 20;
  static constexpr uint32_t kSamplePeriodMs = 40;
  static constexpr uint32_t kRetryMs = 2000;

  mutable portMUX_TYPE mutex_ = portMUX_INITIALIZER_UNLOCKED;
  bool enabled_ = false;
  uint32_t generation_ = 0;
  uint32_t lastStartAttempt_ = 0;
  pixovue::OrientationSample latest_{};
  TaskHandle_t task_ = nullptr;

  static uint32_t nowMs() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

  static bool read(uint8_t reg, uint8_t* data, size_t length) {
    const auto device = lsm6ds3.i2c_handle;
    // One repeated-start transaction holds the IDF master's bus semaphore
    // around both the register selection and its read. No UI lock is held.
    return device && i2c_master_transmit_receive(device, &reg, 1, data, length, kTransferTimeoutMs) == ESP_OK;
  }

  static bool checkDevice() {
    uint8_t id = 0, ctrl1 = 0, ctrl3 = 0;
    if (!read(LSM6DS3TR_C_WHO_AM_I, &id, 1) || id != LSM6DS3TR_C_ID ||
        !read(LSM6DS3TR_C_CTRL1_XL, &ctrl1, 1) || !read(LSM6DS3TR_C_CTRL3_C, &ctrl3, 1))
      return false;
    // The BSP sets 104 Hz, ±2 g and BDU, with default auto-increment and
    // little-endian output. Validate the prerequisites for a burst read.
    // Keep the BSP configuration for its temperature and other IMU consumers.
    constexpr uint8_t kOutputRate = 0xf0, kFullScale = 0x0c;
    constexpr uint8_t kDataFormat = 0x46, kBduAndAutoIncrement = 0x44;
    return (ctrl1 & kOutputRate) != 0 && (ctrl1 & kFullScale) == 0 &&
           (ctrl3 & kDataFormat) == kBduAndAutoIncrement;
  }

  void publish(uint32_t generation, pixovue::OrientationSample sample) {
    portENTER_CRITICAL(&mutex_);
    if (generation == generation_) latest_ = sample;
    portEXIT_CRITICAL(&mutex_);
  }

  static void run(void* argument) { static_cast<OrientationImu*>(argument)->sampleLoop(); }

  void sampleLoop() {
    uint32_t activeGeneration = 0;
    uint32_t lastReadingAt = 0;
    bool verified = false;
    for (;;) {
      portENTER_CRITICAL(&mutex_);
      const auto enabled = enabled_;
      const auto generation = generation_;
      portEXIT_CRITICAL(&mutex_);
      if (!enabled) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        continue;
      }
      if (generation != activeGeneration) {
        verified = false;
        activeGeneration = generation;
      }
      if (!verified) {
        verified = checkDevice();
        lastReadingAt = nowMs();
      }

      uint8_t status = 0;
      uint8_t bytes[6];
      if (verified && read(LSM6DS3TR_C_STATUS_REG, &status, 1)) {
        constexpr uint8_t kAccelDataReady = 1;
        if (status & kAccelDataReady) {
          verified = read(LSM6DS3TR_C_OUTX_L_XL, bytes, sizeof(bytes));
          if (verified) {
            lastReadingAt = nowMs();
            publish(generation, {decodeD1001Acceleration(bytes), lastReadingAt, true});
          }
        } else if (nowMs() - lastReadingAt > pixovue::OrientationFilter::kSampleGapMs) {
          verified = false;
        }
      } else {
        verified = false;
      }

      if (!verified) publish(generation, {});
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(verified ? kSamplePeriodMs : kRetryMs));
    }
  }
};

}  // namespace miruba::d1001
