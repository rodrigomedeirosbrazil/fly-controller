#include <cassert>
#include <cstdint>
#include <iostream>
#include "../src/Settings/SettingsValidation.h"
using namespace std;

void test_power_capacity_range() {
    assert(validatePower(1000,  48000, 58800, 14) == SettingsError::None);
    assert(validatePower(65000, 48000, 58800, 14) == SettingsError::None);
    assert(validatePower(999,   48000, 58800, 14) == SettingsError::CapacityRange);
    assert(validatePower(65001, 48000, 58800, 14) == SettingsError::CapacityRange);
}

void test_power_voltage_range_follows_cell_count() {
    assert(validatePower(20000, 35000, 63000, 14) == SettingsError::None);
    assert(validatePower(20000, 34999, 58800, 14) == SettingsError::MinVoltageRange);
    assert(validatePower(20000, 44100, 63001, 14) == SettingsError::MaxVoltageRange);
    assert(validatePower(20000, 40950, 53950, 13) == SettingsError::None);
    assert(validatePower(20000, 75600, 99600, 24) == SettingsError::None);
    assert(validatePower(20000, 44100, 99600, 24) == SettingsError::MinVoltageRange); // 14S minimum on 24S
}

void test_series_cells_range() {
    assert(validatePower(20000, 44100, 58500, 9)  == SettingsError::SeriesCellsRange);
    assert(validatePower(20000, 44100, 58500, 27) == SettingsError::SeriesCellsRange);
    assert(validateSeriesCells(10) == SettingsError::None);
    assert(validateSeriesCells(26) == SettingsError::None);
    assert(validateSeriesCells(9)  == SettingsError::SeriesCellsRange);
    assert(seriesCellsOrDefault(24)  == 24);
    assert(seriesCellsOrDefault(0)   == 14);
    assert(seriesCellsOrDefault(270) == 14);   // out of range
    assert(seriesCellsOrDefault(280) == 14);   // truncates to 24: must not be accepted
}

void test_power_does_not_check_voltage_ordering() {
    // min < max has never been enforced. Adding the rule is a separate
    // decision about existing behaviour.
    assert(validatePower(20000, 58800, 48000, 14) == SettingsError::None);
}

void test_voltage_divider_ratio_range() {
    assert(validateVoltageDividerRatio(1.0f)    == SettingsError::None);
    assert(validateVoltageDividerRatio(100.0f)  == SettingsError::None);
    assert(validateVoltageDividerRatio(0.99f)   == SettingsError::DividerRatioRange);
    assert(validateVoltageDividerRatio(100.01f) == SettingsError::DividerRatioRange);
}

void test_thermal_ranges() {
    assert(validateThermal(80000, 100000, 80000, 110000) == SettingsError::None);
    assert(validateThermal(0,     150000, 0,     150000) == SettingsError::None);
    assert(validateThermal(80000, 150001, 80000, 110000) == SettingsError::MotorTempRange);
    assert(validateThermal(-1,    100000, 80000, 110000) == SettingsError::MotorTempRange);
    assert(validateThermal(80000, 100000, 80000, 150001) == SettingsError::EscTempRange);
    assert(validateThermal(80000, 100000, -1,    110000) == SettingsError::EscTempRange);
}

void test_thermal_checks_ordering() {
    assert(isThermalRangeOrdered(130000, 150000));
    assert(!isThermalRangeOrdered(150000, 150000));
    assert(!isThermalRangeOrdered(150000, 130000));
    assert(validateThermal(100000, 80000, 80000, 110000)  == SettingsError::MotorTempRange);
    assert(validateThermal(100000, 100000, 80000, 110000) == SettingsError::MotorTempRange);
    assert(validateThermal(80000, 100000, 110000, 80000)  == SettingsError::EscTempRange);
    assert(validateThermal(80000, 100000, 110000, 110000) == SettingsError::EscTempRange);
    assert(validateThermal(149000, 150000, 0, 1000)       == SettingsError::None); // 1 C span is allowed
}

void test_motor_temp_source_range() {
    assert(validateMotorTempSource(0) == SettingsError::None);
    assert(validateMotorTempSource(1) == SettingsError::None);  // Ads1115
    assert(validateMotorTempSource(2) == SettingsError::MotorTempSourceInvalid);
}

void test_bms_type_range() {
    assert(validateBmsType(0) == SettingsError::None);
    assert(validateBmsType(3) == SettingsError::None);  // BmsTypeJk
    assert(validateBmsType(4) == SettingsError::None);  // BmsTypeAnt, the highest
    assert(validateBmsType(5) == SettingsError::BmsTypeInvalid);
}

void test_system_ranges() {
    assert(validateSystem(0,   0) == SettingsError::None);
    assert(validateSystem(100, 0) == SettingsError::None);
    assert(validateSystem(50,  1) == SettingsError::ThrottleSourceInvalid);
    assert(validateSystem(101, 0) == SettingsError::BuzzerVolumeRange);
    assert(validateSystem(50,  2) == SettingsError::ThrottleSourceInvalid);
}

void test_reference_current_range() {
    assert(validateReferenceCurrent(10)  == SettingsError::None);
    assert(validateReferenceCurrent(300) == SettingsError::None);
    assert(validateReferenceCurrent(9)   == SettingsError::ReferenceCurrentRange);
    assert(validateReferenceCurrent(301) == SettingsError::ReferenceCurrentRange);
    assert(validateReferenceCurrent(0)   == SettingsError::ReferenceCurrentRange);
}

void test_reference_current_clamp() {
    assert(clampReferenceCurrent(0)    == 10);
    assert(clampReferenceCurrent(90)   == 90);
    assert(clampReferenceCurrent(5000) == 300);
}

void test_capacity_range_alone() {
    // validateCapacity is the range validatePower applies; BmsCapacitySync
    // uses it directly so the two can never disagree.
    assert(validateCapacity(1000)  == SettingsError::None);
    assert(validateCapacity(65000) == SettingsError::None);
    assert(validateCapacity(999)   == SettingsError::CapacityRange);
    assert(validateCapacity(65001) == SettingsError::CapacityRange);
    assert(validateCapacity(0)     == SettingsError::CapacityRange);
}

void test_bms_alerts_accept_defaults_and_edges() {
    assert(validateBmsAlerts(100, 200, 55)  == SettingsError::None);
    assert(validateBmsAlerts(20, 50, 30)    == SettingsError::None);
    assert(validateBmsAlerts(500, 1000, 80) == SettingsError::None);
}

void test_bms_alerts_reject_out_of_range() {
    assert(validateBmsAlerts(19, 200, 55)   == SettingsError::BmsAlertRange);
    assert(validateBmsAlerts(501, 200, 55)  == SettingsError::BmsAlertRange);
    assert(validateBmsAlerts(100, 49, 55)   == SettingsError::BmsAlertRange);
    assert(validateBmsAlerts(100, 1001, 55) == SettingsError::BmsAlertRange);
    assert(validateBmsAlerts(100, 200, 29)  == SettingsError::BmsAlertRange);
    assert(validateBmsAlerts(100, 200, 81)  == SettingsError::BmsAlertRange);
}

void test_bms_alerts_no_ordering_check() {
    // A gate above the max delta is accepted: no ordering check, like the rest.
    assert(validateBmsAlerts(300, 100, 55) == SettingsError::None);
}

int main() {
    test_power_capacity_range();
    test_capacity_range_alone();
    test_power_voltage_range_follows_cell_count();
    test_series_cells_range();
    test_power_does_not_check_voltage_ordering();
    test_voltage_divider_ratio_range();
    test_thermal_ranges();
    test_thermal_checks_ordering();
    test_motor_temp_source_range();
    test_bms_type_range();
    test_system_ranges();
    test_reference_current_range();
    test_reference_current_clamp();
    test_bms_alerts_accept_defaults_and_edges();
    test_bms_alerts_reject_out_of_range();
    test_bms_alerts_no_ordering_check();
    cout << "SettingsValidationTest: all passed" << endl;
    return 0;
}
