#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
#include "../src/Power/ThermalHoldController.h"
using namespace std;

static uint8_t step(ThermalHoldController& c, uint32_t t, int tempC, int ref,
                    bool protecting = true, int maxC = 110) {
    ThermalHoldInput in{t, tempC * 1000, protecting, maxC * 1000, static_cast<uint8_t>(ref)};
    return c.update(in);
}

void test_inactive_returns_100() {
    ThermalHoldController c;
    for (int i = 0; i < 20; i++) assert(step(c, i * 500, 50, 90) == 100);
    assert(!c.isActive());
    cout << "PASS test_inactive_returns_100" << endl;
}

void test_backstop_activation_from_reference() {
    ThermalHoldController c;
    uint32_t t = 0;
    for (int i = 0; i < 10; i++, t += 500) assert(step(c, t, 100, 60) == 100);
    assert(step(c, t, 110, 60) == 58);
    assert(c.isActive());
    cout << "PASS test_backstop_activation_from_reference" << endl;
}

void test_predictive_activation() {
    ThermalHoldController c;
    uint32_t t = 0;
    int firstCut = -1;
    uint8_t firstVal = 100;
    for (int i = 0; i < 100 && firstCut < 0; i++, t += 500) {
        int temp = 30 + i;
        uint8_t v = step(c, t, temp, 80);
        if (v != 100) { firstCut = temp; firstVal = v; }
    }
    // 2 C/s: the rate needs 11.5 s of history (23 samples), reached at 53 C,
    // where 53 + 30 * 2 = 113 C is past target + 3.
    assert(firstCut >= 53 && firstCut <= 55);
    assert(firstVal <= 83);
    cout << "PASS test_predictive_activation" << endl;
}

void test_no_activation_near_idle() {
    ThermalHoldController c;
    uint32_t t = 0;
    uint8_t first = 100;
    for (int i = 0; i < 100; i++, t += 500) {
        int temp = 30 + i;
        uint8_t v = step(c, t, temp, 10);
        if (temp < 110) assert(v == 100);
        else { first = v; break; }
    }
    assert(first <= 13);
    cout << "PASS test_no_activation_near_idle" << endl;
}

void test_down_slew_10_pct_per_s() {
    ThermalHoldController c;
    uint32_t t = 0;
    int prev = step(c, t, 125, 80);
    assert(prev == 83);  // seed, dt 0 on the first call
    while (prev > 0) {
        t += 500;
        int v = step(c, t, 125, 80);
        assert(v == (prev >= 5 ? prev - 5 : 0));
        prev = v;
    }
    cout << "PASS test_down_slew_10_pct_per_s" << endl;
}

void test_up_slew_2_pct_per_s_while_restricting() {
    ThermalHoldController c;
    uint32_t t = 0;
    int v = 100;
    while (v > 40) { v = step(c, t, 125, 90); t += 500; }
    int prev = v;
    bool released = false;
    for (int i = 0; i < 200; i++, t += 500) {
        v = step(c, t, 90, 90);
        if (v == 100) { assert(prev >= 93 - 1); released = true; break; }
        assert(v - prev <= 1);
        assert(v >= prev);
        prev = v;
    }
    assert(released);
    assert(!c.isActive());
    cout << "PASS test_up_slew_2_pct_per_s_while_restricting" << endl;
}

void test_no_jump_after_cut_when_pilot_returns() {
    ThermalHoldController c;
    uint32_t t = 0;
    int v = 100;
    while (v > 50) { v = step(c, t, 125, 90); t += 500; }
    int prev = v;
    for (int i = 0; i < 10; i++, t += 500) {  // pilot at 10 % for 5 s
        v = step(c, t, 100, 10);
        assert(v - prev <= 1);
        prev = v;
    }
    for (int i = 0; i < 40; i++, t += 500) {  // pilot pushes again
        v = step(c, t, 100, 90);
        if (v == 100) break;
        assert(v - prev <= 1);
        prev = v;
    }
    cout << "PASS test_no_jump_after_cut_when_pilot_returns" << endl;
}

void test_sensor_loss_releases_slowly() {
    ThermalHoldController c;
    uint32_t t = 0;
    int v = 100;
    while (v > 50) { v = step(c, t, 125, 90); t += 500; }
    int prev = v;
    for (int i = 0; i < 10; i++, t += 500) {
        v = step(c, t, 125, 90, false);
        assert(v == prev + 1);
        prev = v;
    }
    // Sensor returns mid-climb at 104 C: resumes from the applied value.
    v = step(c, t, 104, 90, true);
    assert(v >= prev - 1 && v <= prev + 1);
    t += 500;
    // Lose it again and climb to 100.
    int n = 0;
    while (c.isActive() && n < 400) { v = step(c, t, 104, 90, false); t += 500; n++; }
    assert(v == 100 && !c.isActive());
    cout << "PASS test_sensor_loss_releases_slowly" << endl;
}

void test_protection_flap_resumes_from_applied() {
    ThermalHoldController c;
    uint32_t t = 0;
    int v = 100;
    while (v > 60) { v = step(c, t, 125, 90); t += 500; }
    int prev = v;
    for (int cycle = 0; cycle < 10; cycle++) {
        for (int i = 0; i < 3; i++, t += 500) {
            v = step(c, t, 104, 90, false);
            if (!c.isActive()) { v = 100; }
            assert(v - prev <= 1 || v == 100);
            prev = v;
        }
        for (int i = 0; i < 3; i++, t += 500) {
            v = step(c, t, 104, 90, true);
            if (!c.isActive() && v == 100) { prev = v; continue; }
            assert(prev - v <= 5);
            assert(v - prev <= 1 || prev == 100);
            prev = v;
        }
    }
    cout << "PASS test_protection_flap_resumes_from_applied" << endl;
}

void test_long_gap_is_clamped() {
    ThermalHoldController d;
    d.update({0, 125000, true, 110000, 57});  // seed 60, dt 0
    assert(d.isActive());
    assert(d.update({10000, 125000, true, 110000, 57}) == 50);  // only 1 s of slew
    cout << "PASS test_long_gap_is_clamped" << endl;
}

void test_millis_rollover() {
    ThermalHoldController c;
    uint32_t t = 0xFFFFFFFFu - 1200;
    int prev = step(c, t, 125, 80);
    assert(prev == 83);  // seed, dt 0 on the first call
    while (prev > 0) {
        t += 500;
        int v = step(c, t, 125, 80);
        assert(v == (prev >= 5 ? prev - 5 : 0));
        prev = v;
    }
    cout << "PASS test_millis_rollover" << endl;
}

void test_reset_clears_state() {
    ThermalHoldController c;
    step(c, 0, 125, 80);
    assert(c.isActive());
    c.reset();
    assert(!c.isActive());
    uint32_t t = 100000;
    for (int i = 0; i < 6; i++, t += 500) assert(step(c, t, 105, 80) == 100);
    assert(!c.isActive());
    cout << "PASS test_reset_clears_state" << endl;
}

void test_rearm_hot_starts_from_throttle() {
    ThermalHoldController c;
    uint32_t t = 0;
    step(c, t, 125, 80);
    assert(c.isActive());
    for (int i = 0; i < 40; i++) { t += 500; step(c, t, 111, 80); }
    assert(step(c, t + 500, 111, 80) <= 30);
    c.reset();
    assert(!c.isActive());
    t += 10000;
    // Hot at the maximum on re-arm: the backstop activates from ref + headroom
    // (108 would no longer do it: predictive activation needs target + 3).
    assert(step(c, t, 110, 70) == 73);
    assert(c.isActive());
    t += 500;
    assert(step(c, t, 111, 70) == 68);
    t += 500;
    assert(step(c, t, 111, 70) == 63);
    cout << "PASS test_rearm_hot_starts_from_throttle" << endl;
}

// Activated just above the pilot (seed = reference + headroom, integrator =
// seed), then the temperature sits under target: the release condition holds
// at once. The ceiling must stay reported (below 100 %) for the 10 s release
// hold, then go to 100 % and stay there.
static uint32_t activateAt73(ThermalHoldController& c) {
    // At the maximum the backstop seeds at ref 70 + 3 (dt 0 on the first call).
    assert(step(c, 0, 110, 70) == 73);
    assert(c.isActive());
    return 0;
}

void test_release_waits_hold_time() {
    ThermalHoldController c;
    uint32_t t = activateAt73(c) + 500;
    const uint32_t start = 0;
    uint32_t releasedAt = 0;
    for (int i = 0; i < 80; i++, t += 500) {
        uint8_t v = step(c, t, 104, 70);
        if (v == 100) { releasedAt = t; break; }
        assert(c.isActive());
        assert(v >= 73 && v < 80);
    }
    assert(releasedAt != 0);
    assert(releasedAt - start >= THERMAL_HOLD_RELEASE_HOLD_MS);
    assert(releasedAt - start <= THERMAL_HOLD_RELEASE_HOLD_MS + 1000);
    assert(!c.isActive());
    for (int i = 0; i < 20; i++, t += 500) assert(step(c, t, 104, 70) == 100);
    cout << "PASS test_release_waits_hold_time" << endl;
}

// The pilot pushing above the ceiling during the hold restarts it: release
// needs a fresh 10 s of not restricting after the pilot backs off again.
void test_restricting_restarts_release_hold() {
    ThermalHoldController c;
    uint32_t t = activateAt73(c) + 500;
    for (int i = 0; i < 16; i++, t += 500) assert(step(c, t, 104, 70) < 100);  // 8 s held
    assert(step(c, t, 104, 100) < 100);  // pilot pushes: restricted
    t += 500;
    const uint32_t backOff = t;
    uint32_t releasedAt = 0;
    for (int i = 0; i < 80; i++, t += 500) {
        if (step(c, t, 104, 70) == 100) { releasedAt = t; break; }
    }
    assert(releasedAt != 0);
    // The step at backOff is the first one counted (dt 500 ms).
    assert(releasedAt - backOff >= THERMAL_HOLD_RELEASE_HOLD_MS - 500);
    cout << "PASS test_restricting_restarts_release_hold" << endl;
}

// Flight 2026-12-06: with the pilot just under the ceiling and the
// temperature wandering around the target, the ceiling flicked 100 <-> ~65
// every few seconds (release, then re-activation 2-8 s later). Temperature
// alternating 3 s under / 3 s over target must not toggle it.
void test_no_flicker_around_target() {
    ThermalHoldController c;
    uint32_t t = activateAt73(c) + 500;
    int toggles = 0, prev = 73;
    for (int i = 0; i < 120; i++, t += 500) {
        int tempC = (i / 6) % 2 == 0 ? 104 : 107;
        int v = step(c, t, tempC, 70);
        if ((v == 100) != (prev == 100)) toggles++;
        prev = v;
    }
    assert(toggles == 0);
    cout << "PASS test_no_flicker_around_target" << endl;
}

// Builds a rate history (`stepC` per 500 ms) below the activation reference,
// so the controller stays inactive, up to `untilC`. Returns the next timestamp.
static uint32_t rampInactive(ThermalHoldController& c, int fromC, int untilC, int maxC,
                             int stepC = 1) {
    uint32_t t = 0;
    for (int temp = fromC; temp < untilC; temp += stepC, t += 500) {
        assert(step(c, t, temp, 10, true, maxC) == 100);  // ref 10 < 20: no predictive cut
    }
    return t;
}

// Flight 2026-12-11 (T-Motor, max 140): a 3 C/s takeoff rise at 67 C
// predicted 157-174 C and the ceiling fell at 10 %/s to 32 % with the pilot
// at 56 %, while the motor peaked at 131 C. Far from the maximum the cut
// falls at THERMAL_HOLD_FAR_DOWN_PCT_PER_S instead.
void test_far_from_max_down_slew_3_pct_per_s() {
    ThermalHoldController c;
    uint32_t t = rampInactive(c, 20, 70, 140, 2);  // 4 C/s for 12.5 s: predicts 190 C
    int temp = 70;
    int prev = step(c, t, temp, 80, true, 140);
    assert(c.isActive());
    assert(prev <= 83);
    for (int i = 0; i < 8; i++) {
        t += 500;
        temp++;  // still rising, 78 C at most: more than 40 C under 140
        int v = step(c, t, temp, 80, true, 140);
        assert(v <= prev);
        assert(prev - v <= 2);  // 1.5 points per 500 ms, rounded
        prev = v;
    }
    // Seed 83, then 9 steps of 1.5 points: 69.5, reported 70.
    assert(prev >= 70 && prev <= 72);
    cout << "PASS test_far_from_max_down_slew_3_pct_per_s" << endl;
}

// Within 40 C of the maximum the predictive cut keeps 10 %/s.
void test_near_max_down_slew_10_pct_per_s() {
    ThermalHoldController c;
    uint32_t t = rampInactive(c, 60, 90, 110);  // 15 s of history
    int temp = 90;
    int prev = step(c, t, temp, 80, true, 110);
    assert(c.isActive());
    assert(prev == 78);  // seed 83, then one 500 ms step at 10 %/s
    for (int i = 0; i < 6; i++) {
        t += 500;
        temp++;  // 96 C at most, under 110
        int v = step(c, t, temp, 80, true, 110);
        assert(v == prev - 5);
        prev = v;
    }
    cout << "PASS test_near_max_down_slew_10_pct_per_s" << endl;
}

// Flight 2026-12-11: after each release the predicted temperature (+-6 C of
// noise from integer readings) crossed the target again 2-3 s later and the
// ceiling re-activated six times. Predictive activation needs the prediction
// THERMAL_HOLD_ACTIVATION_HYST_MC above the target.
void test_predictive_activation_needs_hysteresis() {
    // Steady readings: rate 0, predicted = reading, target 106.
    for (int tempC : {107, 108, 109}) {  // 109 is not past target + 3 either
        ThermalHoldController c;
        for (int i = 0; i < 40; i++) assert(step(c, i * 500, tempC, 70) == 100);
        assert(!c.isActive());
    }
    ThermalHoldController c;  // the backstop at the maximum still fires
    assert(step(c, 0, 110, 70) == 73);
    assert(c.isActive());
    cout << "PASS test_predictive_activation_needs_hysteresis" << endl;
}

// The rise rate needs THERMAL_HOLD_RATE_WINDOW_MS (12 s) of history: a ramp
// that started 10 s ago has no rate yet and cannot cut predictively.
void test_rate_needs_12_s_of_history() {
    ThermalHoldController c;
    uint32_t t = 0;
    int temp = 40;
    // 2 C/s predicts 60 C over the reading: past 106 + 3 from 50 C on.
    for (; t <= 11000; t += 500, temp++) assert(step(c, t, temp, 80) == 100);
    bool cut = false;
    for (int i = 0; i < 4 && !cut; i++, t += 500, temp++) cut = step(c, t, temp, 80) < 100;
    assert(cut);
    cout << "PASS test_rate_needs_12_s_of_history" << endl;
}

int main() {
    test_far_from_max_down_slew_3_pct_per_s();
    test_near_max_down_slew_10_pct_per_s();
    test_predictive_activation_needs_hysteresis();
    test_rate_needs_12_s_of_history();
    test_inactive_returns_100();
    test_backstop_activation_from_reference();
    test_predictive_activation();
    test_no_activation_near_idle();
    test_down_slew_10_pct_per_s();
    test_up_slew_2_pct_per_s_while_restricting();
    test_no_jump_after_cut_when_pilot_returns();
    test_sensor_loss_releases_slowly();
    test_protection_flap_resumes_from_applied();
    test_long_gap_is_clamped();
    test_millis_rollover();
    test_reset_clears_state();
    test_rearm_hot_starts_from_throttle();
    test_release_waits_hold_time();
    test_restricting_restarts_release_hold();
    test_no_flicker_around_target();
    return 0;
}
