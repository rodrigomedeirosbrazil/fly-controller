// src/BatteryMonitor/LongRestCorrection.h
// Pure rule for the upward correction after a long rest. The count is
// normally only ever nudged downward from the resting voltage, because the
// voltage recovers after a flight and would read higher than the true charge.
// After a long rest (BatteryRecalibration::LongRest) a count far below the
// voltage-based estimate is a wrong count, not a recovery: when the gap is at
// least BATTERY_UPWARD_CORRECTION_GAP_PCT of the usable capacity, the count may
// be raised to the voltage-based value. No Arduino includes.
#pragma once

#include <stdint.h>

// Gap, in points of usable capacity, from which a long rest corrects upward.
static const uint8_t BATTERY_UPWARD_CORRECTION_GAP_PCT = 20;

inline bool longRestShouldCorrectUp(uint32_t countMah, uint32_t voltageMah, uint32_t usableCapacityMah) {
    if (usableCapacityMah == 0 || voltageMah <= countMah) {
        return false;
    }
    const uint64_t gap = (uint64_t)(voltageMah - countMah);
    const uint64_t threshold = (uint64_t)usableCapacityMah * BATTERY_UPWARD_CORRECTION_GAP_PCT / 100U;
    return gap >= threshold;
}
