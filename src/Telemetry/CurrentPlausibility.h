#pragma once

#include <stdint.h>

// Plausibility guard for the battery current that feeds the coulomb count.
//
// 1000 A is far above any real draw of these builds, while the garbage a bad
// BMS frame or an unsigned wrap produces is around 10^6 A and up. A full
// second at 1000 A is only 0.28 Ah, so a value that slips under the limit
// cannot zero the count, whereas one that is accepted above it can.
//
// The limit is inclusive: exactly 1000 A is plausible.
static const uint32_t BATTERY_CURRENT_PLAUSIBLE_MAX_MA = 1000000;

// Magnitude of a signed current in mA, computed in 64 bits so INT32_MIN does
// not overflow. Returns false (and *outMa = 0) when it exceeds the limit.
static inline bool currentMagnitudeMa(int64_t signedMa, uint32_t* outMa) {
    const int64_t mag = signedMa < 0 ? -signedMa : signedMa;
    if (mag > (int64_t)BATTERY_CURRENT_PLAUSIBLE_MAX_MA) {
        *outMa = 0;
        return false;
    }
    *outMa = (uint32_t)mag;
    return true;
}

struct BatteryCurrentSelection {
    uint32_t ma;
    bool     implausible;
};

// Picks the current the battery monitor should use.
//  - An implausible backend value yields {0, true} and deliberately does NOT
//    fall through to the BMS: a corrupt ESC reading says nothing about which
//    source to trust, and silently swapping sources would hide the fault.
//  - A plausible non-zero backend value wins.
//  - Otherwise the BMS magnitude is used when the BMS has data (an
//    implausible BMS value yields {0, true}).
//  - Otherwise {0, false}.
static inline BatteryCurrentSelection selectBatteryCurrentMa(uint32_t backendMa,
                                                             bool bmsHasData,
                                                             int32_t bmsMa) {
    if (backendMa > BATTERY_CURRENT_PLAUSIBLE_MAX_MA) {
        return {0, true};
    }
    if (backendMa != 0) {
        return {backendMa, false};
    }
    if (bmsHasData) {
        uint32_t mag = 0;
        if (!currentMagnitudeMa((int64_t)bmsMa, &mag)) {
            return {0, true};
        }
        return {mag, false};
    }
    return {0, false};
}

// Counts episodes of implausible current (rising edges), cumulative.
class CurrentRejectCounter {
public:
    void observe(bool implausible) {
        if (implausible && !previous_) count_++;
        previous_ = implausible;
    }
    uint32_t count() const { return count_; }

private:
    bool     previous_ = false;
    uint32_t count_    = 0;
};
