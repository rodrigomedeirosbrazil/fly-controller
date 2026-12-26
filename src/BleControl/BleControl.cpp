#include "BleControl.h"
#include <esp_rom_crc.h>
#include "../config.h"
#include "../BleServerHost/BleServerHost.h"
#include "../BoardConfig.h"
#include "../Version.h"
#include "../DisarmReason.h"
#include "../Power/Power.h"
#include "../Throttle/Throttle.h"
#include "../Telemetry/SignalState.h"
#include "../Telemetry/MotorTempOrigin.h"
#include "../Telemetry/TelemetryAvailability.h"
#include "../Telemetry/Telemetry.h"
#include "../Telemetry/CurrentPlausibility.h"
#include "../BatteryMonitor/BatteryMonitor.h"
#include "../BluetoothBms/BluetoothBms.h"
#include "../Settings/SettingsValidation.h"
#include "../Logger/Logger.h"
#include "../Logger/LogStore.h"
#include <Update.h>
#include <sys/time.h>
#include "../Sound/Sound.h"
#if IS_TMOTOR
#include "../Tmotor/TmotorCan.h"
#include "../Canbus/Canbus.h"
#endif
#include <math.h>

extern Logger logger;   // defined in main.cpp

namespace {

class DfuCallbacks : public BLECharacteristicCallbacks {
public:
    explicit DfuCallbacks(BleControl* owner) : owner_(owner) {}

    void onWrite(BLECharacteristic* characteristic) override {
        const std::string value = characteristic->getValue();
        owner_->enqueueDfuData((const uint8_t*) value.data(), value.size());
    }

private:
    BleControl* owner_;
};

class CmdCallbacks : public BLECharacteristicCallbacks {
public:
    explicit CmdCallbacks(BleControl* owner) : owner_(owner) {}

    // The param overload, because conn_id is only on the event -- it is not
    // in the frame, and the library calls both overloads.
    void onWrite(BLECharacteristic* characteristic,
                 esp_ble_gatts_cb_param_t* param) override {
        const std::string value = characteristic->getValue();
        const uint16_t connId = (param != nullptr) ? param->write.conn_id
                                                   : CONTROL_NO_CONN_ID;
        owner_->enqueueFromCallback((const uint8_t*) value.data(), value.size(), connId);
    }

private:
    BleControl* owner_;
};

// "AA:BB:CC:DD:EE:FF" -> 6 raw bytes. All-zero output means unset, matching
// what "" means in Settings.
void macStringToBytes(const String& mac, uint8_t out[6]) {
    memset(out, 0, 6);
    if (mac.length() != 17) {
        return;
    }
    for (uint8_t i = 0; i < 6; i++) {
        out[i] = (uint8_t) strtoul(mac.substring(i * 3, i * 3 + 2).c_str(), nullptr, 16);
    }
}

void macBytesToString(const uint8_t mac[6], char out[18]) {
    bool allZero = true;
    for (uint8_t i = 0; i < 6; i++) {
        if (mac[i] != 0) { allZero = false; break; }
    }
    if (allZero) {
        out[0] = '\0';
        return;
    }
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

} // namespace

BleControl::BleControl() : dfu_(&esp_rom_crc32_le) {}

uint16_t BleControl::dfuChunkSize() const {
    // Usable bytes per notification: the NEGOTIATED ATT MTU minus 3 bytes of
    // ATT overhead. BLEDevice::getMTU() is not this -- it reports what this
    // device prefers, not what the peer agreed to. The client subtracts a
    // further 4 for the offset header.
    const uint16_t mtu = bleServerHost.getNegotiatedMtu();
    return (mtu > 3) ? (uint16_t) (mtu - 3) : 20;
}

void BleControl::init() {
    BLEServer* server = bleServerHost.getServer();
    if (server == nullptr) {
        Serial.println("[BleControl] WARNING: no BLE server -- control service not registered");
        return;
    }

    service_ = server->createService(BLE_CONTROL_SERVICE_UUID);

    infoChar_ = service_->createCharacteristic(
        BLE_CONTROL_INFO_UUID, BLECharacteristic::PROPERTY_READ);

    telemetryChar_ = service_->createCharacteristic(
        BLE_CONTROL_TELEMETRY_UUID, BLECharacteristic::PROPERTY_NOTIFY);
    telemetryChar_->addDescriptor(new BLE2902());

    cmdChar_ = service_->createCharacteristic(
        BLE_CONTROL_CMD_UUID, BLECharacteristic::PROPERTY_WRITE);
    cmdChar_->setCallbacks(new CmdCallbacks(this));

    rspChar_ = service_->createCharacteristic(
        BLE_CONTROL_RSP_UUID, BLECharacteristic::PROPERTY_NOTIFY);
    rspChar_->addDescriptor(new BLE2902());

    // Write WITHOUT response: an acknowledgement per packet would make a
    // 1.8 MB transfer take ten minutes instead of one. It guarantees nothing,
    // which is why every packet carries an absolute offset and the image
    // carries a CRC32.
    dfuChar_ = service_->createCharacteristic(
        BLE_CONTROL_DFU_UUID, BLECharacteristic::PROPERTY_WRITE_NR);
    dfuChar_->setCallbacks(new DfuCallbacks(this));

    writeInfo();
    service_->start();

    Serial.println("BleControl service registered");
}

void BleControl::enqueueFromCallback(const uint8_t* data, size_t len, uint16_t connId) {
    ControlRequest req;
    if (!decodeRequest(data, len, req)) {
        return;  // malformed frame: nothing to reply to, seq is unknown
    }
    queue_.push(req, connId);  // drop-newest on overflow; the app retries on timeout
}

void BleControl::handle() {
    drainQueue();
    serviceDfu();
    notifyNewBeeps();

    if (millis() - lastTelemetryMs_ < TELEMETRY_INTERVAL_MS) {
        return;
    }
    lastTelemetryMs_ = millis();
    notifyTelemetry();
}

void BleControl::drainQueue() {
    QueuedRequest req;
    while (queue_.pop(req)) {
        dispatch(req);
    }
}

void BleControl::respond(uint8_t op, uint8_t seq, ControlStatus status,
                         const uint8_t* payload, uint8_t len) {
    uint8_t frame[CONTROL_MAX_FRAME];
    const size_t n = encodeResponse(frame, sizeof(frame), op, seq, status, payload, len);
    if (n == 0) {
        return;
    }
    rspChar_->setValue(frame, n);
    rspChar_->notify();
}

void BleControl::notifyNewBeeps() {
    BeepEvent ring[Sound::kRingSize];
    const uint8_t count = sound.getBeepEvents(ring, Sound::kRingSize);

    for (uint8_t i = 0; i < count; i++) {
        if (!beepEventIsNew(ring[i].seq, beepWatermark_)) {
            continue;
        }
        ControlBeepEvent event;
        event.seq       = ring[i].seq;
        event.frequency = ring[i].frequency;
        event.onMs      = ring[i].onMs;
        event.offMs     = ring[i].offMs;
        event.reps      = ring[i].reps;
        event.layer     = ring[i].layer;
        event.active    = ring[i].active ? 1 : 0;

        respond(ControlOp::EvtBeep, CONTROL_EVENT_SEQ, ControlStatus::Ok,
                (const uint8_t*) &event, sizeof(event));
    }
}

void BleControl::dispatch(const QueuedRequest& req) {
    // Authenticated only if THIS central is the one that authenticated.
    const bool authenticated = (req.connId != CONTROL_NO_CONN_ID) &&
                               (req.connId == authConnId_);
    const ControlStatus gate = gateRequest(req.op, authenticated, throttle.isArmed());
    if (gate != ControlStatus::Ok) {
        respond(req.op, req.seq, gate, nullptr, 0);
        return;
    }
    if (opRefusedDuringDfu(req.op) && dfuTransferActive()) {
        respond(req.op, req.seq, ControlStatus::ErrBusy, nullptr, 0);
        return;
    }

    uint8_t out[CONTROL_MAX_PAYLOAD];
    uint8_t outLen = 0;
    ControlStatus status = ControlStatus::ErrBadOp;

    switch (req.op) {
        case ControlOp::Auth:   status = handleAuth(req); break;
        case ControlOp::CfgGet: status = handleCfgGet(req, out, outLen); break;
        case ControlOp::CfgSet: status = handleCfgSet(req); break;
        case ControlOp::LogList:
        case ControlOp::LogRead:
        case ControlOp::LogDelete:
        case ControlOp::LogDeleteAll:
            status = handleLogs(req, out, outLen);
            break;
        default: status = handleAction(req, out, outLen); break;
    }

    respond(req.op, req.seq, status, outLen > 0 ? out : nullptr, outLen);
}

void BleControl::writeInfo() {
    ControlInfo info = {};
    info.protocolVersion = CONTROL_PROTOCOL_VERSION;
    info.controllerType  = (uint8_t) CONTROLLER_TYPE;

    // VoltageSensor is unconditional: every build that exists (XAG, Tmotor
    // and Hobbywing) has the sensor.
    uint16_t caps = Capability::VoltageSensor;
#if IS_TMOTOR || IS_HOBBYWING
    caps |= Capability::CanTelemetry;
#endif
#if IS_TMOTOR
    caps |= Capability::MotorTempSourceSel;
#endif
    info.capabilities = caps;

    strncpy(info.appVersion, APP_VERSION, sizeof(info.appVersion) - 1);
    strncpy(info.buildDate,  __DATE__,    sizeof(info.buildDate)  - 1);
    strncpy(info.buildTime,  __TIME__,    sizeof(info.buildTime)  - 1);
    info.defaultDividerRatioX100 =
        (uint16_t) lroundf(settings.getDefaultVoltageDividerRatio() * 100.0f);
    info.defaultReferenceCurrentA = settings.getDefaultReferenceCurrentA();

    infoChar_->setValue((uint8_t*) &info, sizeof(info));
}

static const uint32_t MA_PER_DECIAMP = 100;   // the wire field is average current in 0.1 A

void BleControl::fillTelemetry(ControlTelemetry& t) const {
    memset(&t, 0, sizeof(t));
    t.ver = CONTROL_PROTOCOL_VERSION;

    uint8_t flags = 0;
    if (throttle.isArmed())                 flags |= TelemFlag::Armed;
    if (throttle.isEngaged())               flags |= TelemFlag::Engaged;
    if (telemetry.hasData())                flags |= TelemFlag::HasTelemetry;
    if (settings.getPowerControlEnabled())  flags |= TelemFlag::PowerControlEnabled;
    if (bluetoothBms.isConnected())         flags |= TelemFlag::BmsConnected;
    if (settings.getBmsType() != BmsTypeNone && settings.getBmsMac().length() >= 17) {
        flags |= TelemFlag::BmsConfigured;
    }
    const uint8_t tempOff = power.getSuspendedTempProtections();
    if (tempOff & POWER_LIMIT_MOTOR_TEMP)   flags |= TelemFlag::MotorTempProtectionOff;
    if (tempOff & POWER_LIMIT_ESC_TEMP)     flags |= TelemFlag::EscTempProtectionOff;
    t.flags = flags;

    uint16_t valid = 0;
    if (isCurrentAvailable())               valid |= TelemValid::Current;
    if (isRpmAvailable())                   valid |= TelemValid::Rpm;
    if (isPowerKwAvailable())               valid |= TelemValid::PowerKw;
    if (isBmsDataAvailable())               valid |= TelemValid::Bms;
    if (isBmsCellDataAvailable())           valid |= TelemValid::BmsCells;
    const uint32_t bmsCapacityMah = bluetoothBms.getDesignCapacityMah();
    if (bmsCapacityMah > 0)                 valid |= TelemValid::BmsCapacity;
    t.validity = valid;

    // Motor temp, ESC temp and battery voltage report health through
    // signalStates only -- see the TelemValid comment for why they have no
    // availability bit.

    t.disarmReason = (uint8_t) throttle.getDisarmReason();
    t.signalStates = packSignalStates((uint8_t) telemetry.getMotorTempState(),
                                      (uint8_t) telemetry.getEscTempState(),
                                      (uint8_t) telemetry.getBatteryVoltageState());
    t.motorTempSrc = (uint8_t) telemetry.getMotorTempOrigin();

    t.socCc       = batteryMonitor.getSoC();
    t.socVolt     = batteryMonitor.getSoCFromVoltage();
    t.throttlePct = (uint8_t) throttle.getThrottlePercentage();
    t.powerPct    = (uint8_t) power.getReportedPower();
    t.powerScale  = button.getPowerScale();
    t.armCharge   = button.getArmCharge();
    t.limitCauses = powerAlert.getActiveCauses();

    const uint32_t batteryMv  = telemetry.getBatteryVoltageMilliVolts();
    const uint32_t currentMa  = telemetry.getBatteryCurrentMilliAmps();

    t.batteryCv   = milliVoltsToCv(batteryMv);
    t.throttleRaw = (uint16_t) throttle.getThrottleRaw();
    if (isPowerKwAvailable()) {
        // uint64_t is load-bearing. A 32-bit product overflows above ~73 A at
        // 58.5 V, and TmotorCan reports up to 500 A: at a real 50 V / 150 A
        // the wrapped value reads 3.2 kW instead of 7.5 kW -- wrong exactly
        // at full throttle, where the number matters most.
        t.powerKwX10 = (uint16_t) ((((uint64_t) batteryMv * currentMa) / 1000) / 100000);
    }
    t.escCurrentMa = (int32_t) currentMa;
    t.rpm          = telemetry.getRpm();
    t.motorTempMc  = telemetry.getMotorTempMilliCelsius();
    t.escTempMc    = telemetry.getEscTempMilliCelsius();
    t.sessionSec   = hourMeter.getSessionSec();
    t.hourMeterSec = hourMeter.getHourMeterSec();

    if (isBmsCellDataAvailable()) {
        t.bmsCellMinMv   = bluetoothBms.getCellMinMilliVolts();
        t.bmsCellMaxMv   = bluetoothBms.getCellMaxMilliVolts();
        t.bmsCellDeltaMv = bluetoothBms.getCellDeltaMilliVolts();
    }
    if (isBmsDataAvailable() && bluetoothBms.getTempCount() > 0) {
        int16_t maxTemp = bluetoothBms.getTempCelsius(0);
        for (uint8_t i = 1; i < bluetoothBms.getTempCount(); i++) {
            const int16_t candidate = bluetoothBms.getTempCelsius(i);
            if (candidate > maxTemp) {
                maxTemp = candidate;
            }
        }
        t.bmsTempMaxC = maxTemp;
    }

    t.uptimeSec = (uint32_t) (millis() / 1000UL);

    // The state layer's live tone, not the base pattern the transition event
    // carried and not whatever an event is preempting it with -- see
    // SoundLogic::stateFreqHz().
    t.stateFreqHz = sound.getStateFreqHz();

    // Same availability gate as the cell fields: zero with TelemValid::Bms
    // clear when the BMS has produced nothing.
    if (isBmsDataAvailable()) {
        t.bmsPackMv    = bluetoothBms.getPackVoltageMilliVolts();
        const int32_t bmsMa = bluetoothBms.getPackCurrentMilliAmps();
        uint32_t bmsMagnitudeMa = 0;
        // A garbage current from a bad frame is reported as 0, not as 10^6 A.
        t.bmsCurrentMa = currentMagnitudeMa(bmsMa, &bmsMagnitudeMa) ? bmsMa : 0;
        t.bmsSoc       = bluetoothBms.getSoCPercent();
        t.bmsCellCount = bluetoothBms.getCellCount();
    }
    // Always meaningful. NotConfigured follows the BmsConfigured flag rather
    // than the driver's own "none", so the two can never disagree.
    t.bmsLinkState = (flags & TelemFlag::BmsConfigured)
        ? bmsLinkStateFromName(bluetoothBms.getConnectionState())
        : (uint8_t) BmsLinkState::NotConfigured;

    // Always meaningful: remainingQuality says whether remainingMin is.
    t.remainingMin     = remainingTime.getRemainingMin();
    t.remainingQuality = (uint8_t) remainingTime.getQuality();
    const uint32_t avgMa = remainingTime.getAverageCurrentMa();
    const uint32_t avgDa = (avgMa + MA_PER_DECIAMP / 2) / MA_PER_DECIAMP;
    t.avgCurrentDa     = avgDa > UINT16_MAX ? UINT16_MAX : (uint16_t) avgDa;

    // Zero with TelemValid::BmsCapacity clear when unknown.
    t.bmsDesignCapacityMah = bmsCapacityMah;

    // Always meaningful: 0 when the BMS reports no cell or temperature data.
    t.bmsAlerts = bmsAlert.getActiveAlerts();
}

void BleControl::notifyTelemetry() {
    ControlTelemetry t;
    fillTelemetry(t);
    telemetryChar_->setValue((uint8_t*) &t, sizeof(t));
    telemetryChar_->notify();
}

ControlStatus BleControl::handleAuth(const QueuedRequest& req) {
    // Payload is the PIN as plain characters, not NUL-terminated. Reuses the
    // PIN in Settings rather than BLE bonding: one source of truth, and no
    // OS-level pairing flow for the pilot to manage outside the app.
    const String expected = settings.getConfigPin();
    const bool ok = req.len > 0 &&
                    req.len == expected.length() &&
                    memcmp(req.payload, expected.c_str(), req.len) == 0;

    if (ok) {
        authConnId_ = req.connId;
        return ControlStatus::Ok;
    }

    // Fail closed, but only for the connection that got it wrong. Clearing
    // authConnId_ unconditionally would let any other central -- or anything
    // that can connect and write -- knock an authenticated session out by
    // sending one bad PIN.
    if (req.connId == authConnId_) {
        authConnId_ = CONTROL_NO_CONN_ID;
    }
    return ControlStatus::ErrAuth;
}

// Fills `dst` with the group's current values so CFG_SET can overlay only the
// prefix the app actually sent. Returns false rather than seeding from an
// uninitialised buffer -- the four call sites would otherwise depend on an
// invariant spread across two functions with nothing stating it.
bool BleControl::seedCurrentConfig(const QueuedRequest& req, void* dst, size_t dstSize) {
    uint8_t seed[CONTROL_MAX_PAYLOAD];
    uint8_t seedLen = 0;

    QueuedRequest getReq = req;
    getReq.len = 1;   // the group byte only; the struct that follows is ignored
    if (handleCfgGet(getReq, seed, seedLen) != ControlStatus::Ok || seedLen < dstSize) {
        return false;
    }
    memcpy(dst, seed, dstSize);
    return true;
}

ControlStatus BleControl::handleCfgGet(const QueuedRequest& req, uint8_t* out, uint8_t& outLen) {
    ControlRequest asRequest = { req.op, req.seq, req.len, req.payload };
    ConfigGroup group;
    if (!decodeConfigGroup(asRequest, group)) {
        return ControlStatus::ErrBadArg;
    }

    switch (group) {
        case ConfigGroup::Power: {
            ConfigPower cfg;
            cfg.batteryCapacityMah      = settings.getBatteryCapacityMah();
            cfg.batteryMinVoltageCv     = milliVoltsToCv(settings.getBatteryMinVoltage());
            cfg.batteryMaxVoltageCv     = milliVoltsToCv(settings.getBatteryMaxVoltage());
            cfg.powerControlEnabled     = settings.getPowerControlEnabled() ? 1 : 0;
            cfg.voltageDividerRatioX100 = (uint16_t) lroundf(settings.getVoltageDividerRatio() * 100.0f);
            cfg.referenceCurrentA       = settings.getReferenceCurrentA();
            cfg.seriesCells             = settings.getSeriesCells();
            memcpy(out, &cfg, sizeof(cfg));
            outLen = sizeof(cfg);
            return ControlStatus::Ok;
        }
        case ConfigGroup::Thermal: {
            ConfigThermal cfg;
            cfg.motorTempReductionStartMc = settings.getMotorTempReductionStart();
            cfg.motorMaxTempMc            = settings.getMotorMaxTemp();
            cfg.escTempReductionStartMc   = settings.getEscTempReductionStart();
            cfg.escMaxTempMc              = settings.getEscMaxTemp();
#if IS_TMOTOR
            cfg.motorTempSource = (uint8_t) settings.getMotorTempSource();
#else
            cfg.motorTempSource = 0;
#endif
            memcpy(out, &cfg, sizeof(cfg));
            outLen = sizeof(cfg);
            return ControlStatus::Ok;
        }
        case ConfigGroup::Bms: {
            ConfigBms cfg;
            cfg.bmsType = settings.getBmsType();
            macStringToBytes(settings.getBmsMac(), cfg.bmsMac);
            cfg.lowCellDeltaGateMv = settings.getBmsAlertDeltaGateMv();
            cfg.maxDeltaMv         = settings.getBmsAlertMaxDeltaMv();
            cfg.tempLimitC         = settings.getBmsAlertTempLimitC();
            memcpy(out, &cfg, sizeof(cfg));
            outLen = sizeof(cfg);
            return ControlStatus::Ok;
        }
        case ConfigGroup::System: {
            ConfigSystem cfg;
            cfg.buzzerVolume   = settings.getBuzzerVolume();
            // Retired fields, kept for the wire layout: wired only, no remote.
            cfg.throttleSource = 0;
            memset(cfg.remoteMac, 0, sizeof(cfg.remoteMac));
            memcpy(out, &cfg, sizeof(cfg));
            outLen = sizeof(cfg);
            return ControlStatus::Ok;
        }
    }
    return ControlStatus::ErrBadArg;
}

ControlStatus BleControl::handleCfgSet(const QueuedRequest& req) {
    ControlRequest asRequest = { req.op, req.seq, req.len, req.payload };
    ConfigGroup group;
    if (!decodeConfigGroup(asRequest, group)) {
        return ControlStatus::ErrBadArg;
    }

    // Byte 0 is the group; the struct prefix follows it.
    const uint8_t* body    = req.payload + 1;
    const size_t   bodyLen = req.len - 1;

    switch (group) {
        case ConfigGroup::Power: {
            if (!configPowerSetIsComplete(bodyLen)) {
                return ControlStatus::ErrBadArg;
            }
            ConfigPower cfg;
            if (!seedCurrentConfig(req, &cfg, sizeof(cfg))) {
                return ControlStatus::ErrBadArg;
            }
            copyKnownPrefix(&cfg, sizeof(cfg), body, bodyLen);

            const uint32_t minMv = cvToMilliVolts(cfg.batteryMinVoltageCv);
            const uint32_t maxMv = cvToMilliVolts(cfg.batteryMaxVoltageCv);
            const SettingsError err = validatePower(cfg.batteryCapacityMah, minMv, maxMv,
                                                    cfg.seriesCells);
            if (err != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            const float ratio = cfg.voltageDividerRatioX100 / 100.0f;
            if (validateVoltageDividerRatio(ratio) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            if (validateReferenceCurrent(cfg.referenceCurrentA) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            const bool referenceChanged = cfg.referenceCurrentA != settings.getReferenceCurrentA();

            settings.setBatteryCapacityMah(cfg.batteryCapacityMah);
            const bool cellsChanged = cfg.seriesCells != settings.getSeriesCells();

            settings.setBatteryMinVoltage(minMv);
            settings.setBatteryMaxVoltage(maxMv);
            settings.setSeriesCells(cfg.seriesCells);
            settings.setPowerControlEnabled(cfg.powerControlEnabled != 0);
            settings.setVoltageDividerRatio(ratio);
            settings.setReferenceCurrentA(cfg.referenceCurrentA);
            settings.save();

            // Without this, Coulomb counting uses the old capacity until
            // reboot.
            batteryMonitor.setCapacity(settings.getBatteryCapacityMah());
            if (cellsChanged) {
                batteryMonitor.onSeriesCellsChanged();
            }
#if IS_XAG || IS_TMOTOR || IS_HOBBYWING
            batterySensor.setDividerRatio(settings.getVoltageDividerRatio());
#endif
            // Only an actual change restarts the average: saving the capacity
            // after landing must not discard the regime of the flight just flown.
            if (referenceChanged) {
                remainingTime.setReferenceCurrentA(settings.getReferenceCurrentA());
            }
            return ControlStatus::Ok;
        }
        case ConfigGroup::Thermal: {
            ConfigThermal cfg;
            if (!seedCurrentConfig(req, &cfg, sizeof(cfg))) {
                return ControlStatus::ErrBadArg;
            }
            copyKnownPrefix(&cfg, sizeof(cfg), body, bodyLen);

            if (validateThermal(cfg.motorTempReductionStartMc, cfg.motorMaxTempMc,
                                cfg.escTempReductionStartMc,   cfg.escMaxTempMc)
                != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            settings.setMotorTempReductionStart(cfg.motorTempReductionStartMc);
            settings.setMotorMaxTemp(cfg.motorMaxTempMc);
            settings.setEscTempReductionStart(cfg.escTempReductionStartMc);
            settings.setEscMaxTemp(cfg.escMaxTempMc);
#if IS_TMOTOR
            // The armed gate already refused this request if armed, so a
            // source change mid-flight is refused here.
            if (validateMotorTempSource(cfg.motorTempSource) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            settings.setMotorTempSource((MotorTempSource) cfg.motorTempSource);
#endif
            settings.save();
            return ControlStatus::Ok;
        }
        case ConfigGroup::Bms: {
            ConfigBms cfg;
            if (!seedCurrentConfig(req, &cfg, sizeof(cfg))) {
                return ControlStatus::ErrBadArg;
            }
            copyKnownPrefix(&cfg, sizeof(cfg), body, bodyLen);

            if (validateBmsType(cfg.bmsType) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            char macText[18];
            macBytesToString(cfg.bmsMac, macText);
            // A configured type needs a MAC.
            if (cfg.bmsType != BmsTypeNone && macText[0] == '\0') {
                return ControlStatus::ErrBadArg;
            }
            if (validateBmsAlerts(cfg.lowCellDeltaGateMv, cfg.maxDeltaMv, cfg.tempLimitC) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            settings.setBmsType(cfg.bmsType);
            settings.setBmsMac(macText);
            settings.setBmsAlertDeltaGateMv(cfg.lowCellDeltaGateMv);
            settings.setBmsAlertMaxDeltaMv(cfg.maxDeltaMv);
            settings.setBmsAlertTempLimitC(cfg.tempLimitC);
            settings.save();
            return ControlStatus::Ok;
        }
        case ConfigGroup::System: {
            ConfigSystem cfg;
            if (!seedCurrentConfig(req, &cfg, sizeof(cfg))) {
                return ControlStatus::ErrBadArg;
            }
            copyKnownPrefix(&cfg, sizeof(cfg), body, bodyLen);

            if (validateSystem(cfg.buzzerVolume, cfg.throttleSource) != SettingsError::None) {
                return ControlStatus::ErrBadArg;
            }
            settings.setBuzzerVolume(cfg.buzzerVolume);
            settings.save();
            // Without this, the new volume is persisted but inaudible until
            // the next reboot.
            buzzer.setVolume(cfg.buzzerVolume);
            return ControlStatus::Ok;
        }
    }
    return ControlStatus::ErrBadArg;
}

void BleControl::enqueueDfuData(const uint8_t* data, size_t len) {
    // [offset u32 LE][data...]
    if (data == nullptr || len <= 4) {
        return;
    }

    // Nothing below may touch DfuFlash unless a transfer is actually running.
    // DFU_ABORT is dispatched on the loop task while packets can still be in
    // flight, and it detaches the stream -- so this gate, not just the
    // accessors' own null checks, is what keeps a stray packet out.
    if (dfu_.state() != DfuState::Receiving) {
        return;
    }

    uint32_t offset = 0;
    memcpy(&offset, data, sizeof(offset));

    const uint8_t* body    = data + 4;
    const uint32_t bodyLen = (uint32_t) (len - 4);

    // Room is checked BEFORE the offset is accepted. acceptOffset() advances
    // the accepted count, and if staging then failed the client would be told
    // bytes were taken that never reached flash. With a stream buffer, free
    // space can only grow between the check and the send (the reader frees it),
    // so hasRoom() is conservative and stage() cannot fail after it passes.
    if (!DfuFlash::hasRoom(bodyLen)) {
        return;   // stage full; the client restarts from received()
    }
    if (!dfu_.acceptOffset(offset, bodyLen)) {
        return;   // gap, resend, or overshoot -- all dropped, never buffered
    }

    DfuFlash::stage(body, bodyLen);   // cannot fail: room was checked above
    dfu_.accumulate(body, bodyLen);
}

void BleControl::serviceDfu() {
    // First, and before any early return: abort() and finish() only DETACH
    // the stream buffer, because they run on this task while a BLE callback
    // may still be inside stage(). This is what actually frees it, one full
    // loop iteration later. It also has to run when the session is no longer
    // Receiving -- which is precisely when a buffer is waiting to be freed.
    DfuFlash::releaseIfRetired();

    if (dfuRebootPending_) {
        if (millis() - dfuCommittedMs_ < DFU_REBOOT_DELAY_MS) {
            return;   // the session is Ready: nothing left to flush
        }
        dfuRebootPending_ = false;
        Serial.println("[BleControl] DFU committed, restarting");
        ESP.restart();
        return;
    }

    if (dfu_.state() != DfuState::Receiving || DfuFlash::stagedBytes() == 0) {
        return;
    }

    // Update.write() erases a flash block on boundaries and blocks for
    // ~150 ms. That is why it runs here and not in the BLE callback.
    if (!DfuFlash::flush()) {
        Serial.println("[BleControl] DFU flash write failed");
        DfuFlash::abort();
        dfu_.markError();
    }
}

ControlStatus BleControl::handleDfu(const QueuedRequest& req, uint8_t* out, uint8_t& outLen) {
    switch (req.op) {
        case ControlOp::DfuBegin: {
            if (req.len < sizeof(DfuBeginRequest)) {
                return ControlStatus::ErrBadArg;
            }
            DfuBeginRequest begin;
            memcpy(&begin, req.payload, sizeof(begin));

            if (!dfu_.begin(begin.size, begin.crc32)) {
                return ControlStatus::ErrBadArg;   // zero, or larger than a slot
            }
            // Update.begin() resolves the OTA partition and resets state; it
            // does NOT erase -- the erase is lazy, per block, inside write().
            // So there is nothing here worth deferring.
            if (!DfuFlash::begin(begin.size)) {
                dfu_.markError();
                return ControlStatus::ErrState;
            }

            DfuBeginResponse resp;
            resp.chunkSize = dfuChunkSize();
            memcpy(out, &resp, sizeof(resp));
            outLen = sizeof(resp);
            return ControlStatus::Ok;
        }

        case ControlOp::DfuCommit: {
            if (!dfu_.commitAllowed()) {
                // Short, or the CRC over what was written does not match what
                // DFU_BEGIN promised.
                return ControlStatus::ErrState;
            }
            dfu_.markVerifying();
            if (!DfuFlash::flush() || !DfuFlash::finish()) {
                // ErrState alone cannot tell a short image from a failed
                // write. Update carries the reason; print it.
                Serial.printf("[BleControl] DFU commit failed: %s\n",
                              Update.errorString());
                dfu_.markError();
                return ControlStatus::ErrState;
            }
            dfu_.markReady();
            dfuRebootPending_ = true;   // answer first, restart a second later
            dfuCommittedMs_ = millis();
            return ControlStatus::Ok;
        }

        case ControlOp::DfuAbort:
            DfuFlash::abort();
            dfu_.abort();
            return ControlStatus::Ok;

        case ControlOp::DfuStatus: {
            DfuStatusResponse resp;
            resp.state     = (uint8_t) dfu_.state();
            resp.received  = dfu_.received();
            resp.chunkSize = dfuChunkSize();
            memcpy(out, &resp, sizeof(resp));
            outLen = sizeof(resp);
            return ControlStatus::Ok;
        }

        default:
            return ControlStatus::ErrBadOp;
    }
}

bool BleControl::dfuTransferActive() const {
    const DfuState s = dfu_.state();
    return s == DfuState::Receiving || s == DfuState::Verifying;
}

ControlStatus BleControl::handleLogs(const QueuedRequest& req, uint8_t* out, uint8_t& outLen) {
    const uint16_t mtu = bleServerHost.getNegotiatedMtu();

    switch (req.op) {
        case ControlOp::LogList: {
            LogNameRef cursor;
            if (!decodeLogNameField(req.payload, req.len, cursor)) {
                return ControlStatus::ErrBadArg;
            }
            if (cursor.len > 0 && !isValidLogName((const char*) cursor.name, cursor.len)) {
                return ControlStatus::ErrBadArg;
            }
            logPage_.reset((const char*) cursor.name, cursor.len);
            LogStore::list(logPage_);
            // 0 only below MTU 48, which the app never negotiates.
            const size_t n = logPage_.encode(out, rspPayloadLimit(mtu),
                                             LogStore::usedBytes(), LogStore::totalBytes());
            if (n == 0) {
                return ControlStatus::ErrBadArg;
            }
            outLen = (uint8_t) n;
            return ControlStatus::Ok;
        }

        case ControlOp::LogRead: {
            LogReadRequest r;
            if (!decodeLogReadRequest(req.payload, req.len, r) ||
                !isValidLogName((const char*) r.name.name, r.name.len)) {
                return ControlStatus::ErrBadArg;
            }
            const char* name = (const char*) r.name.name;
            // Release the Logger's write handle so LittleFS reports the real
            // size. Unreachable while armed (reads are refused), but cheap,
            // and it removes the dependency on that reasoning.
            logger.closeLogFile();

            uint32_t fileSize = 0;
            if (!LogStore::fileSize(name, r.name.len, fileSize)) {
                return ControlStatus::ErrNotFound;
            }
            if (r.offset > fileSize) {
                return ControlStatus::ErrBadArg;
            }
            const uint8_t n = logReadDataLength(r.maxLen, mtu, fileSize, r.offset);
            memcpy(out,     &r.offset, 4);
            memcpy(out + 4, &fileSize, 4);
            if (n > 0 && LogStore::read(name, r.name.len, r.offset, out + 8, n) != n) {
                // The file changed or vanished between stat and read. The app
                // retries ErrBusy; it would treat a short chunk as data.
                return ControlStatus::ErrBusy;
            }
            outLen = (uint8_t) (8 + n);
            return ControlStatus::Ok;
        }

        case ControlOp::LogDelete: {
            LogNameRef name;
            if (!decodeLogNameField(req.payload, req.len, name) ||
                !isValidLogName((const char*) name.name, name.len)) {
                return ControlStatus::ErrBadArg;
            }
            logger.closeLogFile();
            return LogStore::remove((const char*) name.name, name.len)
                ? ControlStatus::Ok
                : ControlStatus::ErrNotFound;
        }

        case ControlOp::LogDeleteAll:
            LogStore::removeAll();
            // Re-create the Logger's next file so a later arm does not open
            // a deleted one.
            logger.afterLogFilesClearedFromStorage();
            return ControlStatus::Ok;

        default:
            return ControlStatus::ErrBadOp;
    }
}

ControlStatus BleControl::handleAction(const QueuedRequest& req, uint8_t* out, uint8_t& outLen) {
    switch (req.op) {
        case ControlOp::DfuBegin:
        case ControlOp::DfuCommit:
        case ControlOp::DfuAbort:
        case ControlOp::DfuStatus:
            return handleDfu(req, out, outLen);

        case ControlOp::SessionReset:
            // HourMeter applies this on its next tick; the counter is RAM-only.
            hourMeter.requestReset();
            return ControlStatus::Ok;

        case ControlOp::BmsScanStart:
            return bluetoothBms.startWebScan() ? ControlStatus::Ok : ControlStatus::ErrBusy;

        case ControlOp::BmsScanStatus: {
            // [status u8][resultCount u8] then, per result, [mac 6][rssi i8][type u8].
            const uint8_t count = bluetoothBms.getWebScanResultCount();
            const BluetoothBmsScanResult* results = bluetoothBms.getWebScanResults();
            out[0] = bluetoothBms.getWebScanStatus();
            out[1] = count;
            outLen = 2;
            for (uint8_t i = 0; i < count; i++) {
                if ((size_t) outLen + 8 > CONTROL_MAX_PAYLOAD) {
                    break;  // truncate rather than overflow; count says how many existed
                }
                macStringToBytes(results[i].mac, out + outLen);
                outLen += 6;
                out[outLen++] = (uint8_t) (int8_t) results[i].rssi;
                out[outLen++] = results[i].detectedType;
            }

            // On failure, append the reason as a NUL-terminated string after
            // the result list. Without it a client can say a scan failed and
            // never why, which is what made the async-disconnect bug a
            // guessing game from the app side. Appended, so a client that
            // stops reading after `count` results is unaffected.
            if (out[0] == BluetoothBmsScanError) {
                const char* reason = bluetoothBms.getWebScanError();
                const size_t room = CONTROL_MAX_PAYLOAD - outLen;
                if (reason != nullptr && reason[0] != '\0' && room > 1) {
                    const size_t n = strnlen(reason, room - 1);
                    memcpy(out + outLen, reason, n);
                    outLen += (uint8_t) n;
                    out[outLen++] = '\0';
                }
            }
            return ControlStatus::Ok;
        }

        case ControlOp::BmsScanResult: {
            // What BMS_SCAN_STATUS cannot fit in eight bytes a result: the
            // advertised name and service UUIDs, one result per request.
            if (req.len < 1) {
                return ControlStatus::ErrBadArg;
            }
            const uint8_t index = req.payload[0];
            if (index >= bluetoothBms.getWebScanResultCount()) {
                return ControlStatus::ErrBadArg;
            }
            const BluetoothBmsScanResult& r = bluetoothBms.getWebScanResults()[index];
            uint8_t mac[6];
            macStringToBytes(r.mac, mac);
            const size_t n = encodeBmsScanResult(
                out, rspPayloadLimit(bleServerHost.getNegotiatedMtu()), mac,
                (int8_t) r.rssi, r.detectedType,
                r.name.c_str(), r.name.length(),
                r.advertisedServices.c_str(), r.advertisedServices.length());
            if (n == 0) {
                return ControlStatus::ErrBadArg;
            }
            outLen = (uint8_t) n;
            return ControlStatus::Ok;
        }

        case ControlOp::BmsDetect: {
            if (req.len < 6) {
                return ControlStatus::ErrBadArg;
            }
            char macText[18];
            macBytesToString(req.payload, macText);
            out[0] = bluetoothBms.detectBmsTypeByMac(String(macText));
            outLen = 1;
            return ControlStatus::Ok;
        }

        case ControlOp::BuzzerPreview: {
            if (req.len < 1 || req.payload[0] > 100) {
                return ControlStatus::ErrBadArg;
            }
            buzzer.setVolume(req.payload[0]);
            sound.play(SoundEvent::VolumePreview);
            return ControlStatus::Ok;
        }

        case ControlOp::SetTime: {
            // Payload is epoch milliseconds as i64 little-endian.
            if (req.len < 8) {
                return ControlStatus::ErrBadArg;
            }
            int64_t epochMs = 0;
            memcpy(&epochMs, req.payload, sizeof(epochMs));
            if (epochMs <= 1577836800000LL) {  // sanity: must be after 2020-01-01
                return ControlStatus::ErrBadArg;
            }
            struct timeval tv;
            tv.tv_sec  = (time_t) (epochMs / 1000);
            tv.tv_usec = (suseconds_t) ((epochMs % 1000) * 1000);
            settimeofday(&tv, nullptr);
            return ControlStatus::Ok;
        }

        case ControlOp::PinChange: {
            // [currentLen u8][current...][newLen u8][new...]
            if (req.len < 2) {
                return ControlStatus::ErrBadArg;
            }
            const uint8_t currentLen = req.payload[0];
            if ((size_t) 1 + currentLen + 1 > req.len) {
                return ControlStatus::ErrBadArg;
            }
            const uint8_t newLen = req.payload[1 + currentLen];
            if ((size_t) 1 + currentLen + 1 + newLen > req.len) {
                return ControlStatus::ErrBadArg;
            }
            if (newLen < 4 || newLen > 8) {
                return ControlStatus::ErrBadArg;
            }

            const String expected = settings.getConfigPin();
            if (currentLen != expected.length() ||
                memcmp(req.payload + 1, expected.c_str(), currentLen) != 0) {
                return ControlStatus::ErrAuth;
            }

            char newPin[9] = {0};
            memcpy(newPin, req.payload + 1 + currentLen + 1, newLen);
            settings.setConfigPin(String(newPin));
            settings.save();
            return ControlStatus::Ok;
        }

#if IS_TMOTOR
        case ControlOp::TmotorDirForward:
        case ControlOp::TmotorDirReverse: {
            if (canbus.getEscNodeId() == 0) {
                return ControlStatus::ErrState;   // ESC not on the bus yet
            }
            tmotorCan.sendDirectionSet(req.op == ControlOp::TmotorDirForward);
            return ControlStatus::Ok;
        }
#endif

        default:
            return ControlStatus::ErrBadOp;
    }
}
