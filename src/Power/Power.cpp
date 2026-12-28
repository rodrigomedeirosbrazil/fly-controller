#include "Power.h"
#include "../config.h"
#include "../BoardConfig.h"
#include "../DisarmReason.h"
#include "../Throttle/Throttle.h"

extern Throttle throttle;
extern Settings settings;

Power::Power() {
    lastPowerCalculationTime = 0;
    power = 100;
    batteryPowerFloor = 100;
    activeLimitCauses_ = POWER_LIMIT_NONE;
    disarmScale_ = 100;
}

void Power::onArmed() {
    batteryContract_.onArmed();
    motorThermalLimit_.resetSession();
    motorLimitReport_.reset();
    escTempHold_.reset();
    lastMotorTempCeiling_ = 100;
    lastEscTempCeiling_ = 100;
}

void Power::checkSignalLoss() {
    // Only advance the contract while armed. It carries timing state (the
    // loss debounce), and letting it run while disarmed would leave a stale
    // in-progress invalid episode to be re-measured against the next
    // session. onArmed() re-opens it on the next arm anyway.
    if (!throttle.isArmed()) {
        return;
    }

    if (batteryContract_.update(telemetry.isBatteryVoltageValid(), millis(), SIGNAL_LOSS_GRACE_MS)) {
        throttle.setDisarmed(DisarmReason::BatteryVoltageLost);
    }
}

// The motor-temp reading the limiter trusts comes from the CONFIGURED source
// only. On Tmotor the telemetry falls back from CAN to the NTC when CAN goes
// stale, but the two sensors sit in different places and read differently,
// so the fallback is shown to the pilot and never used for derating: CAN
// lost means motor-temp protection is suspended until CAN returns. XAG and
// Hobbywing have a single source and report origin None.
static MotorTempOrigin configuredMotorTempOrigin() {
#if IS_TMOTOR
    return settings.getMotorTempSource() == MotorTempSourceAds1115
        ? MotorTempOrigin::Ntc
        : MotorTempOrigin::Can;
#else
    return MotorTempOrigin::None;
#endif
}

// The limiter constants follow the sensor in use, not the board: a T-Motor forced
// to the NTC has an external sensor.
static ThermalLimitParams motorThermalLimitParams() {
    if (configuredMotorTempOrigin() == MotorTempOrigin::Ntc) {
        return THERMAL_LIMIT_PARAMS_EXTERNAL_NTC;
    }
    return getBoardConfig().motorThermalLimit;
}

bool Power::isMotorTempProtecting() const {
    return telemetry.isMotorTempValid()
        && telemetry.getMotorTempOrigin() == configuredMotorTempOrigin();
}

bool Power::isEscTempProtecting() const {
    return telemetry.isEscTempValid();
}

void Power::updateTempProtection() {
    const uint32_t now = millis();
    motorTempProtection_.update(isMotorTempProtecting(), now, TEMP_PROTECTION_DEBOUNCE_MS);
    escTempProtection_.update(isEscTempProtecting(), now, TEMP_PROTECTION_DEBOUNCE_MS);
}

uint8_t Power::getSuspendedTempProtections() const {
    if (!settings.getPowerControlEnabled()) return POWER_LIMIT_NONE;
    uint8_t mask = POWER_LIMIT_NONE;
    if (motorTempProtection_.isSuspended()) mask |= POWER_LIMIT_MOTOR_TEMP;
    if (escTempProtection_.isSuspended())   mask |= POWER_LIMIT_ESC_TEMP;
    return mask;
}

unsigned int Power::getPwm() {
    ThrottleOutputInput in{};
    in.nowMs          = millis();
    in.calibrated     = throttle.isCalibrated();
    in.armed          = throttle.isArmed();
    in.demandPpm      = throttle.getDemandPpm();
    in.ceilingPpm     = (uint32_t)getPower() * 10000u;
    in.disarmScalePct = disarmScale_;
    in.rpmFresh       = telemetry.isRpmFresh();
    in.rpm            = telemetry.getRpm();
    return outputToPwm(output_.update(in), ESC_MIN_PWM, ESC_MAX_PWM);
}

unsigned int Power::getPower() {
    if (millis() - lastPowerCalculationTime < 500) {
        return power;
    }
    lastPowerCalculationTime = millis();
    power = calcPower();
    return power;
}

unsigned int Power::getReportedPower() {
    getPower();   // refreshes the cache
    return reportedPower_;
}

unsigned int Power::calcPower() {
    // Note: disabling power control here only stops the percentage-based
    // limiting below — battery disarm-on-signal-loss is a separate safety
    // behavior handled by checkSignalLoss(), called independently every loop
    // tick, and is not affected by this setting.
    if (!settings.getPowerControlEnabled()) {
        activeLimitCauses_ = POWER_LIMIT_NONE;
        motorThermalLimit_.resetSession();
        motorLimitReport_.reset();
        escTempHold_.reset();
        lastMotorTempCeiling_ = 100;
        lastEscTempCeiling_ = 100;
        reportedPower_ = 100;
        return 100;
    }
    const uint32_t nowMs = millis();
    unsigned int batteryLimit   = calcBatteryLimit();
    unsigned int motorTempLimit = 100;
    unsigned int escTempLimit   = 100;
    unsigned int motorReferencePct = 0;
    const bool armed = throttle.isArmed();

    // Disarmed: the controllers are frozen (reset on the next arm) and the
    // thermal ceilings are 100.
    if (armed) {
        const unsigned int demandPct = min((unsigned int)(throttle.getDemandPpm() / 10000u), 100u);
        const unsigned int baseRef   = min(demandPct, batteryLimit);

        ThermalLimitInput motorIn{};
        motorIn.nowMs        = nowMs;
        motorIn.tempMc       = telemetry.getMotorTempMilliCelsius();
        motorIn.protecting   = isMotorTempProtecting();
        motorIn.maxMc        = settings.getMotorMaxTemp();
        motorIn.referencePct = (uint8_t)min(baseRef, lastEscTempCeiling_);
        // `power` still holds the total ceiling of the previous update.
        motorIn.appliedOutputPct = (uint8_t)min(demandPct, power);
        motorIn.pilotDemandPct = (uint8_t)demandPct;
        motorIn.params       = motorThermalLimitParams();
        motorReferencePct    = motorIn.referencePct;

        ThermalHoldInput escIn{};
        escIn.nowMs        = nowMs;
        escIn.tempMc       = telemetry.getEscTempMilliCelsius();
        escIn.protecting   = isEscTempProtecting();
        escIn.maxMc        = settings.getEscMaxTemp();
        escIn.referencePct = (uint8_t)min(baseRef, lastMotorTempCeiling_);

        motorTempLimit = motorThermalLimit_.update(motorIn);
        escTempLimit   = escTempHold_.update(escIn);
    }
    lastMotorTempCeiling_ = motorTempLimit;
    lastEscTempCeiling_   = escTempLimit;

    // The motor ceiling is under 100 % in normal flight, so it is reported only
    // while it clips the pilot (held).
    // Disarmed there is nothing to report: the hold is cleared before it is read.
    if (!armed) motorLimitReport_.reset();
    const bool motorClipping = armed && motorReferencePct > motorTempLimit;
    const bool reportMotor = motorLimitReport_.update(motorClipping, nowMs, LIMIT_REPORT_HOLD_MS);

    uint8_t causes = POWER_LIMIT_NONE;
    if (batteryLimit < 100) causes |= POWER_LIMIT_BATTERY;
    if (reportMotor)        causes |= POWER_LIMIT_MOTOR_TEMP;
    if (escTempLimit < 100) causes |= POWER_LIMIT_ESC_TEMP;
    activeLimitCauses_ = causes;
    reportedPower_ = min(min(batteryLimit, escTempLimit), reportMotor ? motorTempLimit : 100u);

    return min(min(batteryLimit, motorTempLimit), escTempLimit);
}

unsigned int Power::calcBatteryLimit() {
    if (!getBoardConfig().useBatteryLimit) return 100;

    if (!batteryContract_.shouldLimit(telemetry.isBatteryVoltageValid())) return 100;

    uint32_t batteryMilliVolts = telemetry.getBatteryVoltageMilliVolts();
    const unsigned int STEP_DECREASE = 5;

    if (batteryMilliVolts > settings.getBatteryMinVoltage()) {
        return batteryPowerFloor;
    }
    if (batteryPowerFloor < STEP_DECREASE) {
        batteryPowerFloor = 0;
        return 0;
    }
    batteryPowerFloor -= STEP_DECREASE;
    return batteryPowerFloor;
}

void Power::resetBatteryPowerFloor() {
    batteryPowerFloor = 100;
}
