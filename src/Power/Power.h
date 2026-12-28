#ifndef POWER_H
#define POWER_H

#include <Arduino.h>
#include "LimitReportHold.h"
#include "SignalArmContract.h"
#include "TempProtectionMonitor.h"
#include "ThermalHoldController.h"
#include "ThermalLimitController.h"
#include "../BoardConfig.h"
#include "../ThrottleOutput/ThrottleOutputLogic.h"

enum PowerLimitCause : uint8_t {
    POWER_LIMIT_NONE       = 0,
    POWER_LIMIT_BATTERY    = 1 << 0,
    POWER_LIMIT_MOTOR_TEMP = 1 << 1,
    POWER_LIMIT_ESC_TEMP   = 1 << 2,
};

class Throttle;
class Temperature;

class Power {
public:
    Power();
    unsigned int getPwm();
    unsigned int getPower();
    // The power shown to the pilot (BLE, $XCTOD, CSV log): as getPower(), but the
    // motor temperature ceiling counts only while its cause bit is set. The PWM
    // uses getPower().
    unsigned int getReportedPower();
    // Battery and ESC temp bits: that ceiling is under 100 %. Motor temp bit: its
    // ceiling is clipping the pilot now or did in the last 10 s.
    uint8_t getActiveLimitCauses() const { return activeLimitCauses_; }
    // True when the last getPwm() had a pilot demand above the limiter
    // ceiling (i.e. power is actually cut).
    bool isThrottleClipped() const { return output_.isClipped(); }
    // True when the output stage is driving the ESC above ESC_MIN_PWM.
    bool isOutputAboveMinimum() const { return output_.isAboveMinimum(); }
    void resetBatteryPowerFloor();

    // Scales the output target by the button's disarm ramp (0..100), inside
    // the output stage (before its decel limit). Not part
    // of activeLimitCauses_ — including it would make a normal disarm beep
    // the limiter alert and paint the telemetry cards red.
    void setDisarmScale(uint8_t scale) { disarmScale_ = scale; }

    // Opens the battery-voltage arm-time contract. Called by
    // Throttle::setArmed() on a successful arm. Deliberately does NOT read
    // validity here: the snapshot is taken by the first checkSignalLoss()
    // after arming, so it comes from the same telemetry sample the first
    // loss check compares against — see SignalArmContract.h.
    void onArmed();

    // Evaluates the battery-voltage arm-time contract and disarms if it was
    // valid at arm and has since read invalid continuously for
    // SIGNAL_LOSS_GRACE_MS. Temperature signals never disarm — see
    // updateTempProtection(). Must be
    // called ONLY from the main loop task (main.cpp's loop()) — never from
    // an async context such as a BLE callback. getPower()/calcPower() can be
    // called from several places (handleEsc(), Xctod, TelemetryLogger,
    // BleControl), so the disarm side effect (which mutates Throttle/Buzzer
    // state with no synchronization) cannot safely live inside
    // calc*Limit() — this method is the only place that triggers it.
    //
    // calc*Limit()/getPower() themselves are NOT fully pure with respect to
    // this class's own state — calcBatteryLimit() still decrements
    // batteryPowerFloor, and getPower()'s 500ms cache is a plain
    // check-then-write on lastPowerCalculationTime/power/activeLimitCauses_.
    // That is only safe while every caller runs on the loop task, which is
    // the case today (BleControl defers its work to its loop-task handle());
    // keep it that way.
    void checkSignalLoss();

    // Advances the debounced "temperature protection suspended" state for
    // motor and ESC temp. Runs every main-loop tick, armed or not, so a
    // sensor already out when the pilot arms is reported at once. Main loop
    // task only, like checkSignalLoss().
    void updateTempProtection();

    // POWER_LIMIT_MOTOR_TEMP / POWER_LIMIT_ESC_TEMP bits for each temperature
    // protection currently suspended (debounced). Always 0 with power control
    // disabled: there is no protection to lose then. Drives the
    // TempProtectionAlert alarm and the BLE telemetry flags.
    uint8_t getSuspendedTempProtections() const;

private:
    long lastPowerCalculationTime;
    unsigned int power;
    unsigned int batteryPowerFloor;

    ThrottleOutputLogic output_{getBoardConfig().throttleOutput};

    uint8_t activeLimitCauses_;
    uint8_t disarmScale_;

    SignalArmContract batteryContract_;
    TempProtectionMonitor motorTempProtection_;
    TempProtectionMonitor escTempProtection_;
    ThermalLimitController motorThermalLimit_;
    LimitReportHold motorLimitReport_;
    unsigned int reportedPower_ = 100;
    ThermalHoldController escTempHold_;
    // Last applied ceilings: each channel's reference level for the other.
    unsigned int lastMotorTempCeiling_ = 100;
    unsigned int lastEscTempCeiling_ = 100;

    bool isMotorTempProtecting() const;
    bool isEscTempProtecting() const;

    unsigned int calcPower();
    unsigned int calcBatteryLimit();
};

#endif // POWER_H
