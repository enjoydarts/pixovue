#include <Arduino.h>
#include "PixovueApp.hpp"
extern "C" {
#include "esp_hosted_transport_config.h"
}

SET_LOOP_TASK_STACK_SIZE(16 * 1024)
static pixovue::App app;

// Arduino's default weak hook confirms a pending OTA image during startup.
// Keep the image pending until Pixovue has completed its own local health check.
extern "C" bool verifyRollbackLater() { return true; }

void setup() { app.begin(); }

void loop() {
  app.tick(millis());
  app.markLoopDelay();
  delay(12);
}


// Arduino 3.2.1 requests SDIO configuration after Hosted 2.7.1 has already
// initialized from sdkconfig. Accept precisely the existing configuration,
// and retain the upstream error for any actual change.
extern "C" esp_hosted_transport_err_t __real_esp_hosted_sdio_set_config(esp_hosted_sdio_config* requested);

extern "C" esp_hosted_transport_err_t __wrap_esp_hosted_sdio_set_config(esp_hosted_sdio_config* requested) {
  esp_hosted_sdio_config* active = nullptr;
  if (requested && esp_hosted_transport_is_config_valid() &&
      esp_hosted_sdio_get_config(&active) == ESP_TRANSPORT_OK && active) {
    const bool samePins =
        active->pin_clk.pin == requested->pin_clk.pin && active->pin_cmd.pin == requested->pin_cmd.pin &&
        active->pin_d0.pin == requested->pin_d0.pin && active->pin_d1.pin == requested->pin_d1.pin &&
        active->pin_d2.pin == requested->pin_d2.pin && active->pin_d3.pin == requested->pin_d3.pin &&
        active->pin_reset.pin == requested->pin_reset.pin;
    const bool sameSettings =
        active->clock_freq_khz == requested->clock_freq_khz && active->bus_width == requested->bus_width &&
        active->slot == requested->slot && active->rx_mode == requested->rx_mode &&
        active->block_mode == requested->block_mode && active->iomux_enable == requested->iomux_enable &&
        active->tx_queue_size == requested->tx_queue_size && active->rx_queue_size == requested->rx_queue_size;
    if (samePins && sameSettings) return ESP_TRANSPORT_OK;
  }
  return __real_esp_hosted_sdio_set_config(requested);
}
