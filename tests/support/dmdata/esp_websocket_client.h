#pragma once
#include <Arduino.h>
#include <cstdint>
#include <string>
#if PIXOVUE_CELLULAR
#include <lwip/sockets.h>
#endif

using esp_event_base_t = const char*;
struct Client {
  void* arg = nullptr;
  void (*handler)(void*, esp_event_base_t, int32_t, void*) = nullptr;
  bool connected = false;
#if PIXOVUE_CELLULAR
  std::string interface;
#endif
};
using esp_websocket_client_handle_t = Client*;
struct esp_websocket_client_config_t {
  const char* uri = nullptr;
  const char* subprotocol = nullptr;
  int (*crt_bundle_attach)(void*) = nullptr;
  bool disable_auto_reconnect = false;
  bool enable_close_reconnect = true;
  int ping_interval_sec = 0;
  int pingpong_timeout_sec = 0;
  int buffer_size = 0;
  int task_stack = 0;
  int network_timeout_ms = 0;
#if PIXOVUE_CELLULAR
  const ifreq* if_name = nullptr;
#endif
};
struct esp_websocket_event_data_t {
  int op_code = 1, payload_len = 0, payload_offset = 0, data_len = 0;
  bool fin = true;
  const char* data_ptr = nullptr;
};
inline constexpr int WEBSOCKET_EVENT_ANY = -1;
inline constexpr int WEBSOCKET_EVENT_CONNECTED = 1;
inline constexpr int WEBSOCKET_EVENT_CLOSED = 2;
inline constexpr int WEBSOCKET_EVENT_DISCONNECTED = 3;
inline constexpr int WEBSOCKET_EVENT_ERROR = 4;
inline constexpr int WEBSOCKET_EVENT_DATA = 5;
inline Client* ws_last_client = nullptr;
inline unsigned ws_client_create_count = 0;
inline unsigned ws_send_count = 0;
inline std::string ws_last_sent;
inline int ws_send_override = 2147483647;
inline bool ws_init_fail = false;
inline int ws_stack = 0;
inline bool ws_start_fail = false;
inline esp_websocket_client_handle_t esp_websocket_client_init([[maybe_unused]] esp_websocket_client_config_t* config) {
  if (ws_init_fail) return nullptr;
  ws_stack = config->task_stack;
  ws_last_client = new Client;
#if PIXOVUE_CELLULAR
  if (config->if_name) ws_last_client->interface = config->if_name->ifr_name;
#endif
  ++ws_client_create_count;
  return ws_last_client;
}
inline int esp_websocket_register_events(Client* client, int,
    void (*handler)(void*, esp_event_base_t, int32_t, void*), void* arg) {
  client->handler = handler;
  client->arg = arg;
  return 0;
}
inline int esp_websocket_client_start(Client* client) {
  if (ws_start_fail) return -1;
  client->connected = true;
  return ESP_OK;
}
inline int esp_websocket_client_is_connected(Client* client) { return client->connected; }
inline int esp_websocket_client_close(Client* client, int) { client->connected = false; return ESP_OK; }
inline int esp_websocket_client_stop(Client* client) { client->connected = false; return ESP_OK; }
inline int esp_websocket_client_destroy(Client* client) { delete client; return ESP_OK; }
inline int esp_websocket_client_send_text(Client*, const char* payload, int length, int) {
  ++ws_send_count;
  ws_last_sent.assign(payload, length);
  return ws_send_override == 2147483647 ? length : ws_send_override;
}
