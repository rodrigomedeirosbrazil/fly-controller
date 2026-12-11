#pragma once

#include <stdint.h>

// Thermal limiter that holds a temperature just under its configured maximum.
//
// The linear motor/ESC curves settle wherever heating equals cooling, which
// lands in the middle of the band, 10-20 C under the maximum, and the right
// "reduction start" differs per motor. This controller instead aims at
// (maximum - THERMAL_HOLD_MARGIN_MC) with a PI loop on a *predicted*
// temperature (reading + horizon * rise rate), so a fast takeoff ramp is cut
// early and a slow one is not. Gains are symmetric: asymmetric ones (cut hard,
// recover softly) drifted the ceiling to 0 % with integer, noisy readings in
// simulation.
//
// States: inactive (ceiling 100 %, the normal state) and active (PI plus a
// backstop at the maximum and slew limits: THERMAL_HOLD_DOWN_PCT_PER_S down,
// or THERMAL_HOLD_FAR_DOWN_PCT_PER_S while the reading is more than
// THERMAL_HOLD_FAR_GAP_MC under the maximum, THERMAL_HOLD_UP_PCT_PER_S up,
// scaled by real elapsed time). A predictive activation needs the prediction
// THERMAL_HOLD_ACTIVATION_HYST_MC past the target. On activation
// the ceiling is seeded just above the pilot's reference level so the first
// step bites immediately. It releases to inactive once it has not restricted
// the pilot for THERMAL_HOLD_RELEASE_HOLD_MS (10 s) in a row. A sensor that
// is not trusted never cuts: an active ceiling climbs back at the up rate and
// the rate history is cleared.
//
// Pure logic, no Arduino dependencies: host-tested in
// test/ThermalHoldControllerTest.cpp. Design: see the "Thermal hold at max"
// notes in CLAUDE.md. Constants are the spec starting values, tuned in flight.

constexpr uint32_t THERMAL_HOLD_HORIZON_MS = 30000;
// 12 s rather than 8 s: with integer readings an 8 s slope swung the
// prediction +-6 C and re-activated the ceiling every few seconds (T-Motor
// flight 2026-12-11).
constexpr uint32_t THERMAL_HOLD_RATE_WINDOW_MS = 12000;
// Minimum history span for a rate: the window minus one 500 ms update.
constexpr uint32_t THERMAL_HOLD_RATE_MIN_SPAN_MS = THERMAL_HOLD_RATE_WINDOW_MS - 500;
constexpr int32_t THERMAL_HOLD_MARGIN_MC = 4000;
constexpr float THERMAL_HOLD_KP_PCT_PER_C = 0.5f;
constexpr float THERMAL_HOLD_KI_PCT_PER_S_PER_C = 0.1f;
constexpr uint32_t THERMAL_HOLD_DOWN_PCT_PER_S = 10;
// Down rate while the reading is still far from the maximum, where the cut
// comes from the prediction alone. T-Motor flight 2026-12-11: a 3 C/s takeoff
// rise at 67 C predicted 157-174 C, the ceiling fell at 10 %/s to 32 % with
// the pilot at 56 % (5.6 -> 1.5 kW), and the motor peaked at 131 C (max 140).
// Within the gap, and at the maximum, the cut keeps 10 %/s. The gap is 40 C,
// not 30: with the 12 s rate window, 30 let the synthetic T-Motor plant
// (100 % from cold, 3 s current lag) peak 1 C over its maximum; 40 keeps the
// old peaks and changes nothing in the 2026-12 flight replays.
constexpr uint32_t THERMAL_HOLD_FAR_DOWN_PCT_PER_S = 3;
constexpr int32_t THERMAL_HOLD_FAR_GAP_MC = 40000;
// A predictive activation needs predicted > target + this, so prediction
// noise around the target does not re-activate the ceiling right after a
// release. The backstop at the maximum is unaffected.
constexpr int32_t THERMAL_HOLD_ACTIVATION_HYST_MC = 3000;
constexpr uint32_t THERMAL_HOLD_UP_PCT_PER_S = 2;
constexpr uint32_t THERMAL_HOLD_HEADROOM_PCT = 3;
constexpr uint32_t THERMAL_HOLD_MIN_ACTIVATION_REF_PCT = 20;
constexpr uint32_t THERMAL_HOLD_MAX_DT_MS = 1000;
constexpr uint8_t THERMAL_HOLD_HISTORY_SIZE = 32;
// How long the release condition must hold, continuously, before the ceiling
// goes back to 100 %. Without it a pilot flying just under the ceiling saw the
// reported ceiling flicker 100 <-> ~65 every few seconds (flight 2026-12-06):
// harmless to the motor, but noisy in the log and the app.
constexpr uint32_t THERMAL_HOLD_RELEASE_HOLD_MS = 10000;

struct ThermalHoldInput {
    uint32_t nowMs;
    int32_t tempMc;        // reading, milli-C
    bool protecting;       // false = sensor not trusted for limiting
    int32_t maxMc;         // configured maximum, milli-C
    uint8_t referencePct;  // pilot's level 0..100 (demand limited by other ceilings)
};

class ThermalHoldController {
public:
    // Returns the applied ceiling, 0-100.
    uint8_t update(const ThermalHoldInput& in) {
        uint32_t dtMs = 0;
        if (clockSeeded_) {
            dtMs = in.nowMs - lastMs_;  // unsigned: safe across millis() rollover
            if (dtMs > THERMAL_HOLD_MAX_DT_MS) dtMs = THERMAL_HOLD_MAX_DT_MS;
        }
        clockSeeded_ = true;
        lastMs_ = in.nowMs;
        const float dt = dtMs / 1000.0f;

        if (!in.protecting) {
            count_ = 0;
            if (!active_) return 100;
            const float step = THERMAL_HOLD_UP_PCT_PER_S * dt;
            applied_ = clampPct(applied_ + step);
            integrator_ = clampPct(integrator_ + step);
            if (applied_ >= 100.0f) {
                active_ = false;
                return 100;
            }
            return round(applied_);
        }

        addSample(in.nowMs, in.tempMc);
        const float rate = riseRate();
        const float tempC = in.tempMc / 1000.0f;
        const float targetC = (in.maxMc - THERMAL_HOLD_MARGIN_MC) / 1000.0f;
        const float predictedC = tempC + (THERMAL_HOLD_HORIZON_MS / 1000.0f) * rate;
        const float e = targetC - predictedC;
        const bool atMax = in.tempMc >= in.maxMc;

        float cap = static_cast<float>(in.referencePct) + THERMAL_HOLD_HEADROOM_PCT;
        if (cap > 100.0f) cap = 100.0f;

        if (!active_) {
            const bool predictive = e < -(THERMAL_HOLD_ACTIVATION_HYST_MC / 1000.0f)
                && in.referencePct >= THERMAL_HOLD_MIN_ACTIVATION_REF_PCT;
            if (!atMax && !predictive) return 100;
            active_ = true;
            releaseMs_ = 0;
            integrator_ = cap;
            applied_ = cap;
        }

        float u = integrator_ + THERMAL_HOLD_KP_PCT_PER_C * e;
        const bool pushingIntoSaturation = (u >= 100.0f && e > 0.0f) || (u <= 0.0f && e < 0.0f);
        if (!pushingIntoSaturation) integrator_ += THERMAL_HOLD_KI_PCT_PER_S_PER_C * e * dt;
        integrator_ = clampPct(integrator_);
        u = clampPct(integrator_ + THERMAL_HOLD_KP_PCT_PER_C * e);

        const bool far = in.tempMc < in.maxMc - THERMAL_HOLD_FAR_GAP_MC;
        const float down = (far ? THERMAL_HOLD_FAR_DOWN_PCT_PER_S : THERMAL_HOLD_DOWN_PCT_PER_S) * dt;
        const float up = THERMAL_HOLD_UP_PCT_PER_S * dt;
        if (atMax && u > applied_ - down) u = applied_ - down;
        if (u < applied_ - down) u = applied_ - down;
        if (u > applied_ + up) u = applied_ + up;
        applied_ = clampPct(u);

        // Release once the ceiling no longer restricts the pilot and the loop
        // no longer wants to cut, held for THERMAL_HOLD_RELEASE_HOLD_MS; while
        // held it keeps running (and reporting) the PI. At 100 % there is
        // nothing left to hold.
        if (e > 0.0f && applied_ >= cap && applied_ >= integrator_) {
            releaseMs_ += dtMs;
            if (applied_ >= 100.0f || releaseMs_ >= THERMAL_HOLD_RELEASE_HOLD_MS) {
                active_ = false;
                return 100;
            }
        } else {
            releaseMs_ = 0;
        }
        return round(applied_);
    }

    void reset() {
        active_ = false;
        releaseMs_ = 0;
        applied_ = 100.0f;
        integrator_ = 100.0f;
        count_ = 0;
        clockSeeded_ = false;
        lastMs_ = 0;
    }

    bool isActive() const { return active_; }

private:
    static float clampPct(float v) {
        if (v < 0.0f) return 0.0f;
        if (v > 100.0f) return 100.0f;
        return v;
    }

    static uint8_t round(float v) { return static_cast<uint8_t>(clampPct(v) + 0.5f); }

    void addSample(uint32_t nowMs, int32_t tempMc) {
        // Drop samples older than the window (they are oldest-first).
        uint8_t drop = 0;
        while (drop < count_ && (nowMs - timesMs_[drop]) > THERMAL_HOLD_RATE_WINDOW_MS) drop++;
        if (count_ == THERMAL_HOLD_HISTORY_SIZE && drop == 0) drop = 1;
        if (drop > 0) {
            for (uint8_t i = drop; i < count_; i++) {
                timesMs_[i - drop] = timesMs_[i];
                tempsMc_[i - drop] = tempsMc_[i];
            }
            count_ -= drop;
        }
        timesMs_[count_] = nowMs;
        tempsMc_[count_] = tempMc;
        count_++;
    }

    // Least-squares slope in C/s; negative slopes count as 0.
    float riseRate() const {
        if (count_ < 2) return 0.0f;
        const uint32_t spanMs = timesMs_[count_ - 1] - timesMs_[0];
        if (spanMs < THERMAL_HOLD_RATE_MIN_SPAN_MS) return 0.0f;
        float sumX = 0.0f, sumY = 0.0f, sumXY = 0.0f, sumXX = 0.0f;
        for (uint8_t i = 0; i < count_; i++) {
            const float x = (timesMs_[i] - timesMs_[0]) / 1000.0f;
            const float y = (tempsMc_[i] - tempsMc_[0]) / 1000.0f;
            sumX += x;
            sumY += y;
            sumXY += x * y;
            sumXX += x * x;
        }
        const float n = static_cast<float>(count_);
        const float denom = n * sumXX - sumX * sumX;
        if (denom <= 0.0f) return 0.0f;
        const float slope = (n * sumXY - sumX * sumY) / denom;
        return slope > 0.0f ? slope : 0.0f;
    }

    bool active_ = false;
    float applied_ = 100.0f;
    float integrator_ = 100.0f;
    uint32_t releaseMs_ = 0;  // time the release condition has held
    bool clockSeeded_ = false;
    uint32_t lastMs_ = 0;
    uint8_t count_ = 0;
    uint32_t timesMs_[THERMAL_HOLD_HISTORY_SIZE] = {};
    int32_t tempsMc_[THERMAL_HOLD_HISTORY_SIZE] = {};
};
