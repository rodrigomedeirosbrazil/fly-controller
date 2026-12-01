// test/LongRestCorrectionTest.cpp
// Host-only unit test for longRestShouldCorrectUp. Compile with:
//   c++ -std=c++17 test/LongRestCorrectionTest.cpp -o "${TMPDIR:-/tmp}/long_rest"
#include <cassert>
#include <cstdint>
#include <iostream>
#include "../src/BatteryMonitor/LongRestCorrection.h"
using namespace std;

static const uint32_t USABLE = 54000;

void test_gross_gap_corrects() {
    assert(longRestShouldCorrectUp(0, 47520, USABLE));
    cout << "PASS: gross gap corrects\n";
}

void test_recovery_gap_below_threshold_ignored() {
    assert(!longRestShouldCorrectUp(32400, 37800, USABLE));
    cout << "PASS: normal voltage recovery is not corrected\n";
}

void test_threshold_inclusive() {
    assert(longRestShouldCorrectUp(10000, 10000 + 10800, USABLE));
    assert(!longRestShouldCorrectUp(10000, 10000 + 10799, USABLE));
    cout << "PASS: threshold inclusive\n";
}

void test_voltage_lower_never_corrects() {
    assert(!longRestShouldCorrectUp(40000, 10000, USABLE));
    assert(!longRestShouldCorrectUp(40000, 40000, USABLE));
    cout << "PASS: lower voltage never corrects\n";
}

void test_zero_capacity() {
    assert(!longRestShouldCorrectUp(0, 47520, 0));
    cout << "PASS: zero capacity\n";
}

int main() {
    test_gross_gap_corrects();
    test_recovery_gap_below_threshold_ignored();
    test_threshold_inclusive();
    test_voltage_lower_never_corrects();
    test_zero_capacity();
    cout << "All LongRestCorrection tests passed\n";
    return 0;
}
