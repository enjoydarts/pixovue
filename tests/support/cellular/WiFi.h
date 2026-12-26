#pragma once

namespace cellular_test {
inline bool wifiConnected = false;
}
inline constexpr int WL_CONNECTED = 3;
inline struct {
  int status() const { return cellular_test::wifiConnected ? WL_CONNECTED : 0; }
} WiFi;
