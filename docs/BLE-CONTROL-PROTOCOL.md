# Fly Control BLE Protocol

The **Fly Control** GATT service is the controller's own binary protocol, used
by the [fly-app](https://github.com/rodrigomedeirosbrazil/fly-app) Flutter
client. It carries telemetry, configuration, flight logs, firmware update and
one-off actions. It is the only interface the controller has: the WiFi web
portal no longer exists, and there is no WiFi at all.

It exists alongside the Nordic UART service documented in
[XCTOD-PROTOCOL.md](XCTOD-PROTOCOL.md), which is **append-only**: that CSV
sentence has two positional consumers (XCTrack's hand-written `.xcfg` and
fly-app's `xctod_parser.dart`) with no version handshake, so existing fields
never move and new ones go only at the end. Everything beyond a plain number
for XCTrack lives here instead.

The definition of record is `src/BleControl/ControlProtocol.h`, host-tested by
`test/ControlProtocolTest.cpp`. **This document describes that header; the
header wins if they ever disagree.**

## Implementing the client side

The header is duplicated by hand as Dart in the fly-app repo. There is no
shared package and no code generation, which means:

- Both copies carry `CONTROL_PROTOCOL_VERSION`. Bump it in both repos, in the
  same change, whenever an existing field moves or changes meaning.
- `test/ControlProtocolTest.cpp` here pins every struct offset and every enum
  value. The Dart side should pin the same numbers. Those tests are the only
  thing standing between a field reorder and a phone silently decoding garbage.

Everything is **little-endian** and every struct is `#pragma pack(1)` — no
padding anywhere.

## Discovery

| | |
|---|---|
| Service UUID | `D4CF0001-9B9D-4BFD-8F7F-40C6989D3EA9` |
| Advertised | **No** |

The 31-byte advertising payload cannot hold a second 128-bit UUID, so only the
NUS service UUID is advertised. Connect first, then discover.

**Service presence is the capability handshake.** Firmware older than this
feature simply does not have the service; a client that does not find it should
fall back to parsing the `$XCTOD` sentence. Do not delete that fallback.

| Characteristic | UUID | Properties |
|---|---|---|
| `INFO` | `D4CF0002-9B9D-4BFD-8F7F-40C6989D3EA9` | READ |
| `TELEMETRY` | `D4CF0003-9B9D-4BFD-8F7F-40C6989D3EA9` | NOTIFY |
| `CMD` | `D4CF0004-9B9D-4BFD-8F7F-40C6989D3EA9` | WRITE |
| `RSP` | `D4CF0005-9B9D-4BFD-8F7F-40C6989D3EA9` | NOTIFY |
| `DFU` | `D4CF0006-9B9D-4BFD-8F7F-40C6989D3EA9` | WRITE WITHOUT RESPONSE |

`DFU` carries firmware images only — see *Firmware update*. Logs travel over
`CMD`/`RSP`.

Request an MTU of 247. Every reply is sized to fit **one notification at the
negotiated MTU**: payload ≤ `min(240, MTU − 7)`. iOS settles at 185 (178-byte
payloads), Android usually 247. There is no fragmentation layer. Measured
working on a Galaxy A12 (API 31).

## `INFO` — 53 bytes, read once

Static for the whole session; the firmware writes it at boot.

| Offset | Type | Field |
|---|---|---|
| 0 | `uint8` | `protocolVersion` — `CONTROL_PROTOCOL_VERSION` |
| 1 | `uint8` | `controllerType` — 1 = XAG, 2 = Hobbywing, 3 = Tmotor |
| 2 | `uint16` | `capabilities` |
| 4 | `char[24]` | `appVersion` — firmware version, NUL-padded |
| 28 | `char[12]` | `buildDate` — compiler `__DATE__`, e.g. `Sep 12 2026`, NUL-padded |
| 40 | `char[9]` | `buildTime` — compiler `__TIME__`, e.g. `12:46:03`, NUL-padded |
| 49 | `uint16` | `defaultDividerRatioX100` — the factory voltage-divider ratio × 100 |
| 51 | `uint16` | `defaultReferenceCurrentA` — the factory reference current, A (90 Tmotor, 90 Hobbywing, 75 XAG) |

`defaultDividerRatioX100` lets a client tell a calibrated ratio from the
default and restore it with `CFG_SET` Power. `defaultReferenceCurrentA`
likewise lets the client restore the factory reference current with `CFG_SET`
Power.

`buildDate`/`buildTime` are appended at the end, so a client written against
the 28-byte layout keeps working unchanged — read `min(received, known)` here
as everywhere else. They matter because only CI-tagged images carry a real
`appVersion`; every local build reports `dev`, and then the build stamp is the
only thing that answers "is this the image I just flashed?".

Capability bits:

| Bit | Meaning |
|---|---|
| `0x0001` | CAN telemetry (RPM and current are real) |
| `0x0002` | Battery voltage sensor present |
| `0x0004` | Motor temp source is selectable |
| `0x0008` | retired — remote throttle link (ESP-NOW remote removed 2026-11-17); reserved, never set |

`protocolVersion` is bumped only when an existing field moves or changes
meaning — precisely the case the append rule does *not* rescue, since
appending saves nothing if offsets shifted underneath. It is currently **2**
(see "Protocol v2" below), and a client that decodes only some versions must
check it: a v1 decoder reading v2 would show the pack voltage 10 times too
small. The telemetry struct's own `ver` carries the same number.

### Protocol v2 (differences from v1)

Same fields and offsets; pack voltage changes unit and the cell count is new.
This is the complete list.

| Struct | Offset | v1 | v2 |
|---|---|---|---|
| `TELEMETRY` | 14 | `uint16 batteryMv`, 1 mV | `uint16 batteryCv`, 10 mV |
| `Power` group | 2 | `uint16 minVoltageMv` | `uint16 minVoltageCv`, 10 mV |
| `Power` group | 4 | `uint16 maxVoltageMv` | `uint16 maxVoltageCv`, 10 mV |
| `Power` group | 11 | absent | `uint8 seriesCells`, 10–26 |

- `TELEMETRY` stays 79 bytes; the Power group grows from 11 to 12 bytes.
- `bmsPackMv` and the per-cell fields stay in mV.
- mV to 10 mV rounds to nearest, saturating at 65535 (655.35 V).
- **`CFG_SET` Power needs the full 12-byte struct** (13 bytes with the group
  byte). A shorter write is `ERR_BAD_ARG` and changes nothing: this is what
  stops a v1 app, which sends 9 bytes in mV, from storing a wrong voltage.
  Fields appended after v2 are optional again; other groups keep the prefix
  rule.
- Validation: the minimum and the maximum must each be within 2.5–4.5 V times
  `seriesCells`; `seriesCells` outside 10–26 is `ERR_BAD_ARG`.
- A saved change of `seriesCells` re-arms the boot recalibration, so the
  coulomb count is set again from the pack voltage.

## `TELEMETRY` — 79 bytes at 1 Hz

Two rules govern this struct, and together they are what replaces the CSV.

**1. Fixed layout. An unavailable reading is zero with its bit clear, never an
absent field.** Every offset below is constant forever.

**2. Fields are only ever appended at the end, and the reader parses
`min(received, known)`.** New firmware with an old client: the client reads the
prefix it understands and ignores the tail. Old firmware with a new client: the
client sees a short packet and treats the fields beyond it as absent. Neither
breaks. **Decode by offset against the received length — never assume 79.**
`stateFreqHz` was appended after the first release and is the worked example:
firmware without it sends 56 bytes and nothing else changes. The BMS fields at
58–68 are the second: firmware without them sends 58. The remaining-time
fields at 69–73 are the third: firmware without them sends 69. The BMS
capacity at 74–77 is the fourth: firmware without it sends 74. The BMS alerts at 78 are the fifth: firmware without them sends 78.

| Offset | Type | Field | Notes |
|---|---|---|---|
| 0 | `uint8` | `ver` | struct version |
| 1 | `uint8` | `flags` | see below |
| 2 | `uint16` | `validity` | see below |
| 4 | `uint8` | `disarmReason` | see below |
| 5 | `uint8` | `signalStates` | see below |
| 6 | `uint8` | `motorTempSrc` | 0 = none, 1 = CAN, 2 = NTC |
| 7 | `uint8` | `socCc` | % — coulomb counting |
| 8 | `uint8` | `socVolt` | % — from voltage |
| 9 | `uint8` | `throttlePct` | pilot demand 0-100 % (engage gate, continuous rescale, top 3 % of travel = 100 %), not the limited output; no 0 to 5 % jump |
| 10 | `uint8` | `powerPct` | available power after derating: lowest of the battery and ESC ceilings, and of the motor temperature ceiling while it is clipping the pilot (held 10 s) |
| 11 | `uint8` | `powerScale` | disarm-ramp scale |
| 12 | `uint8` | `armCharge` | arming-gesture progress |
| 13 | `uint8` | `limitCauses` | see below |
| 14 | `uint16` | `batteryCv` | pack voltage, 10 mV (v1: `batteryMv`, 1 mV) |
| 16 | `uint16` | `throttleRaw` | raw ADC |
| 18 | `uint16` | `powerKwX10` | kW x 10 |
| 20 | `int32` | `escCurrentMa` | signed: regen is legitimate |
| 24 | `uint32` | `rpm` | |
| 28 | `int32` | `motorTempMc` | millicelsius |
| 32 | `int32` | `escTempMc` | millicelsius |
| 36 | `uint32` | `sessionSec` | flight clock, RAM-only |
| 40 | `uint32` | `hourMeterSec` | lifetime motor-run, persisted |
| 44 | `uint16` | `bmsCellMinMv` | |
| 46 | `uint16` | `bmsCellMaxMv` | |
| 48 | `uint16` | `bmsCellDeltaMv` | |
| 50 | `int16` | `bmsTempMaxC` | |
| 52 | `uint32` | `uptimeSec` | |
| 56 | `uint16` | `stateFreqHz` | state-layer tone in Hz, 0 when none |
| 58 | `uint32` | `bmsPackMv` | BMS pack voltage; validity `Bms` |
| 62 | `int32` | `bmsCurrentMa` | BMS pack current, signed (charge is legitimate); validity `Bms` |
| 66 | `uint8` | `bmsSoc` | %, from the BMS; validity `Bms` |
| 67 | `uint8` | `bmsCellCount` | validity `Bms` |
| 68 | `uint8` | `bmsLinkState` | 0 not configured · 1 idle · 2 connecting · 3 connected; no validity bit |
| 69 | `uint16` | `remainingMin` | remaining **motor** time, whole minutes (floored); 0 when `remainingQuality` is 0. Updates every 10 s |
| 71 | `uint8` | `remainingQuality` | 0 unavailable · 1 voltage estimate (no current reading; approximate, does not follow the throttle) · 2 coulomb count; no validity bit |
| 72 | `uint16` | `avgCurrentDa` | consumption average behind `remainingMin`, 0.1 A; the reference current before the first 10 s of motor time |
| 74 | `uint32` | `bmsDesignCapacityMah` | the BMS's nominal pack capacity, mAh (JBD, JK, ANT; Daly never reports it); validity `BmsCapacity`. Once it has been stable 3 s, is within 1000–65000 and the controller is disarmed (pending while armed), the firmware uses it for coulomb counting instead of the `POWER` capacity, at runtime only; outside that range the bit stays set and the configured capacity is used |
| 78 | `uint8` | `bmsAlerts` | active BMS alerts, informational only (they never limit power or disarm); no validity bit. `0x01` low cell, `0x02` high cell delta, `0x04` high BMS temperature. 0 when the BMS reports no cell or temperature data; a dropped BMS link clears the bits at once. Each bit is debounced 3 s on both edges and has hysteresis (low cell clears at cutoff + 50 mV or delta below gate − 10 mV; delta clears 10 mV below the limit; temperature clears 3 °C below the limit). The low-cell cutoff is the pack minimum voltage divided by `bmsCellCount`, and is off while the cell count is 0. Total struct size is 79 |

Temperatures are millicelsius because that is the unit the firmware uses
everywhere; decigrees would have saved 8 bytes and bought a class of conversion
bug.

### `flags`

| Bit | Meaning |
|---|---|
| `0x01` | Armed |
| `0x02` | Throttle engaged (past the engage hysteresis) |
| `0x04` | Has telemetry |
| `0x08` | Power control enabled |
| `0x10` | BMS connected |
| `0x20` | BMS configured |
| `0x40` | Motor temperature protection off |
| `0x80` | ESC temperature protection off |

`0x40` / `0x80` mean the configured sensor stopped producing a trustworthy
reading (held for 2 s), so that temperature no longer limits power and the
buzzer is alarming. The motor is **not** cut. They clear 2 s after the sensor
is back. Never set while power control is disabled. `0x40` is the only way to
see "motor temp shown from the NTC fallback while CAN is the configured
source": the fallback reading itself is `Valid` in `signalStates`, but it is
not used for derating. Show it as a warning (amber), not as a fault.

### `validity` — availability, not health

This mask answers "does this build and configuration produce this reading at
all", which is a different question from whether a sensor is currently healthy.

| Bit | Meaning |
|---|---|
| `0x0001` | `escCurrentMa` is real |
| `0x0002` | `rpm` is real |
| `0x0004` | `powerKwX10` is real |
| `0x0008` | BMS data present |
| `0x0010` | BMS per-cell data present |
| `0x0020` | BMS nominal capacity present (`bmsDesignCapacityMah`) |

Motor temp, ESC temp and battery voltage deliberately have **no** bit here —
their health is in `signalStates`. A bit would be a second answer to the same
question, populated from a second call site and free to drift. SoC has no bit
either: the firmware has no validity concept for it (`socVolt` follows the
battery-voltage signal state; coulomb counting has none).

Ten bits are spare. Adding one later is **not** a breaking change.

### `signalStates` — sensor health, 2 bits each

| Bits | Signal |
|---|---|
| 5–4 | Motor temperature |
| 3–2 | ESC temperature |
| 1–0 | Battery voltage |

Each value: `0` Absent (not in this build), `1` Stale (no recent reading),
`2` Invalid (physically impossible reading), `3` Valid.

Only `3` means the number can be trusted. Zero is a legitimate reading, so a
client must check the state rather than the value.

### `limitCauses` — which limiter is acting

| Bit | Cause |
|---|---|
| `0x01` | Battery voltage |
| `0x02` | Motor temperature |
| `0x04` | ESC temperature |

A battery or ESC bit means that ceiling is under 100 and is counted in
`powerPct`. The motor bit means the motor temperature ceiling is clipping the
pilot now or did in the last 10 s; only then is it counted in `powerPct`, so
during the hold `powerPct` may already be back at 100.

The motor bit with `powerPct` 0 is the motor emergency cutoff: the reading
kept rising at the limiter's floor, or reached the cutoff temperature still
rising under power. It stays until the motor has cooled and the throttle is
released. There is no dedicated flag for it.

### `disarmReason`

| Value | Code | Meaning |
|---|---|---|
| 0 | — | never disarmed (internal sentinel) |
| 1 | `MANUAL` | pilot disarmed |
| 2 | `THR ERR` | wired throttle reading invalid |
| 3 | `LINK ERR` | reserved — wireless throttle link lost; never sent since the remote was removed |
| 4 | `MOT ERR` | retired — motor temp sensor lost mid-flight |
| 5 | `ESC ERR` | retired — ESC temp sensor lost mid-flight |
| 6 | `BATT ERR` | battery voltage lost mid-flight |
| 7 | `MOT SRC` | retired — motor temp source changed mid-flight |

Values 2–7 are faults and should stay visible until the pilot re-arms.
Current firmware never sends 4, 5 or 7: a lost temperature sensor suspends
that protection and alarms instead (see the `flags` bits `0x40` / `0x80`).
Keep decoding them for older firmware.

## `CMD` / `RSP` — the request protocol

```
CMD  →  [op u8][seq u8][len u8][payload len]
RSP  ←  [op u8][seq u8][status u8][len u8][payload len]
```

`seq` is echoed so a response can be matched to its request. **Start at 1:
`seq = 0` is reserved** for unsolicited events on `RSP`.

Malformed frames get no reply at all — the firmware cannot know which `seq` to
answer. Time out and retry.

### Status codes

| Value | Name | Meaning |
|---|---|---|
| 0 | `Ok` | |
| 1 | `ErrAuth` | PIN not presented on this connection |
| 2 | `ErrBadOp` | unknown opcode |
| 3 | `ErrBadArg` | payload malformed or out of range |
| 4 | `ErrState` | refused in the current state (armed) |
| 5 | `ErrBusy` | a long-running operation holds the resource |
| 6 | `ErrNotFound` | a well-formed log name that does not exist |

`ErrBadOp` is what lets a newer client probe older firmware and degrade rather
than hang. Treat it as "this firmware cannot do that", not as an error to show.

### Authentication

Reads are open; writes need the PIN. Reads cannot change anything; writes can.

- `TELEMETRY`, `INFO` and `CFG_GET` work unauthenticated — show the flight
  panel without ever prompting.
- `LOG_LIST`, `LOG_READ` and `BMS_SCAN_RESULT` are reads and need no PIN;
  `LOG_DELETE` and `LOG_DELETE_ALL` need it.
- `SET_TIME` needs no PIN either. The worst abuse is a wrong timestamp in the
  log — it cannot reach the motor, any setting or the BMS. So the app can sync
  the clock on every connection without prompting. It is still refused while
  armed (see below).
- Everything else answers `ErrAuth` until `AUTH` succeeds.
- **Authentication is per connection and is cleared on disconnect.** Re-send
  `AUTH` after any reconnect.
- **A failed `AUTH` clears an existing session.** Fail closed is deliberate;
  do not retry speculatively with a guessed PIN.

`AUTH` payload is the PIN as raw characters, not NUL-terminated.

### The armed gate

**While the aircraft is armed, requests are refused by default** with
`ErrState`. Only these pass:

| Opcode | Why |
|---|---|
| `AUTH` (`0x01`) | authenticating changes nothing |
| `CFG_GET` (`0x10`) | read-only |
| `BMS_SCAN_STATUS` (`0x22`) | read-only |
| `BMS_SCAN_RESULT` (`0x2B`) | read-only |
| `SESSION_RESET` (`0x20`) | a RAM-only counter that cannot reach the motor |

**`ErrState` is reported before `ErrAuth`**, so a client should never prompt for
a PIN in response to it — the request would be refused either way.

**`ErrBusy` during a firmware transfer.** `LOG_LIST`, `LOG_READ`, `LOG_DELETE`
and `LOG_DELETE_ALL` answer `ErrBusy` while a DFU image is being received; it
is checked after the armed gate and the PIN, so `ErrState` and `ErrAuth` keep
precedence. Retry after the transfer. `BMS_SCAN_RESULT` is not affected.

Note `BMS_DETECT` is *not* in that list despite reading like a query: it drops
the BMS link and blocks on a BLE connect, which can outlast the 10 s task
watchdog and reboot the controller. In flight that cuts the motor.

### Opcodes

| Op | Name | Payload → Response |
|---|---|---|
| `0x01` | `AUTH` | PIN chars → — |
| `0x10` | `CFG_GET` | `[group u8]` → group struct |
| `0x11` | `CFG_SET` | `[group u8][struct prefix]` → — |
| `0x20` | `SESSION_RESET` | — → — |
| `0x21` | `BMS_SCAN_START` | — → — (`ErrBusy` if already scanning) |
| `0x22` | `BMS_SCAN_STATUS` | — → see below |
| `0x23` | `BMS_DETECT` | `[mac 6]` → `[type u8]` |
| `0x24` | `REMOTE_PAIR` | retired — answers `ERR_BAD_OP`, never reuse |
| `0x25` | `REMOTE_FORGET` | retired — answers `ERR_BAD_OP`, never reuse |
| `0x26` | `BUZZER_PREVIEW` | `[volume u8]` (0–100) → — |
| `0x27` | `SET_TIME` | `[epochMs i64]` → — (no PIN; refused while armed) |
| `0x28` | `PIN_CHANGE` | `[curLen u8][cur…][newLen u8][new…]` → — |
| `0x29` | `TMOTOR_DIR_FORWARD` | — → — (Tmotor only) |
| `0x2A` | `TMOTOR_DIR_REVERSE` | — → — (Tmotor only) |
| `0x2B` | `BMS_SCAN_RESULT` | `[index u8]` → see below |
| `0x40` | `LOG_LIST` | `[cursorLen u8][cursor…]` → see *Flight logs* |
| `0x41` | `LOG_READ` | `[offset u32][maxLen u8][nameLen u8][name…]` → `[offset u32][fileSize u32][data…]` |
| `0x42` | `LOG_DELETE` | `[nameLen u8][name…]` → — (`ErrNotFound` if missing) |
| `0x43` | `LOG_DELETE_ALL` | — → — |

On XAG and Hobbywing the two direction opcodes return `ErrBadOp`.

`SET_TIME` rejects anything at or below `1577836800000` (2020-01-01). It needs
no `AUTH` but is refused with `ErrState` while armed: a clock jump mid-flight
would split one flight's log rows across two time bases. Firmware before this
change answers `ErrAuth` to an unauthenticated `SET_TIME`; treat that as "skip
the sync", not as a reason to prompt for the PIN.
`PIN_CHANGE` requires the new PIN to be 4–8 characters and answers `ErrAuth` if
the current one is wrong.

`BMS_SCAN_STATUS` returns `[status u8][count u8]` then, per result,
`[mac 6][rssi i8][type u8]`. The list is truncated to fit one frame while
`count` still reports the true total — so `count` may exceed the entries
present. It carries no names; fetch those one device at a time with
`BMS_SCAN_RESULT`.

`BMS_SCAN_RESULT` takes `[index u8]`, an index into the same list, and returns
`[mac 6][rssi i8][type u8][nameLen u8][name…][svcLen u8][services…]`. The name
is cut at 32 bytes first, then the services string is cut so the whole reply
fits one notification at the negotiated MTU. A UTF-8 name may be cut
mid-character, so decode leniently. An index outside the list answers
`ErrBadArg`.

### Configuration groups

`CFG_GET` and `CFG_SET` work on whole groups, not individual keys, because
values like the thermal start and maximum are only meaningful
validated as a pair.

| Group | Id | Size | Fields |
|---|---|---|---|
| Power | 0 | 12 | `uint16` capacityMah, `uint16` minVoltageCv (10 mV), `uint16` maxVoltageCv (10 mV), `uint8` powerControlEnabled, `uint16` dividerRatioX100, `uint16` referenceCurrentA (offset 9), `uint8` seriesCells (offset 11) |
| Thermal | 1 | 17 | `int32` motorReductionStartMc, `int32` motorMaxMc, `int32` escReductionStartMc, `int32` escMaxMc, `uint8` motorTempSource |
| Bms | 2 | 13 | `uint8` bmsType, `uint8[6]` bmsMac, `uint16` lowCellDeltaGateMv (offset 7), `uint16` maxDeltaMv (offset 9), `int16` tempLimitC (offset 11) |
| System | 3 | 8 | `uint8` buzzerVolume, `uint8` throttleSource (retired, always 0), `uint8[6]` remoteMac (retired, always zero) |

Thermal group note: the limiter holds the motor and ESC temperature just under the two `*MaxMc` values and no longer uses `motorReductionStartMc` / `escReductionStartMc`. Those fields are still stored, returned by `CFG_GET` and validated (start below maximum, as before), but changing them has no effect on the power limit.

While a BMS reports a nominal capacity (telemetry validity `BmsCapacity`) within 1000–65000 mAh, the firmware uses it for coulomb counting instead of the Power group's `capacityMah`. This is runtime only: `capacityMah` is not changed, `CFG_GET` keeps returning the configured value, and a `CFG_SET` of it is stored and used again whenever no BMS reports a capacity. A client should show `bmsDesignCapacityMah` as the capacity in use while the bit is set and the value is in range.

Two encodings differ from how the firmware stores them, because the stored
types cannot be sent raw:

- **`dividerRatioX100`** is the voltage divider ratio times 100.
- **`referenceCurrentA`** is the remaining-flight-time reference current in
  whole amps, 10–300. Learning rewrites it after each flight with at least
  3 minutes of measured motor time and current measured throughout the armed
  session; a flight averaging under 10 A teaches nothing. A `CFG_SET` reseeds
  the in-flight average only when the value actually changes.
- **MAC addresses are 6 raw bytes**, not the 17-character text form. All zero
  means unset.

BMS alert thresholds: `lowCellDeltaGateMv` (the low-cell alert only applies while the cell delta exceeds it) default 100, range 20–500 mV; `maxDeltaMv` default 200, range 50–1000 mV; `tempLimitC` default 55, range 30–80 °C. Out of range is `ERR_BAD_ARG`. There is no ordering check between the gate and the max delta. An older client writing only the first 7 bytes leaves the three thresholds at their stored values.

`bmsType`: 0 none, 1 JBD, 2 Daly, 3 JK, 4 ANT / JNFN (the new `7E A1` protocol). A BMS scan classifies an ANT by its advertised name, because ANT and JK both serve FFE0 and cannot be told apart by UUID. A non-zero type requires a non-zero
MAC or the write is rejected. `throttleSource` is retired: `CFG_GET` returns 0 (wired) and `CFG_SET` accepts only 0, anything else is `ERR_BAD_ARG`. `remoteMac` is always zero on read and ignored on write.
`motorTempSource`: 0 CAN, 1 NTC — only meaningful when the capability bit is
set.

**`CFG_SET` applies only the prefix it receives.** The firmware seeds the
struct from current values and overlays what arrived, so an older client
sending a short struct updates the fields it knows and leaves the rest alone.
A client may therefore send a truncated struct deliberately, except for the
Power group, which must be sent whole (see "Protocol v2"). Ranges are
validated against `Settings/SettingsValidation.h`; a failure is `ErrBadArg`
and nothing is written.

A client must `CFG_GET` a group immediately before writing it. Learning
rewrites `referenceCurrentA` on the controller after each qualifying flight,
so writing back a POWER group read before the flight silently reverts what was
learned (and reseeds the average). Edit the freshly read values, then
`CFG_SET`.

### Events

An `RSP` notification with `seq = 0` is unsolicited.

| Op | Event | Payload |
|---|---|---|
| `0x80` | `EVT_BEEP` | 13 bytes, see below |

| Offset | Type | Field |
|---|---|---|
| 0 | `uint32` | `seq` — monotonic |
| 4 | `uint16` | `frequency` (Hz) |
| 6 | `uint16` | `onMs` |
| 8 | `uint16` | `offMs` |
| 10 | `uint8` | `reps` — 0 = continuous |
| 11 | `uint8` | `layer` — 0 = event, 1 = persistent state |
| 12 | `uint8` | `active` — 1 = started, 0 = stopped |

Beeps are **pushed at the moment they happen**, not polled.

There is **no backfill**: a client that connects mid-flight never sees beeps
that happened before it connected. This is a live feed, not a log.

The `layer` field matters for playback. Layer 0 is a momentary event; layer 1
is a persistent state whose `active` flag toggles a looping tone. An event
should pause a running state tone and resume it afterwards.

**A layer-1 event carries the tone's starting frequency, not its current
one.** The arm-charge and disarm-ramp gestures sweep between 1800 and 2500 Hz,
stepping on every on-to-off edge, and those steps push no event — the ring is
8 slots and the patterns pulse at 60/40 ms, so an event per step would
overwrite itself between notifications. Drive the looping tone's pitch from
`stateFreqHz` in the 1 Hz telemetry instead; the `active` flag still says
whether it should be playing at all.

## Coexistence

The controller's single radio is BLE only (WiFi and ESP-NOW were removed on
2026-11-17): a BLE client to the BMS and this BLE server. `CONFIG_BT_ACL_CONNECTIONS` is 4,
so XCTrack and the app can both be connected while the BMS link is up.

Advertising restarts on connect, which is what makes a second central possible
at all — Bluedroid stops advertising once the first one connects. Advertising
runs at 20–40 ms with no phone connected and slows to 250–400 ms while at least
one is, which a second central still finds quickly.

**Requested phone connection parameters.** On every connection the controller
accepts as peripheral, it requests an interval of 30–45 ms, latency 0 and a 6 s
supervision timeout, which satisfies Apple's accessory rules and Android's
limits. A body between phone and controller can fade the link for a second or
two; iOS defaults to a timeout well under that. If the phone later applies a
timeout under 6 s, the controller re-requests the same parameters **once** per
connection and never again, so the phone keeps the last word. A client may still
ask for different parameters (for example high priority during a firmware update).
The link to the BMS, where the controller is the central, is opened at 60–100 ms,
latency 0, 6 s.

Advertising is suppressed entirely while a BMS scan runs. A client that
disconnects during a scan will not find the controller until the scan finishes.

## Firmware update

Bulk data does **not** go through `CMD`: the queue is four deep, 32 bytes a
slot, drop-newest — a 1.8 MB image would be ~57,000 round trips. It goes to
`D4CF0006-9B9D-4BFD-8F7F-40C6989D3EA9`, **write without response**, as
`[offset u32 LE][data…]`.

Write-without-response is what makes the transfer take a minute rather than
ten. It guarantees nothing, which is why the offset is absolute and in every
packet and the image carries a CRC32.

| Op | Name | Payload → Response | Auth | While armed |
|---|---|---|---|---|
| `0x50` | `DFU_BEGIN` | `[size u32][crc32 u32]` → `[chunkSize u16]` | yes | refused |
| `0x51` | `DFU_COMMIT` | — → — | yes | refused |
| `0x52` | `DFU_ABORT` | — → — | yes | refused |
| `0x53` | `DFU_STATUS` | — → `[state u8][received u32][chunkSize u16]` | **no** | **allowed** |

`state`: `0` idle · `1` receiving · `2` verifying · `3` ready · `4` error.

`chunkSize` is the usable bytes per data packet — the **negotiated** ATT MTU
minus 3. Subtract 4 more for the offset header to get image bytes per packet.
It is reported by both `DFU_BEGIN` and `DFU_STATUS`, so a client that
negotiated its MTU after `DFU_BEGIN` can pick up the larger value.

### Receiving

The controller tracks the **highest contiguous offset accepted**, and that is
what `received` reports. A packet whose offset is not exactly `received` is
**dropped, not buffered** — below it is a resend, above it is a gap, and in
both cases the client is expected to restart from `received` rather than the
controller repairing the sequence. A packet that would overshoot `size` is
dropped too.

Dropping also happens when the controller's staging buffer is momentarily
full. There is no signal for it: poll `DFU_STATUS`, see `received` has not
moved, and resume from there.

### Committing

`DFU_COMMIT` is refused with `ErrState` unless `received == size` **and** the
CRC32 accumulated over the received image matches the one from `DFU_BEGIN`.

On success the controller answers `Ok` and restarts about one second later —
the answer comes first, and the delay gives the notification time to leave the
radio, so a successful update is never reported as a failure. Expect the link
to drop within a couple of seconds.

Firmware older than this rule restarted on the very next loop tick, and the
`Ok` could be lost with it (observed from Chrome over Web Bluetooth). A client
talking to such a controller should treat a commit that times out and is
followed by a disconnect as *probably applied*, and check the version reported
in `INFO` after reconnecting.

Note the CRC is accumulated over the bytes as they arrive, not computed by
reading the flash back. Reading back is impossible here: the ESP32 updater
withholds the first 16 bytes of the image until the transfer is finalised, so
that a partial image is never bootable, and a read-back before that point
would never match.

### What neither side can check

Nothing in an ESP32 image says which controller it is for. XAG, Hobbywing and Tmotor
run different builds and all pass the magic byte, the size and the CRC. Warn the
pilot; the recovery is a USB cable.

## Flight logs

Logs are CSV files on the controller's LittleFS partition. They travel over
`CMD`/`RSP` as **offset reads**: every `LOG_READ` is idempotent, so a lost or
late chunk is simply asked for again. There is no CRC. The link layer
acknowledges both directions here (unlike `DFU`'s write-without-response), the
echoed offset catches a misplaced chunk, and a CRC computed from the same flash
the bytes were read from would detect nothing the transport does not.

**Names** travel without a leading `/` and must be valid: 1–24 characters,
every byte printable ASCII (`0x21`–`0x7E`, so no space), no `/`, no `..`, and
ending in `.csv` or `.txt`. A name that breaks the rule is `ErrBadArg`; a valid
name that does not exist is `ErrNotFound`.

### `LOG_LIST`

Request `[cursorLen u8][cursor…]`. An empty cursor starts from the beginning.

Response:

```
[usedBytes u32][totalBytes u32][fileCount u16][flags u8][n u8]
n × [size u32][nameLen u8][name…]
```

Entries are in ascending byte-wise name order, each strictly greater than the
cursor, and as many as fit one notification at the negotiated MTU (always at
least one when any exist). `flags & 1` means more names follow: pass the last
name received as the next cursor. Zero-byte files are hidden, so `fileCount`
counts only listable files. `usedBytes`/`totalBytes` describe the whole
partition.

### `LOG_READ`

Request `[offset u32][maxLen u8][nameLen u8][name…]`. Response
`[offset u32][fileSize u32][data…]`, where the data length is
`min(maxLen, 232, MTU − 15, fileSize − offset)`.

- `offset == fileSize` answers `Ok` with no data: end of file.
- `offset > fileSize` answers `ErrBadArg`.
- `maxLen == 0` answers `ErrBadArg` (its empty reply would look like end of
  file).

The controller closes the file it is writing before reading, so a download
never races the logger.

### `LOG_DELETE` and `LOG_DELETE_ALL`

`LOG_DELETE` takes `[nameLen u8][name…]` and answers `ErrNotFound` if the file
is missing. `LOG_DELETE_ALL` removes every `.csv` and `.txt` file in the root,
valid name or not.

### Retention

The controller rotates logs by itself. At the start of each log file and every
30 s while logging, if less than **24 KB** of the partition is free it deletes
the oldest log — the smallest name, compared byte-wise, among valid names with
size above zero, never the file currently being written — up to 8 deletions per
check. Legacy clockless `NNNNN.csv` names sort before dated `YYYYMMDD_NNN.csv`
names, so they are rotated first regardless of real age.

So `usedBytes` and `totalBytes` are the truth, and the list can shrink between
visits. Do not cache it across sessions.

Firmware without these opcodes answers `ErrBadOp`; treat it as "logs are not
available over BLE on this firmware".
