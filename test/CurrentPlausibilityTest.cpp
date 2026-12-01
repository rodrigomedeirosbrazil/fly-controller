// Host test for src/Telemetry/CurrentPlausibility.h.
// Build: c++ -std=c++17 test/CurrentPlausibilityTest.cpp -o /tmp/cur_plaus && /tmp/cur_plaus
#include <cassert>
#include <cstdint>
#include <iostream>
using namespace std;

#include "../src/Telemetry/CurrentPlausibility.h"

int main() {
    {   // test_magnitude_of_negative
        uint32_t ma = 1;
        assert(currentMagnitudeMa(-50000, &ma));
        assert(ma == 50000);
        cout << "PASS: test_magnitude_of_negative\n";
    }
    {   // test_int32_min_rejected
        uint32_t ma = 1;
        assert(!currentMagnitudeMa((int64_t)INT32_MIN, &ma));
        assert(ma == 0);
        cout << "PASS: test_int32_min_rejected\n";
    }
    {   // test_limit_is_inclusive
        uint32_t ma = 0;
        assert(currentMagnitudeMa(1000000, &ma));
        assert(ma == 1000000);
        assert(!currentMagnitudeMa(1000001, &ma));
        assert(!currentMagnitudeMa(-1000001, &ma));
        cout << "PASS: test_limit_is_inclusive\n";
    }
    {   // test_high_real_current_passes
        BatteryCurrentSelection s = selectBatteryCurrentMa(300000, false, 0);
        assert(s.ma == 300000 && !s.implausible);
        cout << "PASS: test_high_real_current_passes\n";
    }
    {   // test_backend_implausible_no_bms_fallthrough
        BatteryCurrentSelection s = selectBatteryCurrentMa(0xFFFFFFF0u, true, -20000);
        assert(s.ma == 0 && s.implausible);
        cout << "PASS: test_backend_implausible_no_bms_fallthrough\n";
    }
    {   // test_backend_zero_uses_bms
        BatteryCurrentSelection a = selectBatteryCurrentMa(0, true, -20000);
        assert(a.ma == 20000 && !a.implausible);
        BatteryCurrentSelection b = selectBatteryCurrentMa(0, false, -20000);
        assert(b.ma == 0 && !b.implausible);
        cout << "PASS: test_backend_zero_uses_bms\n";
    }
    {   // test_bms_implausible
        BatteryCurrentSelection a = selectBatteryCurrentMa(0, true, INT32_MIN);
        assert(a.ma == 0 && a.implausible);
        BatteryCurrentSelection b = selectBatteryCurrentMa(0, true, 2000000);
        assert(b.ma == 0 && b.implausible);
        cout << "PASS: test_bms_implausible\n";
    }
    {   // test_counter_counts_episodes
        CurrentRejectCounter c;
        const bool seq[] = {false, true, true, true, false, true};
        for (bool v : seq) c.observe(v);
        assert(c.count() == 2);
        cout << "PASS: test_counter_counts_episodes\n";
    }
    cout << "\nAll CurrentPlausibility tests passed.\n";
    return 0;
}
