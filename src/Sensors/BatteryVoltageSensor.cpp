#include "BatteryVoltageSensor.h"
#include "AdcRail.h"
#include "../config.h"

BatteryVoltageSensor::BatteryVoltageSensor(ReadFn readFn, ReadOkFn readOkFn, float dividerRatio, float adcVoltageRef)
    : readFn(readFn), readOkFn(readOkFn), dividerRatio(dividerRatio), adcVoltageRef(adcVoltageRef),
      voltageMilliVolts(0), valid(false), lastRead(0), emaVoltageMilliVolts(0.0f), emaInitialized(false) {
}

void BatteryVoltageSensor::handle() {
    unsigned long now = millis();
    if (now - lastRead < READ_INTERVAL_MS) {
        return;
    }
    lastRead = now;
    readVoltage();
}

void BatteryVoltageSensor::readVoltage() {
    int adcValue = readFn();
    bool readOk = readOkFn();
    validity.recordSample(readOk);

    if (!readOk) {
        // Don't blend a failed read's frozen/garbage value into the EMA —
        // hold the previous reading and let the I2C fail-streak alone
        // decide validity for this tick. Blending it in would let a single
        // bad read (which ADS1115::readChannel() answers with a stale
        // cached value, not a clearly-wrong one) quietly drag a real
        // reading toward garbage over several ticks.
        valid = validity.isValid((int)voltageMilliVolts, VALID_MIN_MV, VALID_MAX_MV);
        return;
    }

    // Convert ADC reading to voltage at sensor pin
    // adcVoltageRef: 3.3V for ESP32 ADC, 4.096V for ADS1115 GAIN_ONE
    double voltageAtPin = (adcVoltageRef * (double)adcValue) / ADC_MAX_VALUE;

    // Calculate actual battery voltage using divider ratio
    // V_battery = V_pin * BATTERY_DIVIDER_RATIO
    double batteryVoltage = voltageAtPin * dividerRatio;

    // Convert to millivolts
    float rawMilliVolts = (float)(batteryVoltage * 1000.0);

    if (!emaInitialized) {
        emaVoltageMilliVolts = rawMilliVolts;
        emaInitialized = true;
    } else {
        emaVoltageMilliVolts += EMA_ALPHA * (rawMilliVolts - emaVoltageMilliVolts);
    }

    float clampedMv = emaVoltageMilliVolts;
    if (clampedMv < 0.0f) clampedMv = 0.0f;
    voltageMilliVolts = (uint32_t)(clampedMv + 0.5f);
    valid = !isAdcRailed(voltageAtPin) && validity.isValid((int)voltageMilliVolts, VALID_MIN_MV, VALID_MAX_MV);
}
