#pragma once
#include <stdint.h>

// Range validation for persisted settings: the single source of the ranges
// BleControl's CFG_SET enforces. Pure: no Arduino, no Settings instance,
// host-tested in test/SettingsValidationTest.cpp.
//
// The thermal pairs (reductionStart < maxTemp) are ordered: fly-app already
// refused inverted pairs, and an inverted pair silently disabled the
// protection. The voltage pair (min < max) still has no ordering check.

enum class SettingsError : uint8_t {
    None = 0,
    CapacityRange,
    MinVoltageRange,
    MaxVoltageRange,
    DividerRatioRange,
    MotorTempRange,
    EscTempRange,
    MotorTempSourceInvalid,
    BmsTypeInvalid,
    BuzzerVolumeRange,
    ThrottleSourceInvalid,
    ReferenceCurrentRange,
    BmsAlertRange,
    SeriesCellsRange,
};

// Split out so BmsCapacitySync applies exactly the range CFG_SET accepts.
inline SettingsError validateCapacity(uint32_t capacityMah) {
    if (capacityMah < 1000 || capacityMah > 65000) return SettingsError::CapacityRange;
    return SettingsError::None;
}

// Series cell count of the pack (10S-26S) and the per-cell range a pack
// voltage setting must fall in.
static const uint8_t  SERIES_CELLS_MIN     = 10;
static const uint8_t  SERIES_CELLS_MAX     = 26;
static const uint8_t  SERIES_CELLS_DEFAULT = 14;
static const uint32_t CELL_SETTING_MIN_MV  = 2500;
static const uint32_t CELL_SETTING_MAX_MV  = 4500;

inline SettingsError validateSeriesCells(uint32_t cells) {
    if (cells < SERIES_CELLS_MIN || cells > SERIES_CELLS_MAX) return SettingsError::SeriesCellsRange;
    return SettingsError::None;
}

// A stored value that is missing or out of range reads as the default, never
// as a truncated cell count.
inline uint8_t seriesCellsOrDefault(uint32_t stored) {
    if (validateSeriesCells(stored) != SettingsError::None) return SERIES_CELLS_DEFAULT;
    return (uint8_t) stored;
}

inline SettingsError validatePower(uint32_t capacityMah, uint32_t minMv, uint32_t maxMv, uint8_t seriesCells) {
    if (validateCapacity(capacityMah) != SettingsError::None) return SettingsError::CapacityRange;
    if (validateSeriesCells(seriesCells) != SettingsError::None) return SettingsError::SeriesCellsRange;
    const uint32_t lo = CELL_SETTING_MIN_MV * seriesCells;
    const uint32_t hi = CELL_SETTING_MAX_MV * seriesCells;
    if (minMv < lo || minMv > hi) return SettingsError::MinVoltageRange;
    if (maxMv < lo || maxMv > hi) return SettingsError::MaxVoltageRange;
    return SettingsError::None;
}

// Kept separate because the divider ratio is optional on the wire (a short
// write from an older app does not carry it), so callers apply it only when
// the field is present. Takes a float so the boundary is exact.
inline SettingsError validateVoltageDividerRatio(float ratio) {
    if (ratio < 1.0f || ratio > 100.0f) return SettingsError::DividerRatioRange;
    return SettingsError::None;
}

// Highest value a motor/ESC temperature setting accepts. The motor plausibility
// ceiling (MOTOR_TEMP_MAX_VALID) must stay above it; see TmotorCan.cpp.
constexpr int32_t THERMAL_SETTING_MAX_MC = 150000;

// A reduction range needs its start strictly below its maximum.
inline bool isThermalRangeOrdered(int32_t reductionStartMc, int32_t maxMc) {
    return reductionStartMc < maxMc;
}

inline SettingsError validateThermal(int32_t motorReductionStartMc, int32_t motorMaxMc,
                                     int32_t escReductionStartMc,   int32_t escMaxMc) {
    if (motorMaxMc < 0 || motorMaxMc > THERMAL_SETTING_MAX_MC)                       return SettingsError::MotorTempRange;
    if (motorReductionStartMc < 0 || motorReductionStartMc > THERMAL_SETTING_MAX_MC) return SettingsError::MotorTempRange;
    if (escMaxMc < 0 || escMaxMc > THERMAL_SETTING_MAX_MC)                           return SettingsError::EscTempRange;
    if (escReductionStartMc < 0 || escReductionStartMc > THERMAL_SETTING_MAX_MC)     return SettingsError::EscTempRange;
    if (!isThermalRangeOrdered(motorReductionStartMc, motorMaxMc))                   return SettingsError::MotorTempRange;
    if (!isThermalRangeOrdered(escReductionStartMc, escMaxMc))                       return SettingsError::EscTempRange;
    return SettingsError::None;
}

// Highest valid value is MotorTempSourceAds1115 (1) -- see Settings.h.
inline SettingsError validateMotorTempSource(uint8_t source) {
    if (source > 1) return SettingsError::MotorTempSourceInvalid;
    return SettingsError::None;
}

// Highest valid value is BmsTypeAnt (4) -- see Settings.h, which notes that
// BmsTypeAnt must remain the highest.
inline SettingsError validateBmsType(uint8_t type) {
    if (type > 4) return SettingsError::BmsTypeInvalid;
    return SettingsError::None;
}

inline SettingsError validateSystem(uint8_t buzzerVolume, uint8_t throttleSource) {
    if (buzzerVolume > 100)  return SettingsError::BuzzerVolumeRange;
    // Wired is the only throttle source since the remote was removed.
    if (throttleSource != 0) return SettingsError::ThrottleSourceInvalid;
    return SettingsError::None;
}

// Reference current for the remaining-flight-time estimate, in whole amps:
// the seed of the in-flight consumption average and the value learning
// writes back after each flight. See src/RemainingTime/RemainingTimeLogic.h.
static const uint16_t REFERENCE_CURRENT_MIN_A = 10;
static const uint16_t REFERENCE_CURRENT_MAX_A = 300;

inline SettingsError validateReferenceCurrent(uint32_t amps) {
    if (amps < REFERENCE_CURRENT_MIN_A || amps > REFERENCE_CURRENT_MAX_A) {
        return SettingsError::ReferenceCurrentRange;
    }
    return SettingsError::None;
}

inline uint16_t clampReferenceCurrent(uint32_t amps) {
    if (amps < REFERENCE_CURRENT_MIN_A) return REFERENCE_CURRENT_MIN_A;
    if (amps > REFERENCE_CURRENT_MAX_A) return REFERENCE_CURRENT_MAX_A;
    return (uint16_t) amps;
}

// BMS alert thresholds (low cell delta gate, max cell delta, pack temperature
// limit). Like the other validators there is NO ordering check between the
// gate and the max delta.
static const uint16_t BMS_ALERT_DELTA_GATE_MIN_MV = 20;
static const uint16_t BMS_ALERT_DELTA_GATE_MAX_MV = 500;
static const uint16_t BMS_ALERT_MAX_DELTA_MIN_MV  = 50;
static const uint16_t BMS_ALERT_MAX_DELTA_MAX_MV  = 1000;
static const int16_t  BMS_ALERT_TEMP_MIN_C        = 30;
static const int16_t  BMS_ALERT_TEMP_MAX_C        = 80;

// Factory values.
static const uint16_t BMS_ALERT_DEFAULT_DELTA_GATE_MV = 100;
static const uint16_t BMS_ALERT_DEFAULT_MAX_DELTA_MV  = 200;
static const int16_t  BMS_ALERT_DEFAULT_TEMP_C        = 55;

inline SettingsError validateBmsAlerts(uint32_t deltaGateMv, uint32_t maxDeltaMv, int32_t tempLimitC) {
    if (deltaGateMv < BMS_ALERT_DELTA_GATE_MIN_MV || deltaGateMv > BMS_ALERT_DELTA_GATE_MAX_MV) return SettingsError::BmsAlertRange;
    if (maxDeltaMv < BMS_ALERT_MAX_DELTA_MIN_MV || maxDeltaMv > BMS_ALERT_MAX_DELTA_MAX_MV)     return SettingsError::BmsAlertRange;
    if (tempLimitC < BMS_ALERT_TEMP_MIN_C || tempLimitC > BMS_ALERT_TEMP_MAX_C)                 return SettingsError::BmsAlertRange;
    return SettingsError::None;
}
