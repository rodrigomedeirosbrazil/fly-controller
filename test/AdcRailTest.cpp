// test/AdcRailTest.cpp
#include <cassert>
#include <iostream>
#include "../src/Sensors/AdcRail.h"
#include "../src/ADS1115/SensorReadingValidity.h"
using namespace std;

void test_input_clamped_at_the_supply_is_railed() {
    assert(isAdcRailed(3.3));
    assert(isAdcRailed(3.6));    // supply plus the input protection diode
    assert(isAdcRailed(4.096));
    cout << "PASS: an input at the 3.3 V supply is railed\n";
}

void test_railed_14s_divider_is_in_band_but_rejected() {
    // 3.3 V x 23.13 = 76.3 V: inside the 5-115 V band, so only the rail check
    // catches it. Same reading for a 24S pack on the unmodified v4 divider.
    const int mv = (int)(3.3 * 23.13 * 1000.0);
    SensorReadingValidity v;
    assert(v.isValid(mv, 5000, 115000));
    assert(isAdcRailed(3.3));
    cout << "PASS: a railed 14S divider passes the band but not the rail check\n";
}

void test_real_pack_voltages_are_not_railed() {
    assert(!isAdcRailed(58.8 / 23.13));   // 14S full, factory divider
    assert(!isAdcRailed(100.8 / 36.5));   // 24S full, v4 with 62 k
    assert(!isAdcRailed(109.2 / 37.0));   // 26S full, v5
    assert(!isAdcRailed(115.0 / 36.5));   // top of the valid band
    cout << "PASS: real pack voltages are not railed\n";
}

int main() {
    test_input_clamped_at_the_supply_is_railed();
    test_railed_14s_divider_is_in_band_but_rejected();
    test_real_pack_voltages_are_not_railed();
    return 0;
}
