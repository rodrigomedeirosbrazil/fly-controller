#include <iostream>
#include <cassert>
#include <algorithm>
using namespace std;

// Mocked constants
#define ESC_MIN_PWM 1000
#define ESC_MAX_PWM 2000
#define BATTERY_MIN_VOLTAGE 46200  // millivolts (46.2V)
#define BATTERY_MAX_VOLTAGE 58800  // millivolts (58.8V)

// Mocked dependencies
struct MockCanbus {
    bool ready = true;
    unsigned int batteryVoltageMilliVolts = 50000;  // millivolts (50.0V)
    bool isReady() { return ready; }
    unsigned int getBatteryVoltageMilliVolts() { return batteryVoltageMilliVolts; }
};

struct MockThrottle {
    unsigned int raw = 1000;
    unsigned int min = 1000;
    unsigned int max = 2000;
    unsigned int getThrottleRaw() { return raw; }
    int getThrottlePinMin() { return min; }
    int getThrottlePinMax() { return max; }
};

// Power class (methods copied and adapted)
class Power {
public:
    unsigned long lastPowerCalculationTime;
    unsigned int pwm;
    unsigned int power;
    unsigned int batteryPowerFloor;
    MockCanbus canbus;
    MockThrottle throttle;

    Power() {
        lastPowerCalculationTime = 0;
        pwm = ESC_MIN_PWM;
        power = 100;
        batteryPowerFloor = 100;
    }

    unsigned int getPower() {
        // For test, always recalc
        power = calcPower();
        return power;
    }

    unsigned int calcPower() {
        return calcBatteryLimit();
    }

    unsigned int calcBatteryLimit() {
        if (!canbus.isReady()) {
            return 0;
        }
        const unsigned int STEP_DECREASE = 5;
        if (canbus.getBatteryVoltageMilliVolts() > BATTERY_MIN_VOLTAGE) {
            return batteryPowerFloor;
        }
        if (batteryPowerFloor < STEP_DECREASE) {
            batteryPowerFloor = 0;
            return batteryPowerFloor;
        }
        batteryPowerFloor = batteryPowerFloor - STEP_DECREASE;
        return batteryPowerFloor;
    }

    // Simple map function (like Arduino's)
    static int map(int x, int in_min, int in_max, int out_min, int out_max) {
        if (in_max == in_min) return out_min;
        return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
    }
    static int map(double x, double in_min, double in_max, int out_min, int out_max) {
        if (in_max == in_min) return out_min;
        return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
    }

    static int constrain(int amt, int low, int high) {
        return (amt < low) ? low : ((amt > high) ? high : amt);
    }

    void setBatteryPowerFloor(unsigned int value) { batteryPowerFloor = value; }
};

// Test functions
void test_calcBatteryLimit() {
    Power p;
    p.canbus.ready = false;
    assert(p.calcBatteryLimit() == 0);
    p.canbus.ready = true;
    p.canbus.batteryVoltageMilliVolts = BATTERY_MAX_VOLTAGE; // Above minimum
    p.setBatteryPowerFloor(80);
    std::cout << "[DEBUG] batteryPowerFloor=" << p.batteryPowerFloor << ", calcBatteryLimit()=" << p.calcBatteryLimit() << std::endl;
    assert(p.calcBatteryLimit() == 80); // Does not change
    assert(p.batteryPowerFloor == 80);

    // Now simulate voltage drop
    p.canbus.batteryVoltageMilliVolts = BATTERY_MIN_VOLTAGE - 1; // Below minimum
    p.setBatteryPowerFloor(15);
    assert(p.calcBatteryLimit() == 10); // 15-5
    assert(p.batteryPowerFloor == 10);
    assert(p.calcBatteryLimit() == 5);  // 10-5
    assert(p.batteryPowerFloor == 5);
    assert(p.calcBatteryLimit() == 0);  // 5-5
    assert(p.batteryPowerFloor == 0);
    assert(p.calcBatteryLimit() == 0);  // already zeroed
    assert(p.batteryPowerFloor == 0);
    std::cout << "test_calcBatteryLimit passed\n";
}

void test_calcPower() {
    Power p;
    // Case: all normal, no limitation
    p.canbus.ready = true;
    p.canbus.batteryVoltageMilliVolts = BATTERY_MAX_VOLTAGE;
    p.setBatteryPowerFloor(100);
    assert(p.calcPower() == 100 && "Power should be 100 when all limits are OK");

    // Case: battery limitation (below minimum, stepwise)
    p.canbus.batteryVoltageMilliVolts = BATTERY_MIN_VOLTAGE - 1;
    p.setBatteryPowerFloor(15);
    assert(p.calcPower() == 10 && "Power should be 10 after one step");
    assert(p.calcPower() == 5 && "Power should be 5 after two steps");
    assert(p.calcPower() == 0 && "Power should be 0 after three steps");

    // Case: full limitation by battery (below minimum)
    p.canbus.ready = true;
    p.canbus.batteryVoltageMilliVolts = BATTERY_MIN_VOLTAGE;
    p.setBatteryPowerFloor(0);
    assert(p.calcPower() == 0 && "Power should be 0 when battery is at min");

    // Case: CAN bus not ready
    p.canbus.ready = false;
    assert(p.calcPower() == 0 && "Power should be 0 when CAN bus is not ready");

    std::cout << "test_calcPower passed\n";
}

int main() {
    test_calcBatteryLimit();
    test_calcPower();
    std::cout << "All tests passed!\n";
    return 0;
}