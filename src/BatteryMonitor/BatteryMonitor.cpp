#include "BatteryMonitor.h"
#include "BatteryRecalibrationLogic.h"
#include "CapacityRescale.h"
#include "../config.h"
#include "../Telemetry/TelemetryAvailability.h"

extern Settings settings;

BatteryMonitor::BatteryMonitor() {
    // Capacity will be set from Settings in init()
    batteryCapacityMilliAh = 0;
    bmsCapacityMilliAh = 0;
    usableCapacityMilliAh = 0;
    reserveMilliAh = 0;
    remainingMilliAh = 0;
    lastCoulombTs = 0;
    coulombRemainderMaMs = 0;
}

void BatteryMonitor::init() {
    // Load capacity from Settings
    batteryCapacityMilliAh = settings.getBatteryCapacityMah();
    updateUsableCapacity();
    remainingMilliAh = batteryCapacityMilliAh;
}

void BatteryMonitor::update(bool motorRunning) {
    updateUsableCapacity();

    const BatteryRecalibrationInput in = {millis(), motorRunning, telemetry.isBatteryVoltageValid(),
                                          telemetry.getBatteryVoltageMilliVolts()};
    const BatteryRecalibration action = recalibration.tick(in);
    if (action != BatteryRecalibration::None) {
        const uint32_t before = remainingMilliAh;
        if (action == BatteryRecalibration::Boot) {
            recalibrateFromVoltage(true);
            coulombRemainderMaMs = 0;
        } else if (action == BatteryRecalibration::Rest) {
            recalibrateFromVoltage(!isCurrentAvailable());
            coulombRemainderMaMs = 0;
        } else if (action == BatteryRecalibration::LongRest) {
            // Upward correction of a grossly low count; without a current
            // source the Rest/Boot path already trusts the voltage fully.
            if (isCurrentAvailable() && telemetry.isBatteryVoltageValid()) {
                const uint32_t voltageBased = remainingMahFromScaledSoc(
                    scaledSocFromVoltage(telemetry.getBatteryVoltageMilliVolts()));
                if (longRestShouldCorrectUp(remainingMilliAh, voltageBased, usableCapacityMilliAh)) {
                    remainingMilliAh = voltageBased;
                    if (remainingMilliAh > batteryCapacityMilliAh) {
                        remainingMilliAh = batteryCapacityMilliAh;
                    }
                }
            }
            coulombRemainderMaMs = 0;
        }
        if (remainingMilliAh != before) {
            lastRecalibration = action;
            lastRecalibrationDeltaMah = (int32_t)remainingMilliAh - (int32_t)before;
        }
    }

    updateCoulombCount();
}

void BatteryMonitor::updateCoulombCount() {
    unsigned long currentTs = millis();

    if (!isCurrentAvailable()) {
        lastCoulombTs = currentTs;
        return;
    }

    // Initialize timestamp on first call
    if (lastCoulombTs == 0) {
        lastCoulombTs = currentTs;
        return;
    }

    const uint32_t currentMa = telemetry.getBatteryCurrentMilliAmps();

    // Calculate time delta in milliseconds
    unsigned long deltaMs = currentTs - lastCoulombTs;

    // Calculate mAh consumed: ΔmAh = (I(mA) * Δt(ms)) / 3600000
    uint64_t deltaMaMs = (uint64_t)currentMa * (uint64_t)deltaMs;
    coulombRemainderMaMs += deltaMaMs;
    uint32_t deltaMilliAh = (uint32_t)(coulombRemainderMaMs / 3600000ULL);
    coulombRemainderMaMs %= 3600000ULL;

    // Subtract from remaining capacity
    if (deltaMilliAh <= remainingMilliAh) {
        remainingMilliAh -= deltaMilliAh;
    } else {
        remainingMilliAh = 0;  // Prevent underflow
    }

    // Constrain to valid range
    if (remainingMilliAh > batteryCapacityMilliAh) {
        remainingMilliAh = batteryCapacityMilliAh;
    }

    lastCoulombTs = currentTs;
}

uint8_t BatteryMonitor::estimateSoCFromVoltageLiPo(uint16_t batteryMilliVolts) const {
    // Calculate voltage per cell
    uint16_t cellMilliVolts = batteryMilliVolts / BATTERY_CELL_COUNT;

    // NMC (LiNiMnCoO₂) OCV-vs-SoC discharge curve — calibrated for LG P34B cell.
    // Percentages represent fraction of rated capacity (4.20V → 2.50V at 1C) remaining.
    // Key differences from LiPo/LCO: rated cutoff is 2.50V (not ~3.0V), and there is
    // meaningful capacity in the 3.0–3.2V tail that LCO does not have.
    struct VoltToSoC {
        uint16_t mv;
        uint8_t soc;
    };

    const VoltToSoC curve[] = {
        {4200, 100}, {4175, 99}, {4150, 97}, {4125, 94},
        {4100, 91},  {4075, 88}, {4050, 87},
        {4000, 85},
        {3950, 79},  {3900, 72}, {3850, 64},
        {3800, 56},  {3750, 48}, {3700, 40},
        {3650, 32},  {3600, 24}, {3550, 17},
        {3500, 11},  {3450, 7},  {3400, 5},
        {3300, 3},   {3200, 2},  {3150, 1},
        {3000, 0},   {2500, 0}   // 2500 mV = rated cutoff voltage
    };

    const int curveSize = sizeof(curve) / sizeof(VoltToSoC);

    // Linear interpolation between curve points
    for (int i = 0; i < curveSize - 1; i++) {
        uint16_t v1 = curve[i].mv;
        uint16_t v2 = curve[i + 1].mv;

        if (cellMilliVolts >= v2 && cellMilliVolts <= v1) {
            uint8_t soc1 = curve[i].soc;
            uint8_t soc2 = curve[i + 1].soc;

            // Linear interpolation
            int32_t soc = soc1 - ((int32_t)(v1 - cellMilliVolts) * (soc1 - soc2)) / (v1 - v2);
            return constrain(soc, 0, 100);
        }
    }

    // Out of range
    return (cellMilliVolts > 4200) ? 100 : 0;
}

void BatteryMonitor::getConfiguredSocWindow(uint8_t& socMin, uint8_t& socMax) const {
    uint16_t minMv = settings.getBatteryMinVoltage();
    uint16_t maxMv = settings.getBatteryMaxVoltage();
    if (maxMv < minMv) {
        uint16_t tmp = maxMv;
        maxMv = minMv;
        minMv = tmp;
    }

    socMin = estimateSoCFromVoltageLiPo(minMv);
    socMax = estimateSoCFromVoltageLiPo(maxMv);
    if (socMax < socMin) {
        socMax = socMin;
    }
}

uint8_t BatteryMonitor::estimateSoCFromConfiguredVoltageRange(uint16_t batteryMilliVolts) const {
    uint8_t socMin = 0;
    uint8_t socMax = 100;
    getConfiguredSocWindow(socMin, socMax);

    if (socMax <= socMin) {
        return 0;
    }

    uint8_t absoluteSoc = estimateSoCFromVoltageLiPo(batteryMilliVolts);
    if (absoluteSoc <= socMin) {
        return 0;
    }
    if (absoluteSoc >= socMax) {
        return 100;
    }

    uint32_t num = (uint32_t)(absoluteSoc - socMin) * 100U;
    uint32_t den = (uint32_t)(socMax - socMin);
    return (uint8_t)(num / den);
}

uint32_t BatteryMonitor::remainingMahFromScaledSoc(uint8_t scaledSoc) const {
    if (scaledSoc > 100) {
        scaledSoc = 100;
    }
    uint32_t usableFromSoc = ((uint32_t)scaledSoc * usableCapacityMilliAh) / 100U;
    uint32_t remaining = reserveMilliAh + usableFromSoc;
    if (remaining > batteryCapacityMilliAh) {
        remaining = batteryCapacityMilliAh;
    }
    return remaining;
}

uint8_t BatteryMonitor::scaledSocFromVoltage(uint16_t batteryMilliVolts) const {
    // Scale absolute OCV-based SOC into the CC window [socMin, 100].
    // Configured max voltage is display-only; the CC always references the native cell range.
    uint8_t absoluteSoc = estimateSoCFromVoltageLiPo(batteryMilliVolts);
    uint8_t socMin = estimateSoCFromVoltageLiPo(settings.getBatteryMinVoltage());
    if (absoluteSoc <= socMin) {
        return 0;
    }
    // absoluteSoc > socMin here implies socMin < 100, so the division by (100 - socMin) is safe.
    return (uint8_t)(((uint32_t)(absoluteSoc - socMin) * 100) / (100 - socMin));
}

uint32_t BatteryMonitor::usableMahFromVoltage(uint16_t batteryMilliVolts) const {
    return ((uint32_t)scaledSocFromVoltage(batteryMilliVolts) * usableCapacityMilliAh) / 100U;
}

void BatteryMonitor::recalibrateFromVoltage(bool trustVoltageFully) {
    if (!telemetry.isBatteryVoltageValid()) {
        return;
    }

    uint16_t batteryMilliVolts = telemetry.getBatteryVoltageMilliVolts();
    uint32_t voltageBasedRemaining = remainingMahFromScaledSoc(scaledSocFromVoltage(batteryMilliVolts));

    if (trustVoltageFully) {
        // Boot (the count has no history yet) or no current source: voltage is
        // all we have, so it sets the count outright.
        remainingMilliAh = voltageBasedRemaining;
    } else {
        // Rest with current available: voltage recalibration is only a downward
        // correction. When the motor stops, battery voltage recovers (IR drop
        // disappears), making voltage-based SoC appear higher than the true
        // discharge state. Pulling remainingMilliAh upward would corrupt the
        // coulomb count, so we only nudge downward.
        if (voltageBasedRemaining < remainingMilliAh) {
            remainingMilliAh = (remainingMilliAh * 9 + voltageBasedRemaining) / 10;
        }
    }

    if (remainingMilliAh > batteryCapacityMilliAh) {
        remainingMilliAh = batteryCapacityMilliAh;
    }
}

uint8_t BatteryMonitor::getSoC() {
    if (isCurrentAvailable()) {
        if (usableCapacityMilliAh == 0) {
            return 0;
        }
        uint32_t usableRemaining = getUsableRemainingMah();
        uint32_t soc = (usableRemaining * 100) / usableCapacityMilliAh;
        return constrain((uint8_t)soc, 0, 100);
    }
    if (!telemetry.hasData()) {
        return 0;
    }
    return estimateSoCFromConfiguredVoltageRange(telemetry.getBatteryVoltageMilliVolts());
}

uint8_t BatteryMonitor::getSoCFromVoltage() {
    if (!telemetry.hasData()) {
        return 0;
    }
    return estimateSoCFromConfiguredVoltageRange(telemetry.getBatteryVoltageMilliVolts());
}

uint16_t BatteryMonitor::getRemainingMah() {
    if (isCurrentAvailable()) {
        return (uint16_t)getUsableRemainingMah();
    }
    uint8_t soc = getSoC();
    return (uint16_t)(((uint32_t)usableCapacityMilliAh * soc) / 100U);
}

uint16_t BatteryMonitor::getConsumedMah() {
    if (usableCapacityMilliAh == 0) {
        return 0;
    }
    uint32_t remaining = getUsableRemainingMah();
    return (uint16_t)(usableCapacityMilliAh - remaining);
}

uint16_t BatteryMonitor::getCapacity() {
    return (uint16_t)batteryCapacityMilliAh;
}

uint16_t BatteryMonitor::getBmsCapacity() const {
    return (uint16_t)bmsCapacityMilliAh;
}

void BatteryMonitor::setCapacity(uint16_t mAh) {
    if (bmsCapacityMilliAh != 0) {
        // The BMS capacity stays in use and the pack has not changed, so the
        // count is left alone. Settings keeps the configured value.
        return;
    }
    batteryCapacityMilliAh = mAh;
    updateUsableCapacity();
    remainingMilliAh = mAh;  // Reset to full charge
    coulombRemainderMaMs = 0;
}

void BatteryMonitor::setBmsCapacity(uint16_t mAh) {
    bmsCapacityMilliAh = mAh;
    // The coulomb remainder (sub-mAh carry) and the rest-recalibration window
    // are independent of capacity, so neither is cleared.
    remainingMilliAh = rescaleRemainingMah(remainingMilliAh, batteryCapacityMilliAh, mAh);
    batteryCapacityMilliAh = mAh;
    updateUsableCapacity();
}

void BatteryMonitor::resetToFullCharge() {
    remainingMilliAh = batteryCapacityMilliAh;
    coulombRemainderMaMs = 0;
}

void BatteryMonitor::updateUsableCapacity() {
    if (batteryCapacityMilliAh == 0) {
        usableCapacityMilliAh = 0;
        reserveMilliAh = 0;
        return;
    }

    // socMax is always 100%: the CC capacity window uses the native cell range (4.2V→2.5V).
    // Configured max voltage is display-only (battery_percent_voltage), not used here.
    uint8_t socMin = estimateSoCFromVoltageLiPo(settings.getBatteryMinVoltage());
    uint8_t socMax = 100;

    uint32_t reserve = ((uint32_t)batteryCapacityMilliAh * socMin) / 100;
    uint32_t usable = ((uint32_t)batteryCapacityMilliAh * (socMax - socMin)) / 100;

    if (reserve > batteryCapacityMilliAh) {
        reserve = batteryCapacityMilliAh;
    }
    if (usable > batteryCapacityMilliAh - reserve) {
        usable = batteryCapacityMilliAh - reserve;
    }

    reserveMilliAh = reserve;
    usableCapacityMilliAh = usable;
}

uint32_t BatteryMonitor::getUsableRemainingMah() const {
    if (remainingMilliAh <= reserveMilliAh) {
        return 0;
    }
    uint32_t usableRemaining = remainingMilliAh - reserveMilliAh;
    if (usableRemaining > usableCapacityMilliAh) {
        usableRemaining = usableCapacityMilliAh;
    }
    return usableRemaining;
}
