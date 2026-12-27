#ifndef THERMAL_LIMIT_CONTROLLER_H
#define THERMAL_LIMIT_CONTROLLER_H

#include <cmath>
#include <cstdint>

// Always-on temperature ceiling computed in heat, q = (throttle / 100)^5. The ceiling is a
// continuous function of the distance between the reading and the target (maximum minus a
// margin), with the sustainable level learned in flight and an anticipation term driven by
// recent throttle use. The ceiling never goes under a floor that still cools the motor; an
// emergency cutoff (ceiling 0, latched) covers a motor that keeps heating anyway. Pure and
// host-tested. Reference: lim8.py.

constexpr float    THERMAL_LIMIT_EXPONENT           = 5.0f;
constexpr float    THERMAL_LIMIT_BAND_MAX_C         = 40.0f;
constexpr int32_t  THERMAL_LIMIT_MARGIN_MC          = 4000;
constexpr float    THERMAL_LIMIT_START_LEVEL_PCT    = 40.0f;
constexpr float    THERMAL_LIMIT_RAISE_TIME_S       = 20.0f;
constexpr float    THERMAL_LIMIT_LOWER_TIME_S       = 15.0f;
constexpr uint32_t THERMAL_LIMIT_SLOPE_SHORT_MS     = 10000;
constexpr uint32_t THERMAL_LIMIT_SLOPE_LONG_MS      = 30000;
constexpr float    THERMAL_LIMIT_SLOW_HEAT_TAU_S    = 30.0f;
constexpr float    THERMAL_LIMIT_NOT_RISING_C_PER_S = 0.01f;
constexpr float    THERMAL_LIMIT_RISING_C_PER_S     = 0.02f;
constexpr float    THERMAL_LIMIT_UP_PCT_PER_S       = 5.0f;
constexpr float    THERMAL_LIMIT_DOWN_PCT_PER_S     = 10.0f;
// Within this of the target (and over it) the ceiling climbs at the sensor's own rate
// (ThermalLimitParams::upNearTargetPctPerS).
constexpr int32_t  THERMAL_LIMIT_NEAR_TARGET_MC     = 8000;
constexpr float    THERMAL_LIMIT_QS_MAX             = 0.6f;
constexpr uint32_t THERMAL_LIMIT_MAX_DT_MS          = 1000;
constexpr uint8_t  THERMAL_LIMIT_HISTORY_SIZE       = 64;   // 30 s at 500 ms, with slack

// A slope exists only with enough samples spanning nearly the whole window.
constexpr uint8_t  THERMAL_LIMIT_SLOPE_MIN_SAMPLES  = 6;
constexpr uint32_t THERMAL_LIMIT_SLOPE_SPAN_SLACK_MS = 1000;
// The pilot is being limited when the demand is within this of the ceiling.
constexpr float    THERMAL_LIMIT_BINDING_SLACK_PCT  = 1.0f;
// Heat tests of the learning rules.
constexpr float    THERMAL_LIMIT_STEADY_HEAT        = 0.02f;   // |q - h|
constexpr float    THERMAL_LIMIT_STEADY_SLOW_REL    = 0.1f;    // |h - hSlow|, relative to hSlow
constexpr float    THERMAL_LIMIT_STEADY_SLOW_ABS    = 0.003f;
constexpr float    THERMAL_LIMIT_LOWER_HEAT_REL     = 1.2f;    // h against qs before lowering
constexpr float    THERMAL_LIMIT_LOWER_HEAT_ABS     = 0.01f;
// Lowering needs the heat to have been steady for the slow average too, so the rise of an
// external sensor after a throttle reduction (stored heat, not current heat) teaches nothing.
constexpr float    THERMAL_LIMIT_LOWER_SLOW_REL     = 0.2f;
constexpr float    THERMAL_LIMIT_LOWER_SLOW_ABS     = 0.002f;

// Floor: the throttle that makes this fraction of the sustainable heat (63 % of that throttle).
// Under it the motor makes almost no heat and a lower ceiling only removes its airflow.
constexpr float    THERMAL_LIMIT_FLOOR_HEAT_FRACTION = 0.1f;

// Learned anticipation gain: measured only with this much heat above the sustainable level.
constexpr float    THERMAL_LIMIT_GAIN_MIN_EXCESS    = 0.25f;
constexpr float    THERMAL_LIMIT_GAIN_UP_TIME_S     = 1.0f;
constexpr float    THERMAL_LIMIT_GAIN_DOWN_TIME_S   = 3.0f;

// Emergency cutoff by temperature: the reading (projected ahead by the sensor's own filter lag)
// at or over the cutoff temperature, still rising this fast, with the motor powered for this
// long, confirmed for this long. A reading that jumps through the band (shorted sensor wire) or
// rises with the motor stopped (stored heat) never trips.
constexpr uint8_t  THERMAL_LIMIT_POWERED_PCT        = 2;
constexpr uint32_t THERMAL_LIMIT_CUTOFF_POWERED_MS  = 5000;
constexpr float    THERMAL_LIMIT_CUTOFF_RISING_C_PER_S = 0.1f;
constexpr uint32_t THERMAL_LIMIT_CUTOFF_CONFIRM_MS  = 900;
// The limiter holds the floor when the ceiling is within this of it.
constexpr float    THERMAL_LIMIT_FLOOR_HOLD_SLACK_PCT = 0.5f;

struct ThermalLimitParams {
    float    anticipationGainC;   // G: reading rise still to come at full excess heat (the prior when learned)
    float    heatTauS;            // tauH
    bool     learnsGain;          // measure G from the rise rate of the reading during a boost
    float    gainSeconds;         // learned G = this x rise rate per unit of excess heat
    float    gainMinC;
    float    bandFactor;          // band = bandFactor x G, clamped to [bandMinC, THERMAL_LIMIT_BAND_MAX_C]
    float    bandMinC;
    uint32_t rateWindowMs;        // window of the rise rate
    float    cutoffOffsetC;       // cutoff temperature = maximum + this ...
    int32_t  cutoffCapMc;         // ... never over this (under the top of the sensor's valid range)
    float    cutoffRiseC;         // rise of the reading with the limiter holding the floor that cuts
    float    cutoffLeadS;         // the cutoff compares reading + this x rise rate
    float    upNearTargetPctPerS; // climb rate of the ceiling within THERMAL_LIMIT_NEAR_TARGET_MC of the target
};
// In-winding sensor (T-Motor CAN): fast, so the gain is measured during each boost. Its reading
// is filtered over 2 s and dropped above 160 C: without the lead, a locked rotor (4 C/s) takes
// the raw value out of range while the filtered one is still under the cutoff temperature.
// Near the target 1 C of reading moves the ceiling by several points and the reading follows
// the current within seconds: climbing back at the full rate made the ceiling swing in flight
// (2026-12-27), so there it climbs at 2 %/s. 1 %/s damped more in simulation but passed the
// maximum with the sensor delayed 8 s in the closed-loop tests.
constexpr ThermalLimitParams THERMAL_LIMIT_PARAMS_IN_WINDING = {60.0f, 4.0f, true, 5.0f,  10.0f, 1.5f, 10.0f,
                                                                4000,  10.0f, 155000, 5.0f, 2.0f, 2.0f};
// External NTC: the reading shows the heating too late to measure the gain in time. It keeps
// the full climb rate near the target: the slower one raised the peak with 1.5 times the heat
// in the closed-loop tests.
constexpr ThermalLimitParams THERMAL_LIMIT_PARAMS_EXTERNAL_NTC = {70.0f, 8.0f, false, 0.0f,  70.0f, 0.0f, 20.0f,
                                                                  6000,  15.0f, 145000, 10.0f, 0.0f,
                                                                  THERMAL_LIMIT_UP_PCT_PER_S};

struct ThermalLimitInput {
    uint32_t nowMs;
    int32_t  tempMc;
    bool     protecting;
    int32_t  maxMc;
    uint8_t  referencePct;       // pilot demand capped by the other ceilings
    uint8_t  appliedOutputPct;   // throttle the motor received on the previous update
    uint8_t  pilotDemandPct;     // pilot demand alone; 0 releases a latched cutoff
    ThermalLimitParams params;
};

class ThermalLimitController {
public:
    ThermalLimitController()
        : sustainableHeat_(powf(THERMAL_LIMIT_START_LEVEL_PCT / 100.0f, THERMAL_LIMIT_EXPONENT)) {
        resetSession();
    }

    // Returns the ceiling, 0..100.
    uint8_t update(const ThermalLimitInput& in) {
        if (hasParams_ && !sameParams(in.params, params_)) {
            resetSession();   // other sensor: its history must not be reused
        }
        params_    = in.params;
        hasParams_ = true;
        if (!hasGain_) {
            gain_    = params_.anticipationGainC;
            hasGain_ = true;
        }

        uint32_t elapsedMs = 0;
        if (hasLast_) {
            elapsedMs = in.nowMs - lastMs_;
            if (elapsedMs > THERMAL_LIMIT_MAX_DT_MS) elapsedMs = THERMAL_LIMIT_MAX_DT_MS;
        }
        const float dt = elapsedMs / 1000.0f;
        lastMs_  = in.nowMs;
        hasLast_ = true;

        const uint8_t outPct = in.appliedOutputPct < 100 ? in.appliedOutputPct : 100;
        const float q = powf(outPct / 100.0f, THERMAL_LIMIT_EXPONENT);
        heat_     += (q - heat_) * fminf(1.0f, dt / params_.heatTauS);
        slowHeat_ += (q - slowHeat_) * fminf(1.0f, dt / THERMAL_LIMIT_SLOW_HEAT_TAU_S);

        const bool powered = outPct >= THERMAL_LIMIT_POWERED_PCT;
        poweredMs_ = powered ? poweredMs_ + elapsedMs : 0;

        if (!in.protecting) {
            clearHistory();
            hasFloorBase_ = false;
            overCutoffMs_ = 0;
            // A latched cutoff is not released by losing the reading.
            if (cutoff_) return 0;
            applied_ = fminf(100.0f, applied_ + THERMAL_LIMIT_UP_PCT_PER_S * dt);
            return rounded();
        }

        push(in.nowMs, in.tempMc);
        float shortSlope = 0.0f;
        float longSlope  = 0.0f;
        float rate       = 0.0f;
        const bool hasShort = slope(in.nowMs, THERMAL_LIMIT_SLOPE_SHORT_MS, shortSlope);
        const bool hasLong  = slope(in.nowMs, THERMAL_LIMIT_SLOPE_LONG_MS, longSlope);
        const bool hasRate  = slope(in.nowMs, params_.rateWindowMs, rate);

        const float maxC    = in.maxMc / 1000.0f;
        const float target  = (in.maxMc - THERMAL_LIMIT_MARGIN_MC) / 1000.0f;
        const float temp    = in.tempMc / 1000.0f;
        const float error   = target - temp;
        const bool  binding = in.referencePct >= applied_ - THERMAL_LIMIT_BINDING_SLACK_PCT;

        learnGain(dt, hasRate, rate);
        const float band = clamp(params_.bandFactor * gain_, params_.bandMinC, THERMAL_LIMIT_BAND_MAX_C);
        learn(q, temp, target, error, dt, binding, band, hasShort, shortSlope, hasLong, longSlope);

        const float anticipation = gain_ * fmaxf(0.0f, heat_ - sustainableHeat_);
        float ceilingHeat;
        if (temp <= target) {
            ceilingHeat = sustainableHeat_ + fmaxf(0.0f, error - anticipation) / band;
        } else {
            const float marginC = THERMAL_LIMIT_MARGIN_MC / 1000.0f;
            ceilingHeat = sustainableHeat_ * fmaxf(0.0f, 1.0f - (temp - target) / marginC);
        }
        ceilingHeat = clamp(ceilingHeat, 0.0f, 1.0f);

        floor_ = 100.0f * powf(THERMAL_LIMIT_FLOOR_HEAT_FRACTION * sustainableHeat_, 1.0f / THERMAL_LIMIT_EXPONENT);
        const float lowest = applied_ - THERMAL_LIMIT_DOWN_PCT_PER_S * dt;
        float ceiling = 100.0f * powf(ceilingHeat, 1.0f / THERMAL_LIMIT_EXPONENT);
        if (temp >= maxC) ceiling = fminf(ceiling, lowest);
        ceiling  = fmaxf(ceiling, lowest);
        const bool  nearTarget = in.tempMc >= in.maxMc - THERMAL_LIMIT_MARGIN_MC - THERMAL_LIMIT_NEAR_TARGET_MC;
        const float upRate     = nearTarget ? params_.upNearTargetPctPerS : THERMAL_LIMIT_UP_PCT_PER_S;
        ceiling  = fminf(ceiling, applied_ + upRate * dt);
        applied_ = fminf(100.0f, fmaxf(floor_, ceiling));

        updateCutoff(in, temp, maxC, target, powered, elapsedMs, hasRate, rate);
        if (cutoff_) return 0;
        return rounded();
    }

    // Forgets everything about the current run. The sustainable level and a latched cutoff are kept.
    void resetSession() {
        heat_         = 0.0f;
        slowHeat_     = 0.0f;
        applied_      = 100.0f;
        floor_        = 0.0f;
        lastMs_       = 0;
        hasLast_      = false;
        hasGain_      = false;
        hasFloorBase_ = false;
        poweredMs_    = 0;
        overCutoffMs_ = 0;
        clearHistory();
    }

    float sustainablePct() const { return 100.0f * powf(sustainableHeat_, 1.0f / THERMAL_LIMIT_EXPONENT); }
    float heatUsePct() const { return 100.0f * powf(heat_, 1.0f / THERMAL_LIMIT_EXPONENT); }
    float floorPct() const { return floor_; }
    float anticipationGainC() const { return gain_; }
    bool  cutoffActive() const { return cutoff_; }

private:
    struct Sample {
        uint32_t ms;
        int32_t  mC;
    };

    static float clamp(float value, float low, float high) { return fminf(high, fmaxf(low, value)); }

    static bool sameParams(const ThermalLimitParams& a, const ThermalLimitParams& b) {
        return a.anticipationGainC == b.anticipationGainC && a.heatTauS == b.heatTauS &&
               a.learnsGain == b.learnsGain && a.gainSeconds == b.gainSeconds && a.gainMinC == b.gainMinC &&
               a.bandFactor == b.bandFactor && a.bandMinC == b.bandMinC && a.rateWindowMs == b.rateWindowMs &&
               a.cutoffOffsetC == b.cutoffOffsetC && a.cutoffCapMc == b.cutoffCapMc &&
               a.cutoffRiseC == b.cutoffRiseC && a.cutoffLeadS == b.cutoffLeadS &&
               a.upNearTargetPctPerS == b.upNearTargetPctPerS;
    }

    uint8_t rounded() const { return static_cast<uint8_t>(applied_ + 0.5f); }

    void clearHistory() {
        head_  = 0;
        count_ = 0;
    }

    void push(uint32_t ms, int32_t mC) {
        history_[head_] = {ms, mC};
        head_ = (head_ + 1) % THERMAL_LIMIT_HISTORY_SIZE;
        if (count_ < THERMAL_LIMIT_HISTORY_SIZE) count_++;
    }

    // Least-squares slope in C/s of the samples inside the window; false when it does not exist.
    bool slope(uint32_t nowMs, uint32_t windowMs, float& out) const {
        uint8_t used = 0;
        while (used < count_ && nowMs - sample(used).ms <= windowMs) used++;
        if (used < THERMAL_LIMIT_SLOPE_MIN_SAMPLES) return false;

        const Sample& oldest = sample(used - 1);
        if (nowMs - oldest.ms < windowMs - THERMAL_LIMIT_SLOPE_SPAN_SLACK_MS) return false;

        float sumX = 0.0f, sumY = 0.0f, sumXY = 0.0f, sumXX = 0.0f;
        for (uint8_t i = 0; i < used; i++) {
            const Sample& s = sample(i);
            const float x = (s.ms - oldest.ms) / 1000.0f;
            const float y = (s.mC - oldest.mC) / 1000.0f;
            sumX  += x;
            sumY  += y;
            sumXY += x * y;
            sumXX += x * x;
        }
        const float denominator = used * sumXX - sumX * sumX;
        if (denominator <= 0.0f) return false;
        out = (used * sumXY - sumX * sumY) / denominator;
        return true;
    }

    // age 0 is the newest sample.
    const Sample& sample(uint8_t age) const {
        return history_[(head_ + THERMAL_LIMIT_HISTORY_SIZE - 1 - age) % THERMAL_LIMIT_HISTORY_SIZE];
    }

    // The gain is the rise still to come once the heat is cut: seconds x rise rate per unit of
    // excess heat. It goes up fast and down slowly, and back to the prior on a new session.
    void learnGain(float dt, bool hasRate, float rate) {
        const float excess = heat_ - sustainableHeat_;
        if (!params_.learnsGain || !hasRate || excess < THERMAL_LIMIT_GAIN_MIN_EXCESS) return;
        const float measured = clamp(params_.gainSeconds * fmaxf(0.0f, rate) / excess, params_.gainMinC,
                                     params_.anticipationGainC);
        const float timeS = measured > gain_ ? THERMAL_LIMIT_GAIN_UP_TIME_S : THERMAL_LIMIT_GAIN_DOWN_TIME_S;
        gain_ += (measured - gain_) * fminf(1.0f, dt / timeS);
    }

    void learn(float q, float temp, float target, float error, float dt, bool binding, float band, bool hasShort,
               float shortSlope, bool hasLong, float longSlope) {
        const bool notRising  = hasLong && longSlope <= THERMAL_LIMIT_NOT_RISING_C_PER_S;
        const bool steadyHeat = fabsf(q - heat_) <= THERMAL_LIMIT_STEADY_HEAT;
        const float slowGap   = fabsf(heat_ - slowHeat_);

        if (hasShort) {
            if (binding && error > 0.0f && notRising && steadyHeat) {
                // Raise at the ceiling.
                sustainableHeat_ = fminf(THERMAL_LIMIT_QS_MAX,
                                         sustainableHeat_ + error / (band + gain_) * dt / THERMAL_LIMIT_RAISE_TIME_S);
            } else if (temp > target && shortSlope > THERMAL_LIMIT_RISING_C_PER_S && binding &&
                       slowGap <= THERMAL_LIMIT_LOWER_SLOW_REL * slowHeat_ + THERMAL_LIMIT_LOWER_SLOW_ABS &&
                       heat_ <= sustainableHeat_ * THERMAL_LIMIT_LOWER_HEAT_REL + THERMAL_LIMIT_LOWER_HEAT_ABS) {
                // The limiter holds a steady heat at or under the believed level and the reading
                // still rises: lower it. The floor follows, down to zero if nothing cools.
                sustainableHeat_ = fmaxf(0.0f, sustainableHeat_ - (temp - target) / band * dt /
                                                                      THERMAL_LIMIT_LOWER_TIME_S);
            }
        }

        // A reading that is not rising at a steady throttle proves that throttle is sustainable.
        if (notRising && temp <= target && steadyHeat &&
            slowGap <= THERMAL_LIMIT_STEADY_SLOW_REL * slowHeat_ + THERMAL_LIMIT_STEADY_SLOW_ABS) {
            sustainableHeat_ = fmaxf(sustainableHeat_, fminf(THERMAL_LIMIT_QS_MAX, fminf(heat_, slowHeat_)));
        }
    }

    void updateCutoff(const ThermalLimitInput& in, float temp, float maxC, float target, bool powered,
                      uint32_t elapsedMs, bool hasRate, float rate) {
        // 1. The limiter itself holds the floor, the pilot asks for more, and the reading over the
        //    maximum keeps rising: the floor does not cool this motor.
        const bool holdingFloor = applied_ <= floor_ + THERMAL_LIMIT_FLOOR_HOLD_SLACK_PCT &&
                                  in.referencePct >= floor_ && temp > maxC && powered;
        if (holdingFloor) {
            floorBaseC_   = hasFloorBase_ ? fminf(floorBaseC_, temp) : temp;
            hasFloorBase_ = true;
        } else {
            hasFloorBase_ = false;
        }

        // 2. Cutoff temperature, kept under the top of the sensor's valid range.
        float cutoffC = fminf(maxC + params_.cutoffOffsetC, params_.cutoffCapMc / 1000.0f);
        if (cutoffC <= maxC) cutoffC = maxC + 1.0f;
        const bool over = poweredMs_ >= THERMAL_LIMIT_CUTOFF_POWERED_MS && hasRate &&
                          rate > THERMAL_LIMIT_CUTOFF_RISING_C_PER_S &&
                          temp + params_.cutoffLeadS * rate >= cutoffC;
        overCutoffMs_ = over ? overCutoffMs_ + elapsedMs : 0;

        if ((holdingFloor && temp - floorBaseC_ >= params_.cutoffRiseC) ||
            overCutoffMs_ >= THERMAL_LIMIT_CUTOFF_CONFIRM_MS) {
            cutoff_ = true;
        }
        // Back only with the reading under the target and the throttle released.
        if (cutoff_ && temp <= target && in.pilotDemandPct == 0) cutoff_ = false;
    }

    float    sustainableHeat_;   // qs, kept across resetSession()
    bool     cutoff_       = false;   // latched emergency cutoff, kept across resetSession()
    float    heat_         = 0.0f;    // h
    float    slowHeat_     = 0.0f;    // hSlow
    float    applied_      = 100.0f;
    float    floor_        = 0.0f;
    float    gain_         = 0.0f;    // G in use
    bool     hasGain_      = false;
    float    floorBaseC_   = 0.0f;    // lowest reading since the limiter began holding the floor
    bool     hasFloorBase_ = false;
    uint32_t poweredMs_    = 0;
    uint32_t overCutoffMs_ = 0;
    uint32_t lastMs_       = 0;
    bool     hasLast_      = false;
    ThermalLimitParams params_ = THERMAL_LIMIT_PARAMS_IN_WINDING;
    bool     hasParams_    = false;
    Sample   history_[THERMAL_LIMIT_HISTORY_SIZE] = {};
    uint8_t  head_         = 0;
    uint8_t  count_        = 0;
};

#endif
