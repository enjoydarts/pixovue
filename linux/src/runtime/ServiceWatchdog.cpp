#include "ServiceWatchdog.hpp"

#include <QTimer>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <systemd/sd-daemon.h>

namespace pixovue::linuxapp {

void announceServiceReady(QObject* lifetime)
{
    std::uint64_t periodUs = 0;
    const int enabled = sd_watchdog_enabled(0, &periodUs);
    if (enabled > 0) {
        auto* timer = new QTimer(lifetime);
        const auto tickMs = std::clamp<std::uint64_t>(periodUs / 2000, 1, std::numeric_limits<int>::max());
        QObject::connect(timer, &QTimer::timeout, timer, [] { sd_notify(0, "WATCHDOG=1"); });
        timer->start(static_cast<int>(tickMs));
    }
    sd_notify(0, "READY=1");
}

} // namespace pixovue::linuxapp
