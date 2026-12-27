#pragma once
#include <cstddef>
#include <cstring>

// Only the synthetic gzip of <Report/> is stubbed. The inflater and CRC are real.
inline bool corrupt_report_crc = false;
inline int mbedtls_base64_decode(unsigned char* dest, size_t capacity, size_t* size,
                                 const unsigned char* input, size_t n) {
  constexpr char encoded[] = "H4sIAAAAAAAA/7MJSi3ILyrRtwMAkdBysQkAAAA=";
  constexpr unsigned char report[] = {31,139,8,0,0,0,0,0,0,255,179,9,74,45,200,47,
                                      42,209,183,3,0,145,208,114,177,9,0,0,0};
  if (n != sizeof(encoded)-1 || std::memcmp(input, encoded, n) || capacity < sizeof(report)) return -1;
  std::memcpy(dest, report, sizeof(report));
  if (corrupt_report_crc) dest[21] ^= 1;
  *size = sizeof(report);
  return 0;
}
