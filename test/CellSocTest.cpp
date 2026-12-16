// Host-only unit test for socFromPackMilliVolts. Compile with:
//   c++ -std=c++17 test/CellSocTest.cpp -o "${TMPDIR:-/tmp}/cell_soc_test"
#include <cassert>
#include <cstdint>
#include <iostream>
#include "../src/BatteryMonitor/CellSoc.h"
using namespace std;

void test_full_pack_is_100_at_any_cell_count() {
    assert(socFromPackMilliVolts(58800, 14)  == 100);
    assert(socFromPackMilliVolts(54600, 13)  == 100);
    assert(socFromPackMilliVolts(100800, 24) == 100);
    cout << "test_full_pack_is_100_at_any_cell_count passed\n";
}

void test_same_cell_voltage_same_soc() {
    assert(socFromPackMilliVolts(48100, 13) == 40);  // 3700 mV per cell
    assert(socFromPackMilliVolts(51800, 14) == 40);
    assert(socFromPackMilliVolts(88800, 24) == 40);
    cout << "test_same_cell_voltage_same_soc passed\n";
}

void test_edges() {
    assert(socFromPackMilliVolts(60000, 24)  == 0);    // 2500 mV
    assert(socFromPackMilliVolts(120000, 24) == 100);  // above the curve
    assert(socFromPackMilliVolts(58800, 0)   == 0);
    cout << "test_edges passed\n";
}

int main() {
    test_full_pack_is_100_at_any_cell_count();
    test_same_cell_voltage_same_soc();
    test_edges();
    cout << "CellSocTest: all passed\n";
    return 0;
}
