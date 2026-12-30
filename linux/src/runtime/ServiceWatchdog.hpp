#pragma once

class QObject;

namespace pixovue::linuxapp {

// Call once after the process is ready. Missed ticks indicate a stuck main loop.
void announceServiceReady(QObject* lifetime);

} // namespace pixovue::linuxapp
