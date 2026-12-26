// Closed-loop tests of ThermalLimitController against two plants fitted to logs, and six
// stress variants of them.
// Build: g++ -std=c++17 -O2 -Wall test/ThermalLimitPlantTest.cpp -o "$TMPDIR/tlp" && "$TMPDIR/tlp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

#include "../src/Power/ThermalLimitController.h"

static constexpr uint32_t STEP_MS        = 500;
static constexpr double   STEP_S         = STEP_MS / 1000.0;
static constexpr int      SUBSTEPS       = 5;
static constexpr double   RUN_S          = 600.0;
static constexpr int      RUN_STEPS      = static_cast<int>(RUN_S / STEP_S);
static constexpr unsigned SEEDS[]        = {1, 2, 3};

enum class Kind { TMotor, Xag };

struct PlantConfig {
    const char* name;
    Kind   kind;
    double heatScale;
    int    currentDelaySteps;   // T-Motor only
    double currentCapA;         // T-Motor only
    double coolingBase;         // XAG only
    double couplingScale;       // XAG only
};

static constexpr PlantConfig VARIANTS[] = {
    {"T-Motor",          Kind::TMotor, 1.0, 4, 225.0, 0.0,    1.0},
    {"T-Motor heat 1.5", Kind::TMotor, 1.5, 4, 225.0, 0.0,    1.0},
    {"T-Motor delay 8",  Kind::TMotor, 1.0, 8, 225.0, 0.0,    1.0},
    {"T-Motor no cap",   Kind::TMotor, 1.0, 4, 1e9,   0.0,    1.0},
    {"XAG",              Kind::Xag,    1.0, 0, 260.0, 0.0010, 1.0},
    {"XAG heat 1.5",     Kind::Xag,    1.5, 0, 260.0, 0.0010, 1.0},
    {"XAG airflow",      Kind::Xag,    1.0, 0, 260.0, 0.012,  1.0},
    {"XAG slow sensor",  Kind::Xag,    1.0, 0, 260.0, 0.0010, 0.5},
};
static constexpr int VARIANT_COUNT   = sizeof(VARIANTS) / sizeof(VARIANTS[0]);
static constexpr int TMOTOR_BASE     = 0;
static constexpr int XAG_BASE        = 4;
static constexpr int SLOW_SENSOR     = VARIANT_COUNT - 1;   // expected to pass the maximum

static int maxTempC(Kind kind) { return kind == Kind::TMotor ? 140 : 110; }

class Plant {
public:
    Plant(const PlantConfig& config, unsigned seed, double startC)
        : config_(config), rng_(seed), noise_(0.0, config.kind == Kind::TMotor ? 0.5 : 0.3),
          stateA_(startC), stateB_(startC), filtered_(startC), reading_(startC) {
        currents_.assign(config.currentDelaySteps + 1, 0.0);
    }

    double reading() const { return reading_; }

    void step(double outPct) {
        if (config_.kind == Kind::TMotor) stepTMotor(outPct);
        else stepXag(outPct);
    }

private:
    void stepTMotor(double outPct) {
        const double current =
            outPct > 1 ? std::min(config_.currentCapA, 349.0 * std::pow(outPct / 100.0, 2.44)) : 0.0;
        currents_.push_back(current);
        const double delayed = currents_[currents_.size() - 1 - config_.currentDelaySteps];
        for (int i = 0; i < SUBSTEPS; i++) {
            stateA_ += (config_.heatScale * 87.5e-6 * delayed * delayed - 0.0078 * (stateA_ - 53.0)) *
                       STEP_S / SUBSTEPS;
        }
        const double raw = std::round(stateA_ + noise_(rng_));
        filtered_ += (raw - filtered_) * (1.0 - std::exp(-STEP_S / 2.0));
        reading_ = filtered_;
    }

    // stateB_ is the one the sensor reads.
    void stepXag(double outPct) {
        const double current =
            outPct > 1 ? std::min(config_.currentCapA, 275.0 * std::pow(outPct / 100.0, 2.3)) : 0.0;
        const double cooling = config_.coolingBase + 0.0650 * outPct / 100.0;
        for (int i = 0; i < SUBSTEPS; i++) {
            const double difference = stateA_ - stateB_;
            const double dA = config_.heatScale * 150.1e-6 * current * current -
                              config_.couplingScale * 0.0474 * difference;
            const double dB = config_.couplingScale * 0.0952 * difference - cooling * (stateB_ - 41.0);
            stateA_ += dA * STEP_S / SUBSTEPS;
            stateB_ += dB * STEP_S / SUBSTEPS;
        }
        reading_ = stateB_ + noise_(rng_);
    }

    PlantConfig                      config_;
    std::mt19937                     rng_;
    std::normal_distribution<double> noise_;
    std::vector<double>              currents_;
    double                           stateA_;
    double                           stateB_;
    double                           filtered_;
    double                           reading_;
};

enum Scenario { HELD_100, HELD_80, CRUISE_THEN_100, PULLS, SCENARIO_COUNT };

static const char* const SCENARIO_NAMES[SCENARIO_COUNT] = {"100 % held", "80 % held", "cruise then 100 %",
                                                           "pulls"};
// The ceiling floor is checked from this time on.
static constexpr double FLOOR_FROM_S[SCENARIO_COUNT] = {20.0, 20.0, 190.0, 140.0};

static int demandPct(Scenario scenario, Kind kind, double t) {
    const int base = kind == Kind::TMotor ? 55 : 60;
    switch (scenario) {
        case HELD_100:        return 100;
        case HELD_80:         return 80;
        case CRUISE_THEN_100: return t < 180.0 ? base : 100;
        default:              return (std::fmod(t, 60.0) < 15.0 && t > 120.0) ? 100 : base;
    }
}

struct Trace {
    std::vector<double> reading;   // what the controller was given at each step
    std::vector<double> after;     // reading after the plant step
    std::vector<int>    ceiling;
};

template <typename Demand>
static Trace run(const PlantConfig& config, unsigned seed, double startC, Demand demand) {
    Plant plant(config, seed, startC);
    ThermalLimitController controller;
    const ThermalLimitParams params = config.kind == Kind::TMotor ? THERMAL_LIMIT_PARAMS_IN_WINDING
                                                                  : THERMAL_LIMIT_PARAMS_EXTERNAL_NTC;
    Trace trace;
    int previousOut = 0;
    for (int i = 0; i < RUN_STEPS; i++) {
        const int    wanted  = demand(i * STEP_S);
        const double reading = plant.reading();
        const ThermalLimitInput in{static_cast<uint32_t>(i) * STEP_MS,
                                   static_cast<int32_t>(std::lround(reading * 1000.0)),
                                   true,
                                   maxTempC(config.kind) * 1000,
                                   static_cast<uint8_t>(wanted),
                                   static_cast<uint8_t>(previousOut),
                                   params};
        const int ceiling = controller.update(in);
        previousOut = std::min(wanted, ceiling);
        plant.step(previousOut);
        trace.reading.push_back(reading);
        trace.after.push_back(plant.reading());
        trace.ceiling.push_back(ceiling);
    }
    return trace;
}

struct Result {
    double peak    = -1e9;   // highest reading
    int    floor   = 1000;   // lowest ceiling with the reading at or under the target
    double settled = 0.0;    // mean reading over the last 200 s
    int    drop    = 0;      // largest ceiling step down
};

static Result results[VARIANT_COUNT][SCENARIO_COUNT];   // worst over the seeds

static void runAll() {
    for (int v = 0; v < VARIANT_COUNT; v++) {
        const PlantConfig& config = VARIANTS[v];
        const double startC = config.kind == Kind::TMotor ? 30.0 : 35.0;
        const double targetC = maxTempC(config.kind) - THERMAL_LIMIT_MARGIN_MC / 1000.0;
        for (int s = 0; s < SCENARIO_COUNT; s++) {
            const Scenario scenario = static_cast<Scenario>(s);
            Result& result = results[v][s];
            double settledError = -1.0;
            for (unsigned seed : SEEDS) {
                const Trace trace = run(config, seed, startC, [&](double t) {
                    return demandPct(scenario, config.kind, t);
                });
                double tail = 0.0;
                int    tailSteps = 0;
                for (int i = 0; i < RUN_STEPS; i++) {
                    result.peak = std::max({result.peak, trace.reading[i], trace.after[i]});
                    if (i * STEP_S >= FLOOR_FROM_S[s] && trace.reading[i] <= targetC) {
                        result.floor = std::min(result.floor, trace.ceiling[i]);
                    }
                    if (i > 0) result.drop = std::max(result.drop, trace.ceiling[i - 1] - trace.ceiling[i]);
                    if (i * STEP_S >= RUN_S - 200.0) {
                        tail += trace.after[i];
                        tailSteps++;
                    }
                }
                // Keep the seed that settles furthest from the target.
                const double mean = tail / tailSteps;
                if (std::fabs(mean - targetC) > settledError) {
                    settledError   = std::fabs(mean - targetC);
                    result.settled = mean;
                }
            }
            printf("%-18s %-18s peak %6.1f / %d  floor %4d %%  settled %6.1f C  drop %d\n", config.name,
                   SCENARIO_NAMES[s], result.peak, maxTempC(config.kind), result.floor, result.settled,
                   result.drop);
        }
    }
}

static void test_never_passes_maximum() {
    for (int v = 0; v < VARIANT_COUNT; v++) {
        if (v == SLOW_SENSOR) continue;
        for (int s = 0; s < SCENARIO_COUNT; s++) assert(results[v][s].peak <= maxTempC(VARIANTS[v].kind));
    }
    printf("test_never_passes_maximum passed\n");
}

static void test_ceiling_floor() {
    for (int v = 0; v < VARIANT_COUNT; v++) {
        if (v == SLOW_SENSOR) continue;
        for (int s = 0; s < SCENARIO_COUNT; s++) assert(results[v][s].floor >= 35);
    }
    printf("test_ceiling_floor passed\n");
}

static void test_settles_at_target() {
    for (int v : {TMOTOR_BASE, XAG_BASE}) {
        const double targetC = maxTempC(VARIANTS[v].kind) - THERMAL_LIMIT_MARGIN_MC / 1000.0;
        assert(std::fabs(results[v][HELD_100].settled - targetC) <= 3.0);
    }
    printf("test_settles_at_target passed\n");
}

static void test_no_step_down() {
    // 5 per 500 ms, plus one point of rounding.
    for (int v = 0; v < VARIANT_COUNT; v++) {
        for (int s = 0; s < SCENARIO_COUNT; s++) assert(results[v][s].drop <= 6);
    }
    printf("test_no_step_down passed\n");
}

static void test_takeoff_not_cut() {
    for (unsigned seed : SEEDS) {
        const Trace trace = run(VARIANTS[TMOTOR_BASE], seed, 25.0, [](double) { return 65; });
        for (int i = 0; i < RUN_STEPS; i++) {
            if (trace.reading[i] < 120.0) assert(trace.ceiling[i] >= 65);
        }
    }
    printf("test_takeoff_not_cut passed\n");
}

static void test_slow_sensor_is_a_known_failure() {
    // A sensor twice as slow as the fitted one passes the maximum (documented in the design);
    // this keeps the overshoot from getting worse.
    for (int s = 0; s < SCENARIO_COUNT; s++) {
        assert(results[SLOW_SENSOR][s].peak - maxTempC(VARIANTS[SLOW_SENSOR].kind) <= 35.0);
    }
    printf("test_slow_sensor_is_a_known_failure passed\n");
}

int main() {
    runAll();
    test_never_passes_maximum();
    test_ceiling_floor();
    test_settles_at_target();
    test_no_step_down();
    test_takeoff_not_cut();
    test_slow_sensor_is_a_known_failure();
    return 0;
}
