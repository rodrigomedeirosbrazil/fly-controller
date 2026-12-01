#include "BluetoothBms.h"
#include "../config.h"
#include "../DalyBms/DalyBms.h"
#include "../JbdBms/JbdBms.h"
#include "../JkBms/JkBms.h"
#include "../AntBms/AntBms.h"
#include "../AntBms/AntBmsParser.h"
#include "../Settings/Settings.h"
#include "../BleServerHost/BleServerHost.h"
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLEDevice.h>

namespace {
constexpr char JBD_SCAN_SERVICE_UUID[]  = "0000ff00-0000-1000-8000-00805f9b34fb";
constexpr char DALY_SCAN_SERVICE_UUID[] = "0000fff0-0000-1000-8000-00805f9b34fb";
constexpr char JK_SCAN_SERVICE_UUID[]   = "0000ffe0-0000-1000-8000-00805f9b34fb";
constexpr uint32_t WEB_SCAN_DURATION_SECONDS = 5;
} // namespace

void BluetoothBms::init() {
    clearWebScanResults();
}

void BluetoothBms::update() {
    // Phase two of a scan request has to run before the busy guard below,
    // which is exactly what it is waiting behind.
    if (scanPendingDisconnect_) {
        serviceScanStart();
        return;
    }

    if (isWebScanBusy()) {
        return;
    }

    const uint8_t activeType = getActiveType();
    const String mac = settings.getBmsMac();

    // Lazy-init the selected backend exactly once (init() is idempotent).
    if (activeType == BmsTypeJbd) {
        jbdBms.init();
    } else if (activeType == BmsTypeDaly) {
        dalyBms.init();
    } else if (activeType == BmsTypeJk) {
        jkBms.init();
    } else if (activeType == BmsTypeAnt) {
        antBms.init();
    }

    // setEnabled() and update() are no-ops on uninitialized backends.
    jbdBms.setMacAddress(mac);
    jbdBms.setEnabled(activeType == BmsTypeJbd);

    dalyBms.setMacAddress(mac);
    dalyBms.setEnabled(activeType == BmsTypeDaly);

    jkBms.setMacAddress(mac);
    jkBms.setEnabled(activeType == BmsTypeJk);

    antBms.setMacAddress(mac);
    antBms.setEnabled(activeType == BmsTypeAnt);

    if (activeType == BmsTypeJbd) {
        jbdBms.update();
    } else if (activeType == BmsTypeDaly) {
        dalyBms.update();
    } else if (activeType == BmsTypeJk) {
        jkBms.update();
    } else if (activeType == BmsTypeAnt) {
        antBms.update();
    }
}

bool BluetoothBms::isConnected() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.isConnected();
    if (activeType == BmsTypeDaly) return dalyBms.isConnected();
    if (activeType == BmsTypeJk)   return jkBms.isConnected();
    if (activeType == BmsTypeAnt)   return antBms.isConnected();
    return false;
}

bool BluetoothBms::hasData() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.hasData();
    if (activeType == BmsTypeDaly) return dalyBms.hasData();
    if (activeType == BmsTypeJk)   return jkBms.hasData();
    if (activeType == BmsTypeAnt)   return antBms.hasData();
    return false;
}

const char* BluetoothBms::getConnectionState() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJk) return jkBms.getStateName();
    if (activeType == BmsTypeAnt) return antBms.getStateName();
    if (activeType == BmsTypeJbd || activeType == BmsTypeDaly) {
        return isConnected() ? "connected" : "connecting";
    }
    return "none";
}

bool BluetoothBms::hasCellData() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.hasCellData();
    if (activeType == BmsTypeDaly) return dalyBms.hasCellData();
    if (activeType == BmsTypeJk)   return jkBms.hasCellData();
    if (activeType == BmsTypeAnt)   return antBms.hasCellData();
    return false;
}

uint32_t BluetoothBms::getPackVoltageMilliVolts() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getPackVoltageMilliVolts();
    if (activeType == BmsTypeDaly) return dalyBms.getPackVoltageMilliVolts();
    if (activeType == BmsTypeJk)   return jkBms.getPackVoltageMilliVolts();
    if (activeType == BmsTypeAnt)   return antBms.getPackVoltageMilliVolts();
    return 0;
}

int32_t BluetoothBms::getPackCurrentMilliAmps() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getPackCurrentMilliAmps();
    if (activeType == BmsTypeDaly) return dalyBms.getPackCurrentMilliAmps();
    if (activeType == BmsTypeJk)   return jkBms.getPackCurrentMilliAmps();
    if (activeType == BmsTypeAnt)   return antBms.getPackCurrentMilliAmps();
    return 0;
}

uint8_t BluetoothBms::getSoCPercent() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getSoCPercent();
    if (activeType == BmsTypeDaly) return dalyBms.getSoCPercent();
    if (activeType == BmsTypeJk)   return jkBms.getSoCPercent();
    if (activeType == BmsTypeAnt)   return antBms.getSoCPercent();
    return 0;
}

uint8_t BluetoothBms::getCellCount() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getCellCount();
    if (activeType == BmsTypeDaly) return dalyBms.getCellCount();
    if (activeType == BmsTypeJk)   return jkBms.getCellCount();
    if (activeType == BmsTypeAnt)   return antBms.getCellCount();
    return 0;
}

uint32_t BluetoothBms::getDesignCapacityMah() const {
    // Every driver clears its decoded values on disconnect; the link check
    // stays as a second guard so a stale capacity can never re-sync.
    if (!isConnected() || !hasData()) return 0;
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd) return jbdBms.getDesignCapacityMahl();
    if (activeType == BmsTypeJk)  return jkBms.getDesignCapacityMah();
    if (activeType == BmsTypeAnt)  return antBms.getDesignCapacityMah();
    // Daly: the decoded status block has no nominal capacity.
    return 0;
}

uint32_t BluetoothBms::getRejectedFrameCount() const { return jkBms.getRejectedFrameCount(); }

uint32_t BluetoothBms::getStaleClearCount() const { return jkBms.getStaleClearCount(); }

uint8_t BluetoothBms::getTempCount() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getNtcCount();
    if (activeType == BmsTypeDaly) return dalyBms.getTempCount();
    if (activeType == BmsTypeJk)   return jkBms.getTempCount();
    if (activeType == BmsTypeAnt)   return antBms.getTempCount();
    return 0;
}

int16_t BluetoothBms::getTempCelsius(uint8_t index) const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getNtcTempCelsius(index);
    if (activeType == BmsTypeDaly) return dalyBms.getTempCelsius(index);
    if (activeType == BmsTypeJk)   return jkBms.getTempCelsius(index);
    if (activeType == BmsTypeAnt)   return antBms.getTempCelsius(index);
    return 0;
}

uint16_t BluetoothBms::getCellVoltageMilliVolts(uint8_t index) const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getCellVoltageMilliVolts(index);
    if (activeType == BmsTypeDaly) return dalyBms.getCellVoltageMilliVolts(index);
    if (activeType == BmsTypeJk)   return jkBms.getCellVoltageMilliVolts(index);
    if (activeType == BmsTypeAnt)   return antBms.getCellVoltageMilliVolts(index);
    return 0;
}

uint16_t BluetoothBms::getCellMinMilliVolts() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getCellMinMilliVolts();
    if (activeType == BmsTypeDaly) return dalyBms.getCellMinMilliVolts();
    if (activeType == BmsTypeJk)   return jkBms.getCellMinMilliVolts();
    if (activeType == BmsTypeAnt)   return antBms.getCellMinMilliVolts();
    return 0;
}

uint16_t BluetoothBms::getCellMaxMilliVolts() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getCellMaxMilliVolts();
    if (activeType == BmsTypeDaly) return dalyBms.getCellMaxMilliVolts();
    if (activeType == BmsTypeJk)   return jkBms.getCellMaxMilliVolts();
    if (activeType == BmsTypeAnt)   return antBms.getCellMaxMilliVolts();
    return 0;
}

uint16_t BluetoothBms::getCellDeltaMilliVolts() const {
    const uint8_t activeType = getActiveType();
    if (activeType == BmsTypeJbd)  return jbdBms.getCellDeltaMilliVolts();
    if (activeType == BmsTypeDaly) return dalyBms.getCellDeltaMilliVolts();
    if (activeType == BmsTypeJk)   return jkBms.getCellDeltaMilliVolts();
    if (activeType == BmsTypeAnt)   return antBms.getCellDeltaMilliVolts();
    return 0;
}

uint8_t BluetoothBms::getActiveType() const {
    return settings.getBmsType();
}

bool BluetoothBms::startWebScan() {
    if (!BLEDevice::getInitialized()) {
        resetWebScanState(BluetoothBmsScanError);
        strlcpy(webScanError_, "BLE stack is not initialized", sizeof(webScanError_));
        return false;
    }

    if (isWebScanBusy()) {
        return true;
    }

    clearWebScanResults();
    webScanStatus_ = BluetoothBmsScanScanning;

    jbdBms.setEnabled(false);
    dalyBms.setEnabled(false);
    jkBms.setEnabled(false);
    antBms.setEnabled(false);
    pauseTelemetryAdvertisingForScan();

    // Phase one ends here. setEnabled(false) reaches the backends'
    // applyResetConnectionLocked(), which calls pClient_->disconnect() -- and
    // that is asynchronous. Starting the scan in this same call begins it
    // while the client link is still tearing down, and the scan then finds
    // nothing, every time, whenever a BMS was configured. update() runs the
    // second phase once the backends have let go.
    scanPendingDisconnect_ = true;
    scanPendingSinceMs_    = millis();
    return true;
}

bool BluetoothBms::backendsDisconnected() const {
    return !jbdBms.isConnected() && !dalyBms.isConnected() && !jkBms.isConnected() &&
           !antBms.isConnected();
}

void BluetoothBms::serviceScanStart() {
    const bool timedOut =
        (millis() - scanPendingSinceMs_) >= SCAN_DISCONNECT_TIMEOUT_MS;

    if (!backendsDisconnected() && !timedOut) {
        return;   // still tearing down; try again next tick
    }

    // On timeout, scan anyway rather than leaving the pilot with a request
    // that never resolves. A degraded scan is recoverable; a wedged one is
    // not, and the result list will show it came back thin.
    scanPendingDisconnect_ = false;

    if (!beginBleScan()) {
        resetWebScanState(BluetoothBmsScanError);
        strlcpy(webScanError_, "Failed to start BLE scan", sizeof(webScanError_));
        resumeTelemetryAdvertisingAfterScan();
    }
}

bool BluetoothBms::beginBleScan() {
    BLEScan* scan = BLEDevice::getScan();
    scan->stop();
    scan->clearResults();
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    return scan->start(WEB_SCAN_DURATION_SECONDS, BluetoothBms::onWebScanComplete, false);
}

void BluetoothBms::clearWebScanResults() {
    for (uint8_t i = 0; i < MAX_WEB_SCAN_RESULTS; i++) {
        webScanResults_[i].mac = "";
        webScanResults_[i].name = "";
        webScanResults_[i].rssi = 0;
        webScanResults_[i].detectedType = BmsTypeNone;
        webScanResults_[i].advertisedServices = "";
    }
    webScanResultCount_ = 0;
    resetWebScanState(BluetoothBmsScanIdle);
}

uint8_t BluetoothBms::getWebScanStatus() const {
    return webScanStatus_;
}

const char* BluetoothBms::getWebScanError() const {
    return webScanError_;
}

uint8_t BluetoothBms::getWebScanResultCount() const {
    return webScanResultCount_;
}

const BluetoothBmsScanResult* BluetoothBms::getWebScanResults() const {
    return webScanResults_;
}

bool BluetoothBms::isWebScanBusy() const {
    return webScanStatus_ == BluetoothBmsScanScanning;
}

uint8_t BluetoothBms::detectBmsTypeByMac(const String& macAddress) {
    String mac = macAddress;
    mac.trim();

    if (!BLEDevice::getInitialized() || !isValidMacAddress(mac)) {
        return BmsTypeNone;
    }

    jbdBms.setEnabled(false);
    dalyBms.setEnabled(false);
    jkBms.setEnabled(false);
    antBms.setEnabled(false);
    pauseTelemetryAdvertisingForScan();

    uint8_t detectedType = BmsTypeNone;
    BLEClient* probeClient = BLEDevice::createClient();
    if (probeClient != nullptr) {
        BLEAddress addr(mac.c_str());
        if (probeClient->connect(addr)) {
            if (probeClient->getService(DALY_SCAN_SERVICE_UUID) != nullptr) {
                detectedType = BmsTypeDaly;
            } else if (probeClient->getService(JBD_SCAN_SERVICE_UUID) != nullptr) {
                detectedType = BmsTypeJbd;
            // An ANT also serves FFE0 and is reported as JK here; the
            // fly-app uses the scan, which classifies ANT by name.
            } else if (probeClient->getService(JK_SCAN_SERVICE_UUID) != nullptr) {
                detectedType = BmsTypeJk;
            }
            probeClient->disconnect();
        }
        delete probeClient;
    }

    resumeTelemetryAdvertisingAfterScan();
    return detectedType;
}

void BluetoothBms::resetWebScanState(uint8_t status) {
    webScanStatus_ = status;
    webScanError_[0] = '\0';
}

void BluetoothBms::pauseTelemetryAdvertisingForScan() {
    telemetryAdvertisingPausedForScan_ = true;
    bleServerHost.setAdvertisingEnabled(false);
}

void BluetoothBms::resumeTelemetryAdvertisingAfterScan() {
    if (!telemetryAdvertisingPausedForScan_) {
        return;
    }
    telemetryAdvertisingPausedForScan_ = false;
    bleServerHost.setAdvertisingEnabled(true);
}

void BluetoothBms::completeWebScan() {
    BLEScan* scan = BLEDevice::getScan();
    BLEScanResults results = scan->getResults();

    for (int i = 0; i < results.getCount(); i++) {
        BLEAdvertisedDevice device = results.getDevice(i);
        uint8_t detectedType = BmsTypeNone;
        String advertisedServices = "";
        const String name = device.haveName() ? String(device.getName().c_str()) : "";

        const int serviceUuidCount = device.getServiceUUIDCount();
        for (int serviceIndex = 0; serviceIndex < serviceUuidCount; serviceIndex++) {
            const String serviceUuid = String(device.getServiceUUID(serviceIndex).toString().c_str());
            if (advertisedServices.length() > 0) {
                advertisedServices += ", ";
            }
            advertisedServices += serviceUuid;
        }

        if (antNameLooksLikeAnt(name.c_str())) {
            detectedType = BmsTypeAnt;
        } else if (device.isAdvertisingService(BLEUUID(JBD_SCAN_SERVICE_UUID))) {
            detectedType = BmsTypeJbd;
        } else if (device.isAdvertisingService(BLEUUID(DALY_SCAN_SERVICE_UUID))) {
            detectedType = BmsTypeDaly;
        } else if (device.isAdvertisingService(BLEUUID(JK_SCAN_SERVICE_UUID))) {
            detectedType = BmsTypeJk;
        }

        const String mac = String(device.getAddress().toString().c_str());
        tryStoreScanResult(mac, name, device.getRSSI(), detectedType, advertisedServices);
    }

    scan->clearResults();
    webScanStatus_ = BluetoothBmsScanComplete;
    resumeTelemetryAdvertisingAfterScan();
}

void BluetoothBms::onWebScanComplete(BLEScanResults scanResults) {
    (void)scanResults;
    bluetoothBms.completeWebScan();
}

bool BluetoothBms::tryStoreScanResult(const String& mac, const String& name, int rssi, uint8_t detectedType, const String& advertisedServices) {
    for (uint8_t i = 0; i < webScanResultCount_; i++) {
        if (webScanResults_[i].mac == mac) {
            if (rssi > webScanResults_[i].rssi) {
                webScanResults_[i].name = name;
                webScanResults_[i].rssi = rssi;
                webScanResults_[i].detectedType = detectedType;
                webScanResults_[i].advertisedServices = advertisedServices;
            }
            return true;
        }
    }

    if (webScanResultCount_ >= MAX_WEB_SCAN_RESULTS) {
        return false;
    }

    webScanResults_[webScanResultCount_].mac = mac;
    webScanResults_[webScanResultCount_].name = name;
    webScanResults_[webScanResultCount_].rssi = rssi;
    webScanResults_[webScanResultCount_].detectedType = detectedType;
    webScanResults_[webScanResultCount_].advertisedServices = advertisedServices;
    webScanResultCount_++;
    return true;
}

bool BluetoothBms::isValidMacAddress(const String& macAddress) const {
    if (macAddress.length() != 17) {
        return false;
    }

    for (int i = 0; i < 17; i++) {
        if (i == 2 || i == 5 || i == 8 || i == 11 || i == 14) {
            if (macAddress[i] != ':') {
                return false;
            }
        } else {
            const char c = macAddress[i];
            const bool isHex = (c >= '0' && c <= '9')
                || (c >= 'A' && c <= 'F')
                || (c >= 'a' && c <= 'f');
            if (!isHex) {
                return false;
            }
        }
    }

    return true;
}
