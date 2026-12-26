# Xctod BLE Telemetry Protocol

`Xctod` (`src/Xctod/`) broadcasts a proprietary, comma-separated telemetry
sentence over BLE, intended to be read by XCTrack (or any app/instrument
supporting a custom BLE telemetry source) via a fixed-position custom
sentence. It is **not** a standard industry protocol (not LK8000/LXNAV NMEA,
LiveTrack24, or FlyMaster) — the format is defined entirely by field order
in `Xctod::write()`.

The CSV flight log (`src/TelemetryLogger/`, written to LittleFS while
armed) is a separate, shorter format built by its own code: it shares most
readings with the sentence but not the column positions. See
[The CSV log](#the-csv-log) below.

## BLE service

| | |
|---|---|
| Service UUID | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` |
| Characteristic UUID (TX, NOTIFY) | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` |
| Update rate | 1 Hz |
| Sentence format | `$XCTOD,<field1>,<field2>,...,<fieldN>\r\n` |
| Buffer size | 256 bytes |

## Field table

Fields are 1-indexed after the `$XCTOD,` prefix (field 1 is the first
value after the prefix). Apps that read by position (e.g. XCTrack's
`WExternalData` widget `index` setting) must use this numbering.

| # | Field | Unit / format | Source | Blank when |
|---|-------|----------------|--------|------------|
| 1 | `battery_percent_cc` | integer % | `batteryMonitor.getSoC()` | never |
| 2 | `battery_percent_voltage` | integer % | `batteryMonitor.getSoCFromVoltage()` | never |
| 3 | `voltage` | `V.mmm` | `telemetry.getBatteryVoltageMilliVolts()` | battery voltage signal not `Valid` |
| 4 | `power_kw` | `kW.d` | computed from voltage × current | voltage invalid, or current unavailable |
| 5 | `throttle_percent` | integer % | `throttle.getThrottlePercentage()` (pilot demand: continuous from the engage point, no 0 to 5 % jump, top 3 % = 100) | never |
| 6 | `throttle_raw` | integer | `throttle.getThrottleRaw()` | never |
| 7 | `power_percent` | integer % | `power.getReportedPower()`: lowest of the battery and ESC ceilings, and of the motor temperature ceiling while it is clipping the pilot (held 10 s) | never |
| 8 | `motor_temp` | integer °C | `telemetry.getMotorTempMilliCelsius()` | motor temp signal not `Valid` |
| 9 | `motor_temp_src` | `can` / `ntc` | `telemetry.getMotorTempOrigin()` | XAG and Hobbywing builds, or before the first Tmotor reading |
| 10 | `rpm` | integer | `telemetry.getRpm()` | current/RPM not available (see `isCurrentAvailable()`) |
| 11 | `esc_current` | integer A | `telemetry.getBatteryCurrentMilliAmps()` | current/RPM not available |
| 12 | `esc_temp` | integer °C | `telemetry.getEscTempMilliCelsius()` | ESC temp signal not `Valid` |
| 13 | `system_status` | `ARMED` / `DISARMED` / fault code | `throttle.isArmed()` + `throttle.getDisarmReason()` | never (always one of the three) |
| 14 | `bms_temp` | integer °C | `bluetoothBms.getTempCelsius()` (max across sensors) | no BMS temp data |
| 15 | `cell_voltage_min_mv` | integer mV | `bluetoothBms.getCellMinMilliVolts()` | no BMS cell data |
| 16 | `cell_voltage_max_mv` | integer mV | `bluetoothBms.getCellMaxMilliVolts()` | no BMS cell data |
| 17 | `remaining_min` | integer minutes | `remainingTime.getRemainingMin()` — remaining **motor** time, updated every 10 s | no estimate (`RemainingTimeQuality::Unavailable`) |

### Appending fields

Fields are **appended at the end only**; fields 1–16 never move or change
meaning. Consumers must accept trailing fields they do not know: fly-app's
`xctod_parser.dart` accepts ≥ 16 fields since fly-app `2026-10-12.1`, and
XCTrack reads by index, so a new field never
shifts an existing widget. Field 17 is a voltage-based approximation when
no current is measured — the sentence has no way to say so; the Fly Control
`TELEMETRY` characteristic carries the quality.

### Signal validity

Fields 3, 8, and 12 (voltage, motor temp, ESC temp) each go blank
individually when their underlying `SignalState`
(`src/Telemetry/SignalState.h`) is not `Valid` — i.e. `Stale`, `Invalid`,
or `Absent` — instead of showing a possibly stale or implausible reading.
This mirrors the same per-signal validity check the Fly Control
`TELEMETRY.signalStates` field uses.

### `system_status` (field 13)

| Value | Meaning |
|-------|---------|
| `ARMED` | system is armed |
| `DISARMED` | not armed, no fault (`DisarmReason::None` or `Manual`) |
| fault code | not armed due to a fault — one of `THR ERR`, `LINK ERR`, `BATT ERR` (older firmware also sent `MOT ERR`, `ESC ERR`, `MOT SRC`; see `src/DisarmReason.h`, `disarmReasonCode()`); all fault codes fit an 8-character field width |

### `motor_temp_src` (field 9)

Reports which sensor fed the (possibly blank) `motor_temp` reading in
field 8 — `can` (T-Motor ESC's CAN Status 5, EMA-filtered with tau 2 s; field 8 and the CSV `motor_temp` carry the filtered value) or `ntc` (thermistor
fallback). Always blank on XAG and Hobbywing builds, which have a single motor temp
source. Independent of the field 8 validity check: it's populated
whenever a source has been selected, even on a tick where the reading
itself reads invalid.

## The CSV log

One row per second while armed, written by `TelemetryLogger` and prefixed
with a `timestamp` column by `Logger`. The header row names every column, so
read the CSV **by column name, never by position**: the set was reduced from
28 to 18 columns on 2026-12-26, and logs written before that carry the older
header.

| Column | Value |
|--------|-------|
| `timestamp` | wall-clock time of the row |
| `battery_percent_cc` | SoC from the coulomb count, % |
| `battery_percent_voltage` | SoC estimated from the pack voltage, % |
| `voltage` | pack voltage, V; blank when the reading is not valid |
| `throttle_percent` | pilot demand, 0-100 |
| `power_percent` | lowest of the battery and ESC ceilings, and of the motor temperature ceiling while it is clipping the pilot (held 10 s), 0-100 |
| `motor_temp` | motor temperature, °C (on T-Motor CAN, the EMA-filtered value); blank when not valid |
| `rpm` | motor RPM; blank on builds without a current reading |
| `esc_temp` | ESC temperature, °C; blank when not valid |
| `battery_temp_max` | highest BMS probe temperature, °C; blank without BMS data |
| `cell_voltage_min_mv` | lowest cell, mV; blank without BMS cell data |
| `cell_voltage_max_mv` | highest cell, mV; blank without BMS cell data |
| `disarm_reason` | blank on every regular row; see below |
| `remaining_min` | remaining motor time, minutes; blank when unavailable |
| `esc_current_ma` | battery current, mA; blank without a current reading |
| `last_recal` | last coulomb-count recalibration kind, as the `BatteryRecalibration` enum integer |
| `last_recal_delta_mah` | signed change in mAh that recalibration made |
| `bms_rejected` | BMS frames rejected by the JK acceptance rules, cumulative since boot |

The final row of a log is written at the armed-to-disarmed transition
(`Logger::logFinalLine()`): only `timestamp` and `disarm_reason` are filled,
with the same fault codes as the sentence's `system_status` (or `MANUAL` for a
manual disarm).

How it differs from the `$XCTOD` sentence:

1. No `$XCTOD,` prefix and no `system_status` column: a row exists only while
   armed, so "armed" is implicit.
2. No power column. Power in kW is `voltage` x `esc_current_ma` / 1 000 000.
3. Current is logged once, in mA (`esc_current_ma`); the sentence carries
   whole amps.
4. No `throttle_raw` and no `motor_temp_src`.
5. `disarm_reason` and the three diagnostic columns at the end have no
   `$XCTOD` counterpart.

Removed on 2026-12-26 (present in older logs): `power_kw`, `throttle_raw`,
`motor_temp_src`, `esc_current` (whole amps), `uptime_s`, `reset_reason`,
`remaining_mah`, `capacity_mah`, `current_rejected`, `bms_stale_clears`.

## Breaking changes

Inserting, removing or reordering a **sentence** field is a breaking change
for every consumer reading by position — XCTrack `WExternalData` `index`
values (see `xctrack-pages.xcfg`) and fly-app's parser. Appending a field at
the end is not, provided the consumers accept trailing fields (fly-app does
since `2026-10-12.1`).

The CSV has no positional consumer in this project (fly-app downloads and
shares the file without parsing it), but a change of its columns still breaks
any external tool that reads it by column index.
