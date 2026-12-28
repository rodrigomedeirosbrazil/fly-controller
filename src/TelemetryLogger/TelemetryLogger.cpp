#include "TelemetryLogger.h"
#include "../Telemetry/VoltageFormat.h"
#include "../config.h"
#include "../Telemetry/TelemetryAvailability.h"
#include "../Throttle/Throttle.h"
#include "../Power/Power.h"
#include "../BatteryMonitor/BatteryMonitor.h"
#include "../Logger/Logger.h"
#include "../BluetoothBms/BluetoothBms.h"
#include "../DisarmReason.h"
#include <cstdarg>
#include <cstdio>

extern Throttle throttle;
extern Power power;
extern BatteryMonitor batteryMonitor;
extern Logger logger;

namespace {
bool appendToBuffer(char* data, size_t size, size_t& used, const char* format, ...) {
    if (used >= size) {
        return false;
    }

    va_list args;
    va_start(args, format);
    const int written = vsnprintf(data + used, size - used, format, args);
    va_end(args);

    if (written < 0) {
        return false;
    }

    const size_t charsWritten = static_cast<size_t>(written);
    if (charsWritten >= (size - used)) {
        used = size - 1;
        data[used] = '\0';
        return false;
    }

    used += charsWritten;
    return true;
}
} // namespace

TelemetryLogger::TelemetryLogger() {
    lastUpdate = 0;
    wasArmed = false;
}

void TelemetryLogger::init() {
    logger.setHeader("battery_percent_cc,battery_percent_voltage,voltage,throttle_percent,power_percent,motor_temp,rpm,esc_temp,battery_temp_max,cell_voltage_min_mv,cell_voltage_max_mv,disarm_reason,remaining_min,esc_current_ma,last_recal,last_recal_delta_mah,bms_rejected");
}

void TelemetryLogger::handle() {
    const bool isArmed = throttle.isArmed();
    if (wasArmed && !isArmed) {
        writeDisarmLine();
    }
    wasArmed = isArmed;

    if (millis() - lastUpdate < UPDATE_INTERVAL) {
        return;
    }
    lastUpdate = millis();

    char data[LINE_BUFFER_SIZE] = {0};
    size_t used = 0;

    writeBatteryInfo(data, sizeof(data), used);
    writeThrottleInfo(data, sizeof(data), used);
    writeMotorInfo(data, sizeof(data), used);
    writeEscInfo(data, sizeof(data), used);
    writeBmsInfo(data, sizeof(data), used);
    appendToBuffer(data, sizeof(data), used, ","); // disarm_reason: blank on regular rows
    writeRemainingTime(data, sizeof(data), used);
    writeCurrentMilliAmps(data, sizeof(data), used);
    writeDiagnostics(data, sizeof(data), used);
    appendToBuffer(data, sizeof(data), used, "\r\n");

    logger.log(data);
}

void TelemetryLogger::writeDisarmLine() {
    char data[LINE_BUFFER_SIZE] = {0};
    size_t used = 0;

    // battery_percent_cc,battery_percent_voltage,voltage,throttle_percent,
    // power_percent,motor_temp,rpm,esc_temp,battery_temp_max,cell_voltage_min_mv,
    // cell_voltage_max_mv -- 11 blank fields, i.e. 11 commas (10 separators + 1
    // before disarm_reason).
    appendToBuffer(data, sizeof(data), used, ",,,,,,,,,,,");
    appendToBuffer(data, sizeof(data), used, "%s", disarmReasonCode(throttle.getDisarmReason()));
    appendToBuffer(data, sizeof(data), used, ","); // remaining_min: blank on the disarm row
    appendToBuffer(data, sizeof(data), used, ","); // esc_current_ma: blank on the disarm row
    appendToBuffer(data, sizeof(data), used, ",,,"); // 3 diagnostic columns: blank on the disarm row
    appendToBuffer(data, sizeof(data), used, "\r\n");

    logger.logFinalLine(data);
}

void TelemetryLogger::writeBatteryInfo(char* data, size_t size, size_t& used) {
    uint8_t batteryPercentageCC = batteryMonitor.getSoC();
    uint8_t batteryPercentageVoltage = batteryMonitor.getSoCFromVoltage();
    appendToBuffer(data, size, used, "%u,%u,", batteryPercentageCC, batteryPercentageVoltage);

    // No power column: it is voltage x esc_current_ma, both logged.
    if (telemetry.isBatteryVoltageValid()) {
        char voltsText[16];
        formatMilliVolts(voltsText, sizeof(voltsText), telemetry.getBatteryVoltageMilliVolts());
        appendToBuffer(data, size, used, "%s", voltsText);
    }
    appendToBuffer(data, size, used, ",");
}

void TelemetryLogger::writeThrottleInfo(char* data, size_t size, size_t& used) {
    unsigned int throttlePercentage = throttle.getThrottlePercentage();
    unsigned int powerPercentage = power.getReportedPower();

    appendToBuffer(data, size, used, "%u,%u,", throttlePercentage, powerPercentage);
}

void TelemetryLogger::writeMotorInfo(char* data, size_t size, size_t& used) {
    if (telemetry.isMotorTempValid()) {
        int32_t tempCelsius = telemetry.getMotorTempMilliCelsius() / 1000;
        appendToBuffer(data, size, used, "%ld", (long)tempCelsius);
    }
    appendToBuffer(data, size, used, ",");

    // rpm keeps the gate it had when it shared a format with the current.
    if (isCurrentAvailable()) {
        appendToBuffer(data, size, used, "%lu", (unsigned long)telemetry.getRpm());
    }
    appendToBuffer(data, size, used, ",");
}

void TelemetryLogger::writeEscInfo(char* data, size_t size, size_t& used) {
    if (!telemetry.isEscTempValid()) {
        return;
    }

    int32_t escTempCelsius = telemetry.getEscTempMilliCelsius() / 1000;
    appendToBuffer(data, size, used, "%ld", (long)escTempCelsius);
}

void TelemetryLogger::writeBmsInfo(char* data, size_t size, size_t& used) {
    if (bluetoothBms.hasData() && bluetoothBms.getTempCount() > 0) {
        int16_t maxTemp = bluetoothBms.getTempCelsius(0);
        for (uint8_t i = 1; i < bluetoothBms.getTempCount(); i++) {
            int16_t t = bluetoothBms.getTempCelsius(i);
            if (t > maxTemp) maxTemp = t;
        }
        appendToBuffer(data, size, used, ",%d", maxTemp);
    } else {
        appendToBuffer(data, size, used, ",");
    }
    if (bluetoothBms.hasCellData()) {
        appendToBuffer(
            data,
            size,
            used,
            ",%u,%u",
            bluetoothBms.getCellMinMilliVolts(),
            bluetoothBms.getCellMaxMilliVolts()
        );
    } else {
        appendToBuffer(data, size, used, ",,");
    }
}

void TelemetryLogger::writeRemainingTime(char* data, size_t size, size_t& used) {
    // After disarm_reason. Logged next to the real current so the estimator's
    // tau and reference can be checked against later flights.
    appendToBuffer(data, size, used, ",");
    if (remainingTime.getQuality() != RemainingTimeQuality::Unavailable) {
        appendToBuffer(data, size, used, "%u", (unsigned) remainingTime.getRemainingMin());
    }
}

void TelemetryLogger::writeCurrentMilliAmps(char* data, size_t size, size_t& used) {
    // After remaining_min. The only current column: mA, because whole amps
    // hide an idle offset of a few hundred mA. Blank when the build/ESC
    // reports no current.
    appendToBuffer(data, size, used, ",");
    if (isCurrentAvailable()) {
        appendToBuffer(data, size, used, "%lu", (unsigned long) telemetry.getBatteryCurrentMilliAmps());
    }
}

void TelemetryLogger::writeDiagnostics(char* data, size_t size, size_t& used) {
    // Last three columns, after esc_current_ma. They exist to tell a
    // recalibration and a run of rejected BMS frames (cumulative since boot)
    // apart when the coulomb count jumps.
    appendToBuffer(data, size, used, ",%d", (int) batteryMonitor.getLastRecalibration());
    appendToBuffer(data, size, used, ",%ld", (long) batteryMonitor.getLastRecalibrationDeltaMah());
    appendToBuffer(data, size, used, ",%lu", (unsigned long) bluetoothBms.getRejectedFrameCount());
}
