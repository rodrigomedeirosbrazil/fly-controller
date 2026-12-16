// test/BatteryRecalibrationLogicTest.cpp
// Host-only unit test for BatteryRecalibrationLogic. Compile with:
//   c++ -std=c++17 test/BatteryRecalibrationLogicTest.cpp -o "${TMPDIR:-/tmp}/battery_recal_test"
#include <cassert>
#include <cstdint>
#include <iostream>
#include "../src/BatteryMonitor/BatteryRecalibrationLogic.h"
using namespace std;

static const uint32_t STEP_MS = 100;

struct Sim {
    BatteryRecalibrationLogic l;
    BatteryRecalibrationInput in;
    uint32_t startMs;
    BatteryRecalibration last = BatteryRecalibration::None;
    int longRests = 0;      // LongRest events seen, all runs
    uint32_t lastAtMs = 0;  // ms since the start of the most recent run() that fired

    Sim(uint32_t start = 0) : startMs(start) {
        in.nowMs = start;
        in.motorRunning = false;
        in.voltageValid = true;
        in.voltageMv = 50000;
    }

    // Ticks for durationMs; returns the first non-None result (None if nothing
    // fired) and records when, relative to the start of this run.
    BatteryRecalibration run(uint32_t durationMs) {
        BatteryRecalibration first = BatteryRecalibration::None;
        const uint32_t from = in.nowMs;
        for (uint32_t t = 0; t < durationMs; t += STEP_MS) {
            const BatteryRecalibration r = l.tick(in);
            if (r == BatteryRecalibration::LongRest) { longRests++; if (first == BatteryRecalibration::None) { first = r; lastAtMs = in.nowMs - from; } in.nowMs += STEP_MS; continue; }
            if (r != BatteryRecalibration::None && first == BatteryRecalibration::None) {
                first = r;
                lastAtMs = in.nowMs - from;
            }
            in.nowMs += STEP_MS;
        }
        last = first;
        return first;
    }
};

static Sim bootedSim() {
    Sim s;
    assert(s.run(3000) == BatteryRecalibration::Boot);
    return s;
}

void test_boot_fires_after_two_seconds_quiet() {
    Sim s;
    assert(s.l.bootPending());
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    assert(!s.l.bootPending());
    cout << "PASS: boot fires after 2 s quiet\n";
}

void test_boot_fires_only_once() {
    Sim s = bootedSim();
    assert(s.run(250000) == BatteryRecalibration::None);   // below the 5 min LongRest
    cout << "PASS: boot fires only once, stop event consumed\n";
}

void test_boot_waits_for_valid_voltage() {
    Sim s;
    s.in.voltageValid = false;
    assert(s.run(60000) == BatteryRecalibration::None);
    assert(s.l.bootPending());
    s.in.voltageValid = true;
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: boot waits for a valid voltage\n";
}

void test_boot_waits_while_motor_running() {
    Sim s;
    s.in.motorRunning = true;
    assert(s.run(300000) == BatteryRecalibration::None);   // motor running: not quiet
    assert(s.l.bootPending());
    s.in.motorRunning = false;
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: boot waits while the motor runs\n";
}

void test_rest_fires_after_thirty_seconds_stopped() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    assert(s.run(60000) == BatteryRecalibration::None);
    s.in.motorRunning = false;
    assert(s.run(40000) == BatteryRecalibration::Rest);
    assert(s.lastAtMs >= BATTERY_REST_SETTLE_MS - 100 && s.lastAtMs <= BATTERY_REST_SETTLE_MS + 100);
    cout << "PASS: rest fires 30 s after the stop\n";
}

void test_rest_fires_once_per_stop() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    s.run(60000);
    s.in.motorRunning = false;
    assert(s.run(40000) == BatteryRecalibration::Rest);
    assert(s.run(250000) == BatteryRecalibration::None);   // below the 5 min LongRest
    cout << "PASS: rest fires once per stop\n";
}

void test_rest_rearms_after_motor_runs() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    s.run(60000);
    s.in.motorRunning = false;
    assert(s.run(40000) == BatteryRecalibration::Rest);
    s.in.motorRunning = true;
    assert(s.run(1000) == BatteryRecalibration::None);
    s.in.motorRunning = false;
    assert(s.run(40000) == BatteryRecalibration::Rest);
    assert(s.lastAtMs >= BATTERY_REST_SETTLE_MS - 100 && s.lastAtMs <= BATTERY_REST_SETTLE_MS + 100);
    cout << "PASS: rest re-arms after the motor runs\n";
}

void test_motor_blip_restarts_rest_wait() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    s.run(60000);
    s.in.motorRunning = false;
    assert(s.run(20000) == BatteryRecalibration::None);
    s.in.motorRunning = true;
    assert(s.run(1000) == BatteryRecalibration::None);
    s.in.motorRunning = false;
    assert(s.run(29000) == BatteryRecalibration::None);   // not early
    assert(s.run(2000) == BatteryRecalibration::Rest);
    cout << "PASS: a motor blip restarts the rest wait\n";
}

void test_invalid_voltage_restarts_rest_wait() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    s.run(60000);
    s.in.motorRunning = false;
    assert(s.run(20000) == BatteryRecalibration::None);
    s.in.voltageValid = false;
    assert(s.run(1000) == BatteryRecalibration::None);
    s.in.voltageValid = true;
    assert(s.run(29000) == BatteryRecalibration::None);   // not early
    assert(s.run(2000) == BatteryRecalibration::Rest);
    cout << "PASS: an invalid voltage restarts the rest wait\n";
}

void test_millis_rollover() {
    Sim s(0xFFFFFFFFu - 1000);
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: millis() rollover\n";
}

void test_boot_noise_inside_band_fires_at_2s() {
    Sim s;
    BatteryRecalibration r = BatteryRecalibration::None;
    uint32_t at = 0;
    for (uint32_t t = 0; t < 5000 && r == BatteryRecalibration::None; t += STEP_MS) {
        s.in.voltageMv = ((t / STEP_MS) % 2) ? 50100 : 49900;
        r = s.l.tick(s.in);
        at = t;
        s.in.nowMs += STEP_MS;
    }
    assert(r == BatteryRecalibration::Boot);
    assert(at >= BATTERY_BOOT_SETTLE_MS && at < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: boot noise inside the band fires at 2 s\n";
}

void test_boot_waits_for_ramp() {
    Sim s;
    uint16_t mv = 48000;
    const uint32_t flatAt = 2500;   // last voltage step; flat from here on
    BatteryRecalibration r = BatteryRecalibration::None;
    uint32_t at = 0;
    for (uint32_t t = 0; t < 10000 && r == BatteryRecalibration::None; t += STEP_MS) {
        if (t < 3000 && t % 500 == 0) mv += 500;
        s.in.voltageMv = mv;
        r = s.l.tick(s.in);
        at = t;
        s.in.nowMs += STEP_MS;
    }
    assert(r == BatteryRecalibration::Boot);
    assert(at >= flatAt + BATTERY_BOOT_SETTLE_MS - STEP_MS && at <= flatAt + BATTERY_BOOT_SETTLE_MS + STEP_MS);
    cout << "PASS: boot waits for the ramp\n";
}

void test_boot_max_wait() {
    Sim s;
    BatteryRecalibration r = BatteryRecalibration::None;
    uint32_t at = 0;
    for (uint32_t t = 0; t < 20000 && r == BatteryRecalibration::None; t += STEP_MS) {
        s.in.voltageMv = ((t / STEP_MS) % 2) ? 50300 : 49700;
        r = s.l.tick(s.in);
        at = t;
        s.in.nowMs += STEP_MS;
    }
    assert(r == BatteryRecalibration::Boot);
    assert(at == BATTERY_BOOT_MAX_WAIT_MS);
    cout << "PASS: boot max wait\n";
}

void test_boot_max_wait_restarts_on_motor() {
    Sim s;
    BatteryRecalibration r = BatteryRecalibration::None;
    uint32_t blipEnd = 6100, at = 0;
    for (uint32_t t = 0; t < 30000 && r == BatteryRecalibration::None; t += STEP_MS) {
        s.in.motorRunning = (t >= 6000 && t < blipEnd);
        s.in.voltageMv = ((t / STEP_MS) % 2) ? 50300 : 49700;
        r = s.l.tick(s.in);
        at = t;
        s.in.nowMs += STEP_MS;
    }
    assert(r == BatteryRecalibration::Boot);
    assert(at == blipEnd + BATTERY_BOOT_MAX_WAIT_MS);
    cout << "PASS: boot max wait restarts on a motor blip\n";
}

void test_long_rest_repeats() {
    Sim s = bootedSim();
    s.longRests = 0;
    assert(s.run(960000) == BatteryRecalibration::LongRest);
    assert(s.longRests == 3);
    cout << "PASS: long rest repeats\n";
}

void test_long_rest_after_flight() {
    Sim s = bootedSim();
    s.in.motorRunning = true;
    s.run(60000);
    s.in.motorRunning = false;
    assert(s.run(40000) == BatteryRecalibration::Rest);
    s.longRests = 0;
    assert(s.run(300000) == BatteryRecalibration::LongRest);
    assert(s.longRests == 1);
    cout << "PASS: long rest after a flight\n";
}

void test_long_rest_restarts_on_invalid_voltage() {
    Sim s = bootedSim();
    s.longRests = 0;
    assert(s.run(200000) == BatteryRecalibration::None);
    s.in.voltageValid = false;
    assert(s.run(10000) == BatteryRecalibration::None);
    s.in.voltageValid = true;
    assert(s.run(290000) == BatteryRecalibration::None);   // not 300 s from the start
    assert(s.run(20000) == BatteryRecalibration::LongRest);
    assert(s.longRests == 1);
    cout << "PASS: long rest restarts on an invalid voltage\n";
}

void test_long_rest_rollover() {
    Sim s(0xFFFFFFFFu - 100000);
    s.run(3000);
    s.longRests = 0;
    assert(s.run(300000) == BatteryRecalibration::LongRest);
    assert(s.longRests == 1);
    cout << "PASS: long rest millis() rollover\n";
}

void test_boot_above_16_bits() {
    Sim s;
    s.in.voltageMv = 100800;
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: boot at a voltage above 16 bits\n";
}

void test_boot_spread_of_65536_is_not_zero() {
    Sim s;
    s.in.voltageMv = 30000;
    assert(s.run(100) == BatteryRecalibration::None);
    s.in.voltageMv = 95536;   // spread 65536, which is 0 in 16 bits
    assert(s.run(2000) == BatteryRecalibration::None);
    cout << "PASS: boot spread of 65536 mV breaks stability\n";
}

void test_reset_rearms_boot() {
    Sim s = bootedSim();
    s.l.reset();
    assert(s.l.bootPending());
    assert(s.run(5000) == BatteryRecalibration::Boot);
    assert(s.lastAtMs >= BATTERY_BOOT_SETTLE_MS && s.lastAtMs < BATTERY_BOOT_SETTLE_MS + 100);
    cout << "PASS: reset re-arms the boot calibration\n";
}

int main() {
    test_boot_fires_after_two_seconds_quiet();
    test_boot_fires_only_once();
    test_boot_waits_for_valid_voltage();
    test_boot_waits_while_motor_running();
    test_rest_fires_after_thirty_seconds_stopped();
    test_rest_fires_once_per_stop();
    test_rest_rearms_after_motor_runs();
    test_motor_blip_restarts_rest_wait();
    test_invalid_voltage_restarts_rest_wait();
    test_millis_rollover();
    test_boot_noise_inside_band_fires_at_2s();
    test_boot_waits_for_ramp();
    test_boot_max_wait();
    test_boot_max_wait_restarts_on_motor();
    test_long_rest_repeats();
    test_long_rest_after_flight();
    test_long_rest_restarts_on_invalid_voltage();
    test_long_rest_rollover();
    test_boot_above_16_bits();
    test_boot_spread_of_65536_is_not_zero();
    test_reset_rearms_boot();
    cout << "All BatteryRecalibrationLogic tests passed\n";
    return 0;
}
