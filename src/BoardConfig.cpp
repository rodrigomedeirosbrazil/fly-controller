#include "BoardConfig.h"
#include "config_controller.h"

#if IS_XAG
// XAG: no current sensor, ESC wake-up, battery limit, 18Ah, 80/70°C ESC, 75 A reference
static const BoardConfig s_config = {
    false, {
        // XAG: no soft-start ramp (removed 2026-11-28); only the ESC wake-up: 1.2 s at 5%, then
        // straight to the demand (ramp top = wake level, so Starting releases on the first tick
        // after the wait). Bench 2026-11-28 (no prop): the ESC moves the motor 0.93-1.05 s after
        // the first pulse above the minimum, at 5% (~1174 us) or 1300 us alike, so 1.2 s lets the
        // motor start gently before the pilot's demand applies (was 1.5 s). Coast stop.
        // Decel 2 s full to minimum (bench 2026-11-28: 1 s was not noticeable; protects the ESC
        // more against regen from full throttle). Provisional, see spec section 8.
        true, 1200, 50000, 50000, 0,
        false, 0, 0,
        0, 500000,
        false, 0, 800
    }, true,
    18000, 80000, 70000,
    75,
    THERMAL_LIMIT_PARAMS_EXTERNAL_NTC
};
#elif IS_TMOTOR
// Tmotor: current via CAN, no soft start, 18Ah, 110/80°C ESC, 90 A reference
static const BoardConfig s_config = {
    true, {
        // T-Motor: no soft start (removed 2026-11-28), direct tracking; no running offset (15% on
        // the bench 2026-11-28 jumped and kept the motor turning on a rest reading that drifted
        // above the release point). Provisional, see spec section 8.
        false, 0, 0, 0, 0,
        false, 0, 0,
        0, 1000000,
        true, 500, 3000
    }, true,
    18000, 110000, 80000,
    90,
    THERMAL_LIMIT_PARAMS_IN_WINDING
};
#elif IS_HOBBYWING
// Hobbywing: current via CAN, no soft start, 60Ah, 110/80°C ESC, 90 A reference
static const BoardConfig s_config = {
    true, {
        // Hobbywing: no soft start, direct tracking. Provisional, see spec section 8.
        false, 0, 0, 0, 0,
        false, 0, 0,
        0, 1000000,
        true, 500, 3000
    }, true,
    60000, 110000, 80000,
    90,
    THERMAL_LIMIT_PARAMS_EXTERNAL_NTC
};
#else
static const BoardConfig s_config = {
    false, {
        false, 0, 0, 0, 0,
        false, 0, 0,
        0, 1000000,
        false, 0, 800
    }, false,
    18000, 110000, 80000,
    90,
    THERMAL_LIMIT_PARAMS_EXTERNAL_NTC
};
#endif

const BoardConfig& getBoardConfig() {
    return s_config;
}
