#pragma once
#include <stdint.h>

// Pure "report this limit while it clips" timing -- no Arduino deps, host-testable.

constexpr uint32_t LIMIT_REPORT_HOLD_MS = 10000;

class LimitReportHold {
public:
    // True while `clipping`, and for holdMs after it last was true.
    bool update(bool clipping, uint32_t nowMs, uint32_t holdMs) {
        if (clipping) {
            lastClipMs_ = nowMs;
            holding_ = true;
        } else if (holding_ && (uint32_t)(nowMs - lastClipMs_) >= holdMs) {
            // Cleared here so the hold cannot come back when millis() wraps around.
            holding_ = false;
        }
        return holding_;
    }

    void reset() { holding_ = false; }

private:
    uint32_t lastClipMs_ = 0;
    bool holding_ = false;
};
