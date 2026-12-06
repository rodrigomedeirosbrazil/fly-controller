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
    assert(firstCut >= 46 && firstCut <= 52);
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
    // No history: rate 0, e = 106 - 108 < 0, ref >= 20: activates from ref + headroom.
    assert(step(c, t, 108, 70) == 73);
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
    // No history: rate 0, e = 106 - 108 < 0, ref 70 >= 20 -> seeds at 73.
    assert(step(c, 0, 108, 70) == 73);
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

int main() {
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
