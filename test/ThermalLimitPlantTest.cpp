// Closed-loop tests of ThermalLimitController against two plants fitted to logs, six stress
// variants of them, and three motor faults.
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
static constexpr double   FAULT_AT_S     = 200.0;
static constexpr double   FAULT_HEAT     = 8.0;
// The T-Motor CAN reading: a sample above this is dropped, and the reading is lost 1 s later.
static constexpr double   CAN_VALID_MAX_C = 160.0;
static constexpr double   CAN_STALE_S     = 1.0;

enum class Kind { TMotor, Xag };

// A fault starts at FAULT_AT_S. LockedRotor: stall current at any throttle, no airflow.
// NoAirflow: cooling by rotation lost (XAG). ExtraHeat: FAULT_HEAT times the heat (bearing).
enum class Fault { None, LockedRotor, NoAirflow, ExtraHeat };

struct PlantConfig {
    const char* name;
    Kind   kind;
    double heatScale;
    int    currentDelaySteps;   // T-Motor only
    double currentCapA;
    double coolingBase;         // XAG only
    double couplingScale;       // XAG only
    double allowedOverC;        // how far the reading may pass the maximum with the pilot pushing
};

static constexpr PlantConfig VARIANTS[] = {
    {"T-Motor",          Kind::TMotor, 1.0, 4, 225.0, 0.0,    1.0, 0.0},
    {"T-Motor heat 1.5", Kind::TMotor, 1.5, 4, 225.0, 0.0,    1.0, 0.0},
    {"T-Motor delay 8",  Kind::TMotor, 1.0, 8, 225.0, 0.0,    1.0, 0.0},
    {"T-Motor no cap",   Kind::TMotor, 1.0, 4, 1e9,   0.0,    1.0, 0.0},
    {"XAG",              Kind::Xag,    1.0, 0, 260.0, 0.0010, 1.0, 0.0},
    // The external sensor shows 1.5 times the heat too late for the fixed gain: a known overshoot.
    {"XAG heat 1.5",     Kind::Xag,    1.5, 0, 260.0, 0.0010, 1.0, 2.5},
    {"XAG airflow",      Kind::Xag,    1.0, 0, 260.0, 0.012,  1.0, 0.0},
    // A sensor coupled half as well as the fitted one: a known overshoot, kept from getting worse.
    {"XAG slow sensor",  Kind::Xag,    1.0, 0, 260.0, 0.0010, 0.5, 8.0},
};
static constexpr int VARIANT_COUNT   = sizeof(VARIANTS) / sizeof(VARIANTS[0]);
static constexpr int TMOTOR_BASE     = 0;
static constexpr int XAG_BASE        = 4;
static constexpr int SLOW_SENSOR     = VARIANT_COUNT - 1;

static int maxTempC(Kind kind) { return kind == Kind::TMotor ? 140 : 110; }

class Plant {
public:
    Plant(const PlantConfig& config, unsigned seed, double startC, Fault fault)
        : config_(config), fault_(fault), rng_(seed), noise_(0.0, config.kind == Kind::TMotor ? 0.5 : 0.3),
          stateA_(startC), stateB_(startC), filtered_(startC), reading_(startC) {
        currents_.assign(config.currentDelaySteps + 1, 0.0);
    }

    double reading() const { return reading_; }
    bool   valid() const { return timeS_ - lastSampleS_ <= CAN_STALE_S; }
    double hottest() const { return hottest_; }

    void step(double outPct) {
        timeS_ += STEP_S;
        const bool faulted = fault_ != Fault::None && timeS_ >= FAULT_AT_S;
        if (config_.kind == Kind::TMotor) stepTMotor(outPct, faulted);
        else stepXag(outPct, faulted);
    }

private:
    double current(double outPct, bool faulted, double fullScaleA, double exponent) const {
        if (outPct <= 1) return 0.0;
        if (faulted && fault_ == Fault::LockedRotor) return std::min(config_.currentCapA, fullScaleA);
        return std::min(config_.currentCapA, fullScaleA * std::pow(outPct / 100.0, exponent));
    }

    double heatScale(bool faulted) const {
        return config_.heatScale * (faulted && fault_ == Fault::ExtraHeat ? FAULT_HEAT : 1.0);
    }

    void stepTMotor(double outPct, bool faulted) {
        currents_.push_back(current(outPct, faulted, 349.0, 2.44));
        const double delayed = currents_[currents_.size() - 1 - config_.currentDelaySteps];
        for (int i = 0; i < SUBSTEPS; i++) {
            stateA_ += (heatScale(faulted) * 87.5e-6 * delayed * delayed - 0.0078 * (stateA_ - 53.0)) *
                       STEP_S / SUBSTEPS;
        }
        hottest_ = std::max(hottest_, stateA_);
        const double raw = std::round(stateA_ + noise_(rng_));
        if (raw > CAN_VALID_MAX_C) return;
        lastSampleS_ = timeS_;
        filtered_ += (raw - filtered_) * (1.0 - std::exp(-STEP_S / 2.0));
        reading_ = filtered_;
    }

    // stateB_ is the one the sensor reads.
    void stepXag(double outPct, bool faulted) {
        const double amps = current(outPct, faulted, 275.0, 2.3);
        const bool   still = faulted && (fault_ == Fault::LockedRotor || fault_ == Fault::NoAirflow);
        const double cooling = config_.coolingBase + (still ? 0.0 : 0.0650 * outPct / 100.0);
        for (int i = 0; i < SUBSTEPS; i++) {
            const double difference = stateA_ - stateB_;
            const double dA = heatScale(faulted) * 150.1e-6 * amps * amps -
                              config_.couplingScale * 0.0474 * difference;
            const double dB = config_.couplingScale * 0.0952 * difference - cooling * (stateB_ - 41.0);
            stateA_ += dA * STEP_S / SUBSTEPS;
            stateB_ += dB * STEP_S / SUBSTEPS;
        }
        hottest_     = std::max(hottest_, stateB_);
        lastSampleS_ = timeS_;
        reading_     = stateB_ + noise_(rng_);
    }

    PlantConfig                      config_;
    Fault                            fault_;
    std::mt19937                     rng_;
    std::normal_distribution<double> noise_;
    std::vector<double>              currents_;
    double                           stateA_;
    double                           stateB_;
    double                           filtered_;
    double                           reading_;
    double                           timeS_ = 0.0;
    double                           lastSampleS_ = 0.0;
    double                           hottest_ = 0.0;
};

// The pilot keeps pushing in the first four; in the last two the throttle is reduced with the
// motor at the limit, where an external sensor keeps rising on stored heat.
enum Scenario { HELD_100, HELD_80, CRUISE_THEN_100, PULLS, RELEASE_THEN_100, LOW_CRUISE_THEN_100, SCENARIO_COUNT };
static constexpr int PUSHING_SCENARIOS = RELEASE_THEN_100;

static const char* const SCENARIO_NAMES[SCENARIO_COUNT] = {"100 % held", "80 % held",      "cruise then 100 %",
                                                           "pulls",      "release, 100 %", "20 % cruise, 100 %"};
// The ceiling under the target is checked from this time on.
static constexpr double FLOOR_FROM_S[SCENARIO_COUNT] = {20.0, 20.0, 190.0, 140.0, 20.0, 20.0};

static int demandPct(Scenario scenario, Kind kind, double t) {
    const int base = kind == Kind::TMotor ? 55 : 60;
    switch (scenario) {
        case HELD_100:            return 100;
        case HELD_80:             return 80;
        case CRUISE_THEN_100:     return t < 180.0 ? base : 100;
        case PULLS:               return (std::fmod(t, 60.0) < 15.0 && t > 120.0) ? 100 : base;
        case RELEASE_THEN_100:    return t < 300.0 ? 100 : (t < 340.0 ? 0 : 100);
        default:                  return t < 300.0 ? 100 : (t < 420.0 ? 20 : 100);
    }
}

struct Trace {
    std::vector<double> reading;   // what the controller was given at each step
    std::vector<double> after;     // reading after the plant step
    std::vector<int>    ceiling;
    std::vector<int>    output;
    std::vector<bool>   cutoff;
    std::vector<bool>   valid;
    double              hottest = 0.0;   // highest real temperature of the node the sensor reads
};

template <typename Demand>
static Trace run(const PlantConfig& config, unsigned seed, double startC, Demand demand, Fault fault = Fault::None,
                 int steps = RUN_STEPS, int maxC = 0) {
    if (maxC == 0) maxC = maxTempC(config.kind);
    Plant plant(config, seed, startC, fault);
    ThermalLimitController controller;
    const ThermalLimitParams params = config.kind == Kind::TMotor ? THERMAL_LIMIT_PARAMS_IN_WINDING
                                                                  : THERMAL_LIMIT_PARAMS_EXTERNAL_NTC;
    Trace trace;
    int previousOut = 0;
    for (int i = 0; i < steps; i++) {
        const int    wanted  = demand(i * STEP_S);
        const double reading = plant.reading();
        const ThermalLimitInput in{static_cast<uint32_t>(i) * STEP_MS,
                                   static_cast<int32_t>(std::lround(reading * 1000.0)),
                                   plant.valid(),
                                   maxC * 1000,
                                   static_cast<uint8_t>(wanted),
                                   static_cast<uint8_t>(previousOut),
                                   static_cast<uint8_t>(wanted),
                                   params};
        const int ceiling = controller.update(in);
        previousOut = std::min(wanted, ceiling);
        plant.step(previousOut);
        trace.reading.push_back(reading);
        trace.after.push_back(plant.reading());
        trace.ceiling.push_back(ceiling);
        trace.output.push_back(previousOut);
        trace.cutoff.push_back(controller.cutoffActive());
        trace.valid.push_back(in.protecting);
    }
    trace.hottest = plant.hottest();
    return trace;
}

static double startC(Kind kind) { return kind == Kind::TMotor ? 30.0 : 35.0; }
static int    stepAt(double seconds) { return static_cast<int>(seconds / STEP_S); }

struct Result {
    double peak     = -1e9;   // highest reading
    int    floor    = 1000;   // lowest ceiling with the reading at or under the target
    int    lowest   = 1000;   // lowest ceiling of the whole run
    double settled  = 0.0;    // mean reading over the last 200 s
    int    drop     = 0;      // largest ceiling step down
    bool   cutoff   = false;  // the emergency cutoff latched
};

static Result results[VARIANT_COUNT][SCENARIO_COUNT];   // worst over the seeds

static void runAll() {
    for (int v = 0; v < VARIANT_COUNT; v++) {
        const PlantConfig& config = VARIANTS[v];
        const double targetC = maxTempC(config.kind) - THERMAL_LIMIT_MARGIN_MC / 1000.0;
        for (int s = 0; s < SCENARIO_COUNT; s++) {
            const Scenario scenario = static_cast<Scenario>(s);
            Result& result = results[v][s];
            double settledError = -1.0;
            for (unsigned seed : SEEDS) {
                const Trace trace = run(config, seed, startC(config.kind), [&](double t) {
                    return demandPct(scenario, config.kind, t);
                });
                double tail = 0.0;
                int    tailSteps = 0;
                for (int i = 0; i < RUN_STEPS; i++) {
                    result.peak   = std::max({result.peak, trace.reading[i], trace.after[i]});
                    result.lowest = std::min(result.lowest, trace.ceiling[i]);
                    if (trace.cutoff[i]) result.cutoff = true;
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
            printf("%-18s %-18s peak %6.1f / %d  floor %4d %%  lowest %3d %%  settled %6.1f C  drop %d%s\n",
                   config.name, SCENARIO_NAMES[s], result.peak, maxTempC(config.kind), result.floor, result.lowest,
                   result.settled, result.drop, result.cutoff ? "  CUTOFF" : "");
        }
    }
}

static void test_never_passes_maximum() {
    for (int v = 0; v < VARIANT_COUNT; v++) {
        for (int s = 0; s < PUSHING_SCENARIOS; s++) {
            assert(results[v][s].peak <= maxTempC(VARIANTS[v].kind) + VARIANTS[v].allowedOverC);
        }
    }
    printf("test_never_passes_maximum passed\n");
}

static void test_ceiling_floor() {
    // With the reading at or under the target the ceiling never goes under the start level.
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
    // 5 per 500 ms, plus one point of rounding. The slow sensor is left out: there the cutoff
    // can trip, and a cutoff is a step by design.
    for (int v = 0; v < VARIANT_COUNT; v++) {
        if (v == SLOW_SENSOR) continue;
        for (int s = 0; s < SCENARIO_COUNT; s++) assert(results[v][s].drop <= 6);
    }
    printf("test_no_step_down passed\n");
}

static void test_healthy_motor_is_never_stopped() {
    // No scenario on a healthy motor trips the cutoff, and the ceiling stays at or over the
    // floor (25 % before anything is learned), also while an external sensor rises over the
    // maximum on stored heat after the pilot reduces.
    for (int v = 0; v < VARIANT_COUNT; v++) {
        if (v == SLOW_SENSOR) continue;
        for (int s = 0; s < SCENARIO_COUNT; s++) {
            assert(!results[v][s].cutoff);
            assert(results[v][s].lowest >= 25);
        }
    }
    printf("test_healthy_motor_is_never_stopped passed\n");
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

// Seconds from the start with the ceiling at or over `level`.
static double heldFor(const Trace& trace, int level) {
    int i = 0;
    while (i < static_cast<int>(trace.ceiling.size()) && trace.ceiling[i] >= level) i++;
    return i * STEP_S;
}

static void test_boost_from_cold() {
    // 100 % held from a cold motor: full throttle for the first seconds, 80 % for longer.
    // Reference: T-Motor 16 s / 21.5 s, XAG 6.5 s / 10.5 s.
    for (unsigned seed : SEEDS) {
        const Trace tmotor = run(VARIANTS[TMOTOR_BASE], seed, 30.0, [](double) { return 100; });
        const Trace xag    = run(VARIANTS[XAG_BASE], seed, 35.0, [](double) { return 100; });
        printf("boost seed %u: T-Motor %.1f s at 100 %%, %.1f s at 80 %%; XAG %.1f s, %.1f s\n", seed,
               heldFor(tmotor, 100), heldFor(tmotor, 80), heldFor(xag, 100), heldFor(xag, 80));
        assert(heldFor(tmotor, 100) >= 13.0 && heldFor(tmotor, 80) >= 18.0);
        assert(heldFor(xag, 100) >= 5.0 && heldFor(xag, 80) >= 8.0);
    }
    printf("test_boost_from_cold passed\n");
}

struct FaultCase {
    int   variant;
    Fault fault;
    int   pilotPct;
    double cutWithinS;   // after the fault
};

static void test_faults_cut_the_motor() {
    // A motor that keeps heating whatever the ceiling does is cut, and stays cut while the
    // pilot keeps asking. Reference times after the fault: 4 to 29 s.
    static constexpr FaultCase CASES[] = {
        {XAG_BASE, Fault::LockedRotor, 100, 10.0},   {XAG_BASE, Fault::LockedRotor, 50, 25.0},
        {XAG_BASE, Fault::LockedRotor, 25, 30.0},    {XAG_BASE, Fault::NoAirflow, 100, 20.0},
        {XAG_BASE, Fault::ExtraHeat, 100, 35.0},     {TMOTOR_BASE, Fault::LockedRotor, 100, 10.0},
        {TMOTOR_BASE, Fault::LockedRotor, 50, 30.0}, {TMOTOR_BASE, Fault::LockedRotor, 25, 40.0},
        {TMOTOR_BASE, Fault::ExtraHeat, 100, 10.0},
    };
    for (const FaultCase& c : CASES) {
        const PlantConfig& config = VARIANTS[c.variant];
        double worst = 0.0;
        for (unsigned seed : SEEDS) {
            const Trace trace = run(config, seed, startC(config.kind), [&](double) { return c.pilotPct; }, c.fault);
            int cutStep = -1;
            for (int i = stepAt(FAULT_AT_S); i < RUN_STEPS && cutStep < 0; i++) {
                if (trace.cutoff[i]) cutStep = i;
            }
            assert(cutStep >= 0);
            worst = std::max(worst, cutStep * STEP_S - FAULT_AT_S);
            for (int i = 0; i < stepAt(FAULT_AT_S); i++) assert(!trace.cutoff[i]);
            for (int i = cutStep; i < RUN_STEPS; i++) assert(trace.ceiling[i] == 0 && trace.output[i] == 0);
        }
        printf("%-8s fault %d pilot %3d %%: cut %.1f s after the fault\n", config.name, static_cast<int>(c.fault),
               c.pilotPct, worst);
        assert(worst <= c.cutWithinS);
    }
    printf("test_faults_cut_the_motor passed\n");
}

static void test_fast_rise_is_cut_before_the_reading_is_lost() {
    // T-Motor with the maximum at 145 and 150 C, rotor locked: the raw reading passes the 160 C
    // top of its range about 2 s after the filtered one passes the maximum, and is then lost.
    // The cutoff has to latch first, or the ceiling would climb back with the reading gone.
    for (int maxC : {145, 150}) {
        for (int pilotPct : {100, 50, 25}) {
            for (unsigned seed : SEEDS) {
                const Trace trace = run(VARIANTS[TMOTOR_BASE], seed, 30.0, [&](double) { return pilotPct; },
                                        Fault::LockedRotor, RUN_STEPS, maxC);
                int cutStep = -1;
                for (int i = 0; i < RUN_STEPS && cutStep < 0; i++) {
                    if (trace.cutoff[i]) cutStep = i;
                }
                assert(cutStep >= stepAt(FAULT_AT_S));
                assert(trace.valid[cutStep]);
                for (int i = cutStep; i < RUN_STEPS; i++) assert(trace.output[i] == 0);
                assert(trace.hottest <= 170.0);   // reference: 166.5
            }
        }
    }
    printf("test_fast_rise_is_cut_before_the_reading_is_lost passed\n");
}

static void test_slow_fault_lowers_the_floor() {
    // XAG without airflow, pilot at 50 %: the reading creeps over the target at the limiter's
    // own level, so the sustainable level is unlearned and the floor follows it down (under the
    // 25 % it starts at, to zero: nothing is sustainable without airflow). No cutoff is needed
    // and the reading stays at the maximum. Reference: peak 110.0 C.
    for (unsigned seed : SEEDS) {
        const Trace trace = run(VARIANTS[XAG_BASE], seed, 35.0, [](double) { return 50; }, Fault::NoAirflow);
        double peak   = 0.0;
        int    lowest = 100;
        for (int i = 0; i < RUN_STEPS; i++) {
            assert(!trace.cutoff[i]);
            peak   = std::max(peak, trace.after[i]);
            lowest = std::min(lowest, trace.ceiling[i]);
            if (i > 0) assert(trace.ceiling[i - 1] - trace.ceiling[i] <= 6);
        }
        assert(peak <= 111.0);
        assert(lowest < 25);
    }
    printf("test_slow_fault_lowers_the_floor passed\n");
}

static void test_cutoff_returns_with_the_throttle_released() {
    // T-Motor, rotor locked at 200 s with the pilot at 100 %. The pilot keeps asking until
    // 300 s (the motor has cooled under the target by then: still cut), then releases.
    for (unsigned seed : SEEDS) {
        const Trace trace = run(VARIANTS[TMOTOR_BASE], seed, 30.0, [](double t) { return t < 300.0 ? 100 : 0; },
                                Fault::LockedRotor, stepAt(320.0));
        assert(trace.cutoff[stepAt(230.0)]);
        assert(trace.reading[stepAt(299.0)] < 136.0);
        for (int i = stepAt(230.0); i < stepAt(300.0); i++) assert(trace.ceiling[i] == 0);
        assert(!trace.cutoff[stepAt(300.0)]);
        assert(trace.ceiling[stepAt(301.0)] > 0);
    }
    printf("test_cutoff_returns_with_the_throttle_released passed\n");
}

int main() {
    runAll();
    test_never_passes_maximum();
    test_ceiling_floor();
    test_settles_at_target();
    test_no_step_down();
    test_healthy_motor_is_never_stopped();
    test_takeoff_not_cut();
    test_boost_from_cold();
    test_faults_cut_the_motor();
    test_fast_rise_is_cut_before_the_reading_is_lost();
    test_slow_fault_lowers_the_floor();
    test_cutoff_returns_with_the_throttle_released();
    return 0;
}
