#pragma once

#include <QtGlobal>
#include <algorithm>

namespace pixovue::linuxapp {

// All deadlines use the Core's monotonic clock. A provider's fetchedAt can
// predate this request by hours, so it cannot guard against rapid re-entry.
struct SceneSchedule {
    qint64 due = 0;
    int failures = 0;
    int quickRetries = 0;
    qint64 replacementDue = 0;
    bool rateLimited = false;

    void started(qint64 tick, qint64 minimum)
    {
        due = std::max(due, tick + minimum);
        replacementDue = 0;
    }

    void completed(qint64 tick, qint64 delay, bool replaceable)
    {
        failures = 0;
        rateLimited = false;
        due = tick + delay;
        replacementDue = replaceable ? tick + 60'000 : 0;
    }

    void modelDiscarded()
    {
        if (!failures && replacementDue)
            due = std::min(due, replacementDue);
        replacementDue = 0;
    }
};

} // namespace pixovue::linuxapp
