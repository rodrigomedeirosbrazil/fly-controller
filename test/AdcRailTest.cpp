// test/AdcRailTest.cpp
#include <cassert>
#include <iostream>
#include "../src/Sensors/AdcRail.h"
#include "../src/ADS1115/SensorReadingValidity.h"
using namespace std;

void test_full_scale_is_railed() {
    assert(isAdcRailed(4095));
    assert(isAdcRailed(ADC_RAIL_MIN_COUNT));
    assert(!isAdcRailed(ADC_RAIL_MIN_COUNT - 1));
    cout << "PASS: full-scale counts are railed\n";
}

void test_factory_ratio_railed_reading_is_in_band_but_rejected() {
    // 4.096 V x 23.13 = 94.7 V: inside the 5-115 V band, so only the rail check catches it.
    int mv = (int)(4.096 * 23.13 * 1000.0);
    SensorReadingValidity v;
    assert(v.isValid(mv, 5000, 115000));
    assert(isAdcRailed(4095));
    cout << "PASS: railed 14S divider reading passes the band but is caught by the rail check\n";
}

void test_real_pack_voltages_are_not_railed() {
    // 14S full (58.8 V) at ratio 23.13: about 2.54 V, count ~2540.
    assert(!isAdcRailed(2540));
    // 26S full (109 V) at ratio 37 with a 3.3 V ref: about 2.95 V, count ~3660.
    assert(!isAdcRailed(3660));
    cout << "PASS: real pack voltages are not railed\n";
}

int main() {
    test_full_scale_is_railed();
    test_factory_ratio_railed_reading_is_in_band_but_rejected();
    test_real_pack_voltages_are_not_railed();
    return 0;
}
