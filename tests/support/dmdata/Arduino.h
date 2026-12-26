#pragma once
#include <cstdlib>
#include <cstdint>
#define ESP_OK 0
#define pdMS_TO_TICKS(value) (value)


#if PIXOVUE_CELLULAR
using portMUX_TYPE = int;
#define portMUX_INITIALIZER_UNLOCKED 0
inline void portENTER_CRITICAL(portMUX_TYPE*) {}
inline void portEXIT_CRITICAL(portMUX_TYPE*) {}
#endif
