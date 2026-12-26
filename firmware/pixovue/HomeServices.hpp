#pragma once

#include "HomeServicesData.hpp"

namespace pixovue::home_services {
inline bool attention(MyInfraState state) {
  return state==MyInfraState::Degraded || state==MyInfraState::Outage;
}
} // namespace pixovue::home_services
