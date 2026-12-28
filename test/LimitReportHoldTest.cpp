// Compile: g++ -std=c++17 -Wall test/LimitReportHoldTest.cpp -o /tmp/lrh && /tmp/lrh
#include <cassert>
#include <cstdio>
#include "../src/Power/LimitReportHold.h"

static void test_false_before_any_clipping() {
    LimitReportHold h;
    assert(!h.update(false, 0, LIMIT_REPORT_HOLD_MS));
    assert(!h.update(false, 5000, LIMIT_REPORT_HOLD_MS));
    printf("test_false_before_any_clipping passed\n");
}

static void test_true_on_clipping_tick() {
    LimitReportHold h;
    assert(h.update(true, 1000, LIMIT_REPORT_HOLD_MS));
    printf("test_true_on_clipping_tick passed\n");
}

static void test_held_for_hold_time() {
    LimitReportHold h;
    h.update(true, 1000, LIMIT_REPORT_HOLD_MS);
    assert(h.update(false, 1000 + 9999, LIMIT_REPORT_HOLD_MS));
    assert(!h.update(false, 1000 + 10000, LIMIT_REPORT_HOLD_MS));
    printf("test_held_for_hold_time passed\n");
}

static void test_new_clipping_restarts_hold() {
    LimitReportHold h;
    h.update(true, 1000, LIMIT_REPORT_HOLD_MS);
    h.update(true, 8000, LIMIT_REPORT_HOLD_MS);
    assert(h.update(false, 17999, LIMIT_REPORT_HOLD_MS));
    assert(!h.update(false, 18000, LIMIT_REPORT_HOLD_MS));
    printf("test_new_clipping_restarts_hold passed\n");
}

static void test_reset_clears_at_once() {
    LimitReportHold h;
    h.update(true, 1000, LIMIT_REPORT_HOLD_MS);
    h.reset();
    assert(!h.update(false, 1001, LIMIT_REPORT_HOLD_MS));
    printf("test_reset_clears_at_once passed\n");
}

static void test_rollover() {
    LimitReportHold h;
    h.update(true, 0xFFFFFFFFu - 3000u, LIMIT_REPORT_HOLD_MS);
    assert(h.update(false, 2000, LIMIT_REPORT_HOLD_MS));
    assert(!h.update(false, 7001, LIMIT_REPORT_HOLD_MS));
    printf("test_rollover passed\n");
}

int main() {
    test_false_before_any_clipping();
    test_true_on_clipping_tick();
    test_held_for_hold_time();
    test_new_clipping_restarts_hold();
    test_reset_clears_at_once();
    test_rollover();
    return 0;
}
