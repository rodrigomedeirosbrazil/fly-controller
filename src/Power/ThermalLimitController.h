#ifndef THERMAL_LIMIT_CONTROLLER_H
#define THERMAL_LIMIT_CONTROLLER_H

#include <cmath>
#include <cstdint>

// Always-on temperature ceiling computed in heat, q = (throttle / 100)^5. The ceiling is a
// continuous function of the distance between the reading and the target (maximum minus a
// margin), with the sustainable level learned in flight and an anticipation term driven by
// recent throttle use. Pure and host-tested.

constexpr float    THERMAL_LIMIT_EXPONENT           = 5.0f;
constexpr float    THERMAL_LIMIT_BAND_C             = 40.0f;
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

struct ThermalLimitParams {
    float anticipationGainC;   // G
    float heatTauS;            // tauH
};
constexpr ThermalLimitParams THERMAL_LIMIT_PARAMS_IN_WINDING   = {60.0f, 4.0f};
constexpr ThermalLimitParams THERMAL_LIMIT_PARAMS_EXTERNAL_NTC = {100.0f, 8.0f};

struct ThermalLimitInput {
    uint32_t nowMs;
    int32_t  tempMc;
    bool     protecting;
    int32_t  maxMc;
    uint8_t  referencePct;       // pilot demand capped by the other ceilings
    uint8_t  appliedOutputPct;   // throttle the motor received on the previous update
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
        if (hasParams_ && (in.params.anticipationGainC != params_.anticipationGainC ||
                           in.params.heatTauS != params_.heatTauS)) {
            resetSession();   // other sensor: its history must not be reused
        }
        params_    = in.params;
        hasParams_ = true;

        float dt = 0.0f;
        if (hasLast_) {
            uint32_t elapsed = in.nowMs - lastMs_;
            if (elapsed > THERMAL_LIMIT_MAX_DT_MS) elapsed = THERMAL_LIMIT_MAX_DT_MS;
            dt = elapsed / 1000.0f;
        }
        lastMs_  = in.nowMs;
        hasLast_ = true;

        const uint8_t outPct = in.appliedOutputPct < 100 ? in.appliedOutputPct : 100;
        const float q = powf(outPct / 100.0f, THERMAL_LIMIT_EXPONENT);
        heat_     += (q - heat_) * fminf(1.0f, dt / params_.heatTauS);
        slowHeat_ += (q - slowHeat_) * fminf(1.0f, dt / THERMAL_LIMIT_SLOW_HEAT_TAU_S);

        if (!in.protecting) {
            clearHistory();
            applied_ = fminf(100.0f, applied_ + THERMAL_LIMIT_UP_PCT_PER_S * dt);
            return rounded();
        }

        push(in.nowMs, in.tempMc);
        float shortSlope = 0.0f;
        float longSlope  = 0.0f;
        const bool hasShort = slope(in.nowMs, THERMAL_LIMIT_SLOPE_SHORT_MS, shortSlope);
        const bool hasLong  = slope(in.nowMs, THERMAL_LIMIT_SLOPE_LONG_MS, longSlope);

        const float target  = (in.maxMc - THERMAL_LIMIT_MARGIN_MC) / 1000.0f;
        const float temp    = in.tempMc / 1000.0f;
        const float error   = target - temp;
        const bool  binding = in.referencePct >= applied_ - THERMAL_LIMIT_BINDING_SLACK_PCT;

        learn(q, temp, target, error, dt, binding, hasShort, shortSlope, hasLong, longSlope);

        const float anticipation = params_.anticipationGainC * fmaxf(0.0f, heat_ - sustainableHeat_);
        float ceilingHeat;
        if (temp <= target) {
            ceilingHeat = sustainableHeat_ + fmaxf(0.0f, error - anticipation) / THERMAL_LIMIT_BAND_C;
        } else {
            const float marginC = THERMAL_LIMIT_MARGIN_MC / 1000.0f;
            ceilingHeat = sustainableHeat_ * fmaxf(0.0f, 1.0f - (temp - target) / marginC);
        }
        ceilingHeat = clamp(ceilingHeat, 0.0f, 1.0f);

        const float lowest = applied_ - THERMAL_LIMIT_DOWN_PCT_PER_S * dt;
        float ceiling = 100.0f * powf(ceilingHeat, 1.0f / THERMAL_LIMIT_EXPONENT);
        if (temp >= in.maxMc / 1000.0f) ceiling = fminf(ceiling, lowest);
        ceiling  = fmaxf(ceiling, lowest);
        ceiling  = fminf(ceiling, applied_ + THERMAL_LIMIT_UP_PCT_PER_S * dt);
        applied_ = clamp(ceiling, 0.0f, 100.0f);
        return rounded();
    }

    // Forgets everything about the current run. The sustainable level is kept.
    void resetSession() {
        heat_     = 0.0f;
        slowHeat_ = 0.0f;
        applied_  = 100.0f;
        lastMs_   = 0;
        hasLast_  = false;
        clearHistory();
    }

    float sustainablePct() const { return 100.0f * powf(sustainableHeat_, 1.0f / THERMAL_LIMIT_EXPONENT); }
    float heatUsePct() const { return 100.0f * powf(heat_, 1.0f / THERMAL_LIMIT_EXPONENT); }

private:
    struct Sample {
        uint32_t ms;
        int32_t  mC;
    };

    static float clamp(float value, float low, float high) { return fminf(high, fmaxf(low, value)); }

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

    void learn(float q, float temp, float target, float error, float dt, bool binding, bool hasShort,
               float shortSlope, bool hasLong, float longSlope) {
        const bool notRising  = hasLong && longSlope <= THERMAL_LIMIT_NOT_RISING_C_PER_S;
        const bool steadyHeat = fabsf(q - heat_) <= THERMAL_LIMIT_STEADY_HEAT;

        if (hasShort) {
            if (binding && error > 0.0f && notRising && steadyHeat) {
                // Raise at the ceiling.
                sustainableHeat_ = fminf(THERMAL_LIMIT_QS_MAX,
                                         sustainableHeat_ + error / (THERMAL_LIMIT_BAND_C + params_.anticipationGainC) *
                                                                dt / THERMAL_LIMIT_RAISE_TIME_S);
            } else if (temp > target && shortSlope > THERMAL_LIMIT_RISING_C_PER_S &&
                       heat_ <= sustainableHeat_ * THERMAL_LIMIT_LOWER_HEAT_REL + THERMAL_LIMIT_LOWER_HEAT_ABS) {
                // Still heating at or under the believed level: lower it.
                sustainableHeat_ = fmaxf(0.0f, sustainableHeat_ - (temp - target) / THERMAL_LIMIT_BAND_C * dt /
                                                                      THERMAL_LIMIT_LOWER_TIME_S);
            }
        }

        // A reading that is not rising at a steady throttle proves that throttle is sustainable.
        if (notRising && temp <= target && steadyHeat &&
            fabsf(heat_ - slowHeat_) <=
                THERMAL_LIMIT_STEADY_SLOW_REL * slowHeat_ + THERMAL_LIMIT_STEADY_SLOW_ABS) {
            sustainableHeat_ = fmaxf(sustainableHeat_, fminf(THERMAL_LIMIT_QS_MAX, fminf(heat_, slowHeat_)));
        }
    }

    float    sustainableHeat_;   // qs, kept across resetSession()
    float    heat_      = 0.0f;  // h
    float    slowHeat_  = 0.0f;  // hSlow
    float    applied_   = 100.0f;
    uint32_t lastMs_    = 0;
    bool     hasLast_   = false;
    ThermalLimitParams params_ = THERMAL_LIMIT_PARAMS_IN_WINDING;
    bool     hasParams_ = false;
    Sample   history_[THERMAL_LIMIT_HISTORY_SIZE] = {};
    uint8_t  head_      = 0;
    uint8_t  count_     = 0;
};

#endif
