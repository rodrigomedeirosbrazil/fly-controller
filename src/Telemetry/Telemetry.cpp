#include "Telemetry.h"
#include "TelemetryBackend.h"
#include "../config_controller.h"
#include "../config.h"

static const TelemetryBackend* s_backend_ptr = nullptr;

#if IS_TMOTOR
static void wrapUpdate() { tmotorTelemetry.update(); }
static bool wrapHasData() { return tmotorTelemetry.hasData(); }
static uint16_t wrapGetBatteryVoltageMilliVolts() { return tmotorTelemetry.getBatteryVoltageMilliVolts(); }
static uint32_t wrapGetBatteryCurrentMilliAmps() { return tmotorTelemetry.getBatteryCurrentMilliAmps(); }
static uint16_t wrapGetRpm() { return tmotorTelemetry.getRpm(); }
static int32_t wrapGetMotorTempMilliCelsius() { return tmotorTelemetry.getMotorTempMilliCelsius(); }
static int32_t wrapGetEscTempMilliCelsius() { return tmotorTelemetry.getEscTempMilliCelsius(); }
static unsigned long wrapGetLastUpdate() { return tmotorTelemetry.getLastUpdate(); }
static SignalState wrapGetMotorTempState() { return tmotorTelemetry.getMotorTempState(); }
static SignalState wrapGetEscTempState() { return tmotorTelemetry.getEscTempState(); }
static SignalState wrapGetBatteryVoltageState() { return tmotorTelemetry.getBatteryVoltageState(); }
static MotorTempOrigin wrapGetMotorTempOrigin() { return tmotorTelemetry.getMotorTempOrigin(); }
static bool wrapIsRpmFresh() { return tmotorTelemetry.isRpmFresh(); }
static const TelemetryBackend s_backend = {
    wrapUpdate, wrapHasData, wrapGetBatteryVoltageMilliVolts, wrapGetBatteryCurrentMilliAmps,
    wrapGetRpm, wrapGetMotorTempMilliCelsius, wrapGetEscTempMilliCelsius, wrapGetLastUpdate,
    wrapGetMotorTempState, wrapGetEscTempState, wrapGetBatteryVoltageState, wrapGetMotorTempOrigin, wrapIsRpmFresh
};
#elif IS_XAG
static void wrapUpdate() { xagTelemetry.update(); }
static bool wrapHasData() { return xagTelemetry.hasData(); }
static uint16_t wrapGetBatteryVoltageMilliVolts() { return xagTelemetry.getBatteryVoltageMilliVolts(); }
static uint32_t wrapGetBatteryCurrentMilliAmps() { return xagTelemetry.getBatteryCurrentMilliAmps(); }
static uint16_t wrapGetRpm() { return xagTelemetry.getRpm(); }
static int32_t wrapGetMotorTempMilliCelsius() { return xagTelemetry.getMotorTempMilliCelsius(); }
static int32_t wrapGetEscTempMilliCelsius() { return xagTelemetry.getEscTempMilliCelsius(); }
static unsigned long wrapGetLastUpdate() { return xagTelemetry.getLastUpdate(); }
static SignalState wrapGetMotorTempState() { return xagTelemetry.getMotorTempState(); }
static SignalState wrapGetEscTempState() { return xagTelemetry.getEscTempState(); }
static SignalState wrapGetBatteryVoltageState() { return xagTelemetry.getBatteryVoltageState(); }
// XAG has a single motor-temp source (NTC/ADS1115), so it reports no
// origin and the UI shows no source badge.
static MotorTempOrigin wrapGetMotorTempOrigin() { return MotorTempOrigin::None; }
// XAG has no RPM telemetry.
static bool wrapIsRpmFresh() { return false; }
static const TelemetryBackend s_backend = {
    wrapUpdate, wrapHasData, wrapGetBatteryVoltageMilliVolts, wrapGetBatteryCurrentMilliAmps,
    wrapGetRpm, wrapGetMotorTempMilliCelsius, wrapGetEscTempMilliCelsius, wrapGetLastUpdate,
    wrapGetMotorTempState, wrapGetEscTempState, wrapGetBatteryVoltageState, wrapGetMotorTempOrigin, wrapIsRpmFresh
};
#elif IS_HOBBYWING
static void wrapUpdate() { hobbywingTelemetry.update(); }
static bool wrapHasData() { return hobbywingTelemetry.hasData(); }
static uint16_t wrapGetBatteryVoltageMilliVolts() { return hobbywingTelemetry.getBatteryVoltageMilliVolts(); }
static uint32_t wrapGetBatteryCurrentMilliAmps() { return hobbywingTelemetry.getBatteryCurrentMilliAmps(); }
static uint16_t wrapGetRpm() { return hobbywingTelemetry.getRpm(); }
static int32_t wrapGetMotorTempMilliCelsius() { return hobbywingTelemetry.getMotorTempMilliCelsius(); }
static int32_t wrapGetEscTempMilliCelsius() { return hobbywingTelemetry.getEscTempMilliCelsius(); }
static unsigned long wrapGetLastUpdate() { return hobbywingTelemetry.getLastUpdate(); }
static SignalState wrapGetMotorTempState() { return hobbywingTelemetry.getMotorTempState(); }
static SignalState wrapGetEscTempState() { return hobbywingTelemetry.getEscTempState(); }
static SignalState wrapGetBatteryVoltageState() { return hobbywingTelemetry.getBatteryVoltageState(); }
// Hobbywing has a single motor-temp source (NTC/ADS1115), as on XAG, so it
// reports no origin and the UI shows no source badge.
static MotorTempOrigin wrapGetMotorTempOrigin() { return MotorTempOrigin::None; }
static bool wrapIsRpmFresh() { return hobbywingTelemetry.isRpmFresh(); }
static const TelemetryBackend s_backend = {
    wrapUpdate, wrapHasData, wrapGetBatteryVoltageMilliVolts, wrapGetBatteryCurrentMilliAmps,
    wrapGetRpm, wrapGetMotorTempMilliCelsius, wrapGetEscTempMilliCelsius, wrapGetLastUpdate,
    wrapGetMotorTempState, wrapGetEscTempState, wrapGetBatteryVoltageState, wrapGetMotorTempOrigin, wrapIsRpmFresh
};
#endif

void Telemetry::init() {
#if IS_TMOTOR || IS_XAG || IS_HOBBYWING
    s_backend_ptr = &s_backend;
#endif
}

static CurrentRejectCounter s_currentRejects;

void Telemetry::update() {
    if (s_backend_ptr && s_backend_ptr->update) {
        s_backend_ptr->update();
    }
    s_currentRejects.observe(selectCurrent().implausible);
}

bool Telemetry::hasData() const {
    if (s_backend_ptr && s_backend_ptr->hasData && s_backend_ptr->hasData()) {
        return true;
    }
    return bluetoothBms.hasData();
}

uint16_t Telemetry::getBatteryVoltageMilliVolts() const {
    uint16_t v = s_backend_ptr && s_backend_ptr->getBatteryVoltageMilliVolts ? s_backend_ptr->getBatteryVoltageMilliVolts() : 0;
    if (v == 0 && bluetoothBms.hasData()) {
        return (uint16_t)bluetoothBms.getPackVoltageMilliVolts();
    }
    return v;
}

uint32_t Telemetry::getBatteryCurrentMilliAmps() const {
    return selectCurrent().ma;
}

uint32_t Telemetry::getRejectedCurrentCount() const {
    return s_currentRejects.count();
}

BatteryCurrentSelection Telemetry::selectCurrent() const {
    const uint32_t backendMa = s_backend_ptr && s_backend_ptr->getBatteryCurrentMilliAmps
        ? s_backend_ptr->getBatteryCurrentMilliAmps() : 0;
    return selectBatteryCurrentMa(backendMa, bluetoothBms.hasData(),
                                  bluetoothBms.getPackCurrentMilliAmps());
}

bool Telemetry::isRpmFresh() const {
    return s_backend_ptr && s_backend_ptr->isRpmFresh ? s_backend_ptr->isRpmFresh() : false;
}

uint16_t Telemetry::getRpm() const {
    return s_backend_ptr && s_backend_ptr->getRpm ? s_backend_ptr->getRpm() : 0;
}

int32_t Telemetry::getMotorTempMilliCelsius() const {
    return s_backend_ptr && s_backend_ptr->getMotorTempMilliCelsius ? s_backend_ptr->getMotorTempMilliCelsius() : 0;
}

int32_t Telemetry::getEscTempMilliCelsius() const {
    return s_backend_ptr && s_backend_ptr->getEscTempMilliCelsius ? s_backend_ptr->getEscTempMilliCelsius() : 0;
}

unsigned long Telemetry::getLastUpdate() const {
    return s_backend_ptr && s_backend_ptr->getLastUpdate ? s_backend_ptr->getLastUpdate() : 0;
}

SignalState Telemetry::getMotorTempState() const {
    return s_backend_ptr && s_backend_ptr->getMotorTempState ? s_backend_ptr->getMotorTempState() : SignalState::Absent;
}

SignalState Telemetry::getEscTempState() const {
    return s_backend_ptr && s_backend_ptr->getEscTempState ? s_backend_ptr->getEscTempState() : SignalState::Absent;
}

SignalState Telemetry::getBatteryVoltageState() const {
    return s_backend_ptr && s_backend_ptr->getBatteryVoltageState ? s_backend_ptr->getBatteryVoltageState() : SignalState::Absent;
}

MotorTempOrigin Telemetry::getMotorTempOrigin() const {
    return s_backend_ptr && s_backend_ptr->getMotorTempOrigin
        ? s_backend_ptr->getMotorTempOrigin()
        : MotorTempOrigin::None;
}

Telemetry telemetry;
