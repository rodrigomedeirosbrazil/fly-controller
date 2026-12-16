// src/BatteryMonitor/BatteryRecalibrationLogic.h
// Pure decision of WHEN the coulomb count is recalibrated from the pack voltage.
// No Arduino or config includes; callers pass the time in, and time comparisons
// use unsigned subtraction so millis() rollover is safe.
//
// Rest is defined by "motor stopped", not by a current threshold: the Tmotor
// reports a residual current at idle, so any fixed threshold would have to be
// guessed per board and could keep the recalibration from ever firing.
//
// "Quiet" means the motor is not running and the voltage is valid, continuously.
// Any tick that is not quiet restarts the quiet clock.
//  - Boot fires once per power-on, when the voltage has been stable for
//    BATTERY_BOOT_SETTLE_MS: the min/max since the stable reference stay within
//    BATTERY_BOOT_STABLE_BAND_MV, otherwise the reference restarts at that tick
//    with that voltage (a pack still ramping or sagging does not calibrate).
//    It also fires when quiet has lasted BATTERY_BOOT_MAX_WAIT_MS (timed from
//    the start of quiet), so a noisy ADC cannot delay it forever. The band
//    applies to Boot only. Boot consumes the stop event it happened in: no
//    Rest until the motor has run.
//  - LongRest fires at every multiple of BATTERY_LONG_REST_SETTLE_MS of
//    continued quiet (5, 10, 15 min...), independent of restDone_ and of Boot.
//    Any non-quiet tick restarts the schedule.
//  - Rest fires once per stop event when quiet lasts BATTERY_REST_SETTLE_MS, and
//    re-arms only after a tick with the motor running (an invalid-voltage gap
//    restarts the clock but does not re-arm).
#pragma once

#include <stdint.h>

enum class BatteryRecalibration : uint8_t { None = 0, Boot = 1, Rest = 2, LongRest = 3 };

struct BatteryRecalibrationInput {
    uint32_t nowMs;
    bool     motorRunning;   // isMotorRunning()
    bool     voltageValid;   // Telemetry::isBatteryVoltageValid()
    uint32_t voltageMv;      // pack voltage, used by the Boot stability band
};

static const uint32_t BATTERY_BOOT_SETTLE_MS = 2000;   // quiet time before the boot calibration
static const uint32_t BATTERY_REST_SETTLE_MS = 30000;  // quiet time before a rest recalibration
static const uint32_t BATTERY_BOOT_STABLE_BAND_MV = 300;     // max voltage spread counted as stable at boot
static const uint32_t BATTERY_BOOT_MAX_WAIT_MS = 10000;      // boot fires anyway after this much quiet
static const uint32_t BATTERY_LONG_REST_SETTLE_MS = 300000;  // quiet period of the repeating long-rest event

class BatteryRecalibrationLogic {
public:
    BatteryRecalibration tick(const BatteryRecalibrationInput& in) {
        if (in.motorRunning) {
            restDone_ = false;
        }
        if (in.motorRunning || !in.voltageValid) {
            quiet_ = false;
            return BatteryRecalibration::None;
        }
        if (!quiet_) {
            quiet_ = true;
            quietSinceMs_ = in.nowMs;
            stableSinceMs_ = in.nowMs;
            minMv_ = maxMv_ = in.voltageMv;
            longRestCount_ = 0;
        }
        const uint32_t quietFor = in.nowMs - quietSinceMs_;
        const uint32_t longRests = quietFor / BATTERY_LONG_REST_SETTLE_MS;
        if (longRests > longRestCount_) {
            longRestCount_ = longRests;
            if (bootPending_) {
                bootPending_ = false;
                restDone_ = true;
            }
            return BatteryRecalibration::LongRest;
        }
        if (bootPending_) {
            if (in.voltageMv < minMv_) minMv_ = in.voltageMv;
            if (in.voltageMv > maxMv_) maxMv_ = in.voltageMv;
            if ((maxMv_ - minMv_) > BATTERY_BOOT_STABLE_BAND_MV) {
                stableSinceMs_ = in.nowMs;
                minMv_ = maxMv_ = in.voltageMv;
            }
            if (in.nowMs - stableSinceMs_ >= BATTERY_BOOT_SETTLE_MS ||
                quietFor >= BATTERY_BOOT_MAX_WAIT_MS) {
                bootPending_ = false;
                restDone_ = true;
                return BatteryRecalibration::Boot;
            }
            return BatteryRecalibration::None;
        }
        if (!restDone_ && quietFor >= BATTERY_REST_SETTLE_MS) {
            restDone_ = true;
            return BatteryRecalibration::Rest;
        }
        return BatteryRecalibration::None;
    }

    bool bootPending() const { return bootPending_; }

    // Back to the power-on state: the boot calibration is pending again.
    void reset() { *this = BatteryRecalibrationLogic(); }

private:
    bool     bootPending_ = true;
    bool     restDone_ = false;
    bool     quiet_ = false;
    uint32_t quietSinceMs_ = 0;
    uint32_t stableSinceMs_ = 0;
    uint32_t minMv_ = 0;
    uint32_t maxMv_ = 0;
    uint32_t longRestCount_ = 0;
};
