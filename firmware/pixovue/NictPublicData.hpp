#pragma once

#include <cstddef>
#include <cstdint>

namespace pixovue::spacealert {

inline constexpr size_t kNictMaxSources = 5;
inline constexpr size_t kNictMaxStations = 4;
inline constexpr size_t kNictMaxRadiation = 2;
inline constexpr size_t kNictMaxReports = 2;
inline constexpr size_t kNictMaxPoints = 12;

struct NictSource {
  char id[40]{};
  char state[28]{};
};

struct NictPoint {
  int64_t epoch = 0;
  float value = 0;
  bool hasValue = false;
};

struct NictStation {
  char station[8]{};
  char quality[20]{};
  int64_t observedAt = 0;
  float foF2MHz = 0;
  bool hasFoF2 = false;
  NictPoint points[kNictMaxPoints]{};
  uint8_t pointCount = 0;
};

struct NictRadiation {
  char particle[12]{};
  char channel[36]{};
  char unit[20]{};
  char quality[24]{};
  int64_t observedAt = 0;
  double value = 0;
};

struct NictReport {
  char label[80]{};
  char category[20]{};
  int64_t issuedAt = 0;
  int64_t receivedAt = 0;
};

struct NictPublicSnapshot {
  bool valid = false;
  bool synthetic = false;
  NictSource sources[kNictMaxSources]{};
  NictStation stations[kNictMaxStations]{};
  NictRadiation radiation[kNictMaxRadiation]{};
  NictReport reports[kNictMaxReports]{};
  uint8_t sourceCount = 0;
  uint8_t stationCount = 0;
  uint8_t radiationCount = 0;
  uint8_t reportCount = 0;
};

}  // namespace pixovue::spacealert
