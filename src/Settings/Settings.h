#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../config_controller.h"
#include "SettingsValidation.h"

// When adding a BMS type, bump the upper-bound checks that reject "invalid"
// values, or the new type is silently coerced to BmsTypeNone:
//   - Settings::setBmsType() and Settings::validate() (Settings.cpp)
//   - validateBmsType() (Settings/SettingsValidation.h), which CFG_SET uses
// BmsTypeAnt must remain the highest value.
enum BmsType : uint8_t {
    BmsTypeNone = 0,
    BmsTypeJbd = 1,
    BmsTypeDaly = 2,
    BmsTypeJk = 3,
    BmsTypeAnt = 4
};

#if IS_TMOTOR
enum MotorTempSource : uint8_t {
    MotorTempSourceCan = 0,
    MotorTempSourceAds1115 = 1
};
#endif

class Settings {
public:
    Settings();
    void init();
    void load();
    void save();

    // Battery capacity
    uint16_t getBatteryCapacityMah() const;
    void setBatteryCapacityMah(uint16_t mAh);

    // Battery voltage
    uint32_t getBatteryMinVoltage() const;
    void setBatteryMinVoltage(uint32_t mv);
    uint32_t getBatteryMaxVoltage() const;
    void setBatteryMaxVoltage(uint32_t mv);
    uint8_t getSeriesCells() const;
    void setSeriesCells(uint8_t cells);

    // Motor temperature
    int32_t getMotorMaxTemp() const;
    void setMotorMaxTemp(int32_t temp);
    int32_t getMotorTempReductionStart() const;
    void setMotorTempReductionStart(int32_t temp);

    // ESC temperature
    int32_t getEscMaxTemp() const;
    void setEscMaxTemp(int32_t temp);
    int32_t getEscTempReductionStart() const;
    void setEscTempReductionStart(int32_t temp);

    // Power control
    bool getPowerControlEnabled() const;
    void setPowerControlEnabled(bool enabled);

    // Bluetooth BMS
    uint8_t getBmsType() const;
    void setBmsType(uint8_t type);
    String getBmsMac() const;
    void setBmsMac(const char* mac);

    // Config PIN — required on all write endpoints and OTA. Default: "0000".
    String getConfigPin() const;
    void setConfigPin(const String& pin);

    // Buzzer volume (0-100%, maps directly to PWM duty cycle)
    uint8_t getBuzzerVolume() const;
    void setBuzzerVolume(uint8_t percent);

    // Voltage divider calibration ratio (XAG/Tmotor/Hobbywing: compensates resistor tolerance)
    float getVoltageDividerRatio() const;
    void setVoltageDividerRatio(float ratio);
    float getDefaultVoltageDividerRatio() const;

    // Remaining-flight-time reference current (A): seeds the consumption
    // average; learning rewrites it after each qualifying flight.
    uint16_t getReferenceCurrentA() const;
    void setReferenceCurrentA(uint16_t amps);
    uint16_t getDefaultReferenceCurrentA() const;

    // BMS alert thresholds (alerts only, never limit power). Setters mutate in
    // memory; call save() to persist.
    uint16_t getBmsAlertDeltaGateMv() const;
    void setBmsAlertDeltaGateMv(uint16_t mv);
    uint16_t getBmsAlertMaxDeltaMv() const;
    void setBmsAlertMaxDeltaMv(uint16_t mv);
    int16_t getBmsAlertTempLimitC() const;
    void setBmsAlertTempLimitC(int16_t celsius);

#if IS_TMOTOR
    // Motor temperature sensor source (T-Motor only)
    MotorTempSource getMotorTempSource() const;
    void setMotorTempSource(MotorTempSource source);
#endif

private:
    Preferences preferences;
    SemaphoreHandle_t mutex_;

    // Default values
    uint16_t getDefaultBatteryCapacity() const;
    uint32_t getDefaultBatteryMinVoltage() const;
    uint32_t getDefaultBatteryMaxVoltage() const;
    int32_t getDefaultMotorMaxTemp() const;
    int32_t getDefaultMotorTempReductionStart() const;
    int32_t getDefaultEscMaxTemp() const;
    int32_t getDefaultEscTempReductionStart() const;
    bool getDefaultPowerControlEnabled() const;
    uint8_t getDefaultBmsType() const;
    uint8_t getDefaultBuzzerVolume() const;

    // Current values
    String configPin;
    uint16_t batteryCapacityMah;
#if IS_TMOTOR
    MotorTempSource motorTempSource;
#endif
    uint32_t batteryMinVoltage;
    uint32_t batteryMaxVoltage;
    uint8_t seriesCells;
    int32_t motorMaxTemp;
    int32_t motorTempReductionStart;
    int32_t escMaxTemp;
    int32_t escTempReductionStart;
    bool powerControlEnabled;
    String bmsMac;
    uint8_t bmsType;
    uint8_t buzzerVolume;
    float voltageDividerRatio;
    uint16_t referenceCurrentA;
    uint16_t bmsAlertDeltaGateMv;
    uint16_t bmsAlertMaxDeltaMv;
    int16_t bmsAlertTempLimitC;
};

#endif // SETTINGS_H
