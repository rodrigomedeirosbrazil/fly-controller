# src/ — Fly Controller Firmware Source

This is the main source directory for an ESP32-C3 (LOLIN C3 Mini) Arduino/PlatformIO firmware that controls a drone/UAV motor system. It handles throttle input, ESC PWM output, CAN bus ESC communication, battery monitoring, BMS integration, telemetry, and a BLE control service for the fly-app.

## Key Files

| File | Purpose |
|------|---------|
| `main.cpp` | `setup()` / `loop()` entry point; wires everything together |
| `main.h` | Declarations for free functions in main.cpp (`handleEsc`, `checkCanbus`, etc.) |
| `config.h` | All `extern` global object declarations, pin defines, and build constants |
| `config.cpp` | Single translation unit that instantiates all global objects |
| `config_controller.h` | Derives `IS_TMOTOR`, `IS_XAG`, `IS_HOBBYWING`, `USES_CAN_BUS` from `CONTROLLER_TYPE` |

## Build Targets

Defined via `-D CONTROLLER_TYPE=N` in `platformio.ini`:

| `CONTROLLER_TYPE` | Env suffix | Macros set | CAN bus |
|---|---|---|---|
| 1 (`XAG`) | `_xag` | `IS_XAG=1` | No |
| 2 (`HOBBYWING`) | `_hobbywing` | `IS_HOBBYWING=1` | Yes (500 kbps, receive-only telemetry) |
| 3 (`TMOTOR`) | `_tmotor` (default) | `IS_TMOTOR=1` | Yes (1 Mbps) |

`USES_CAN_BUS` is 1 for Tmotor and Hobbywing, 0 for XAG. Each env compiles only its own ESC folder via `build_src_filter`: the XAG env excludes `Tmotor/`, `Hobbywing/` and `Canbus/`; the Tmotor env excludes `Hobbywing/`; the Hobbywing env excludes `Tmotor/`.

Build command: `~/.platformio/penv/bin/pio run -e lolin_c3_mini_tmotor`

Debug builds: add `_debug` suffix (e.g. `lolin_c3_mini_tmotor_debug`), which defines `DEBUG=1` and enables `DEBUG_PRINT` / `DEBUG_PRINTLN` macros from `config.h`.

## Component Directory Pattern

Each feature lives in its own subdirectory with a `.h` and `.cpp`:

```
src/ComponentName/
    ComponentName.h    # Class declaration
    ComponentName.cpp  # Implementation
```

To add a new component:
1. Create `src/ComponentName/ComponentName.h` and `.cpp`
2. Add `extern ComponentName componentName;` to `config.h` (guarded by `#if` if build-specific)
3. Instantiate in `config.cpp`: `ComponentName componentName;`
4. Call `componentName.setup()` in `main.cpp::setup()` (if needed)
5. Call `componentName.handle()` in `main.cpp::loop()` (if needed)

## Global Object Lifecycle

All global singletons follow the same pattern:

- Declared `extern` in `config.h` — this is the single source of truth for what exists
- Defined (instantiated) once in `config.cpp` — no globals in any other `.cpp`
- `setup()` / `init()` called from `main.cpp::setup()` in dependency order
- `handle()` / `update()` called from `main.cpp::loop()`

**Exception**: `Logger logger` is defined directly in `main.cpp` (not in `config.cpp`) because it is only used from `main.cpp` and `BleControl`.

`Telemetry telemetry` is defined at the bottom of `Telemetry/Telemetry.cpp`.

## Coding Conventions

### Non-blocking loop
Never use `delay()` in `loop()`. All timing uses `millis()`. Components track their own last-run timestamps and return immediately if not enough time has elapsed.

### ReadFn pattern
Components that read from ADC take a function pointer `typedef int (*ReadFn)()` in their constructor. This decouples them from the specific ADC source:

```cpp
// In config.cpp — lambda captures ADS1115 channel
Temperature motorTemp(
    []() { return ads1115.readChannel(ADS1115_MOTOR_TEMP_CHANNEL); },
    4.096f   // ADS1115 VREF for GAIN_ONE
);
```

`Throttle`, `Temperature`, and `BatteryVoltageSensor` all use this pattern.

### Units
- Temperatures: millicelsius (`int32_t`) — e.g. 25000 = 25.0°C
- Voltages: millivolts — pack voltage is `uint32_t` (24S is 100.8 V), per-cell values `uint16_t`; e.g. 44100 = 44.1V
- Currents: milliamps (`uint32_t`) — e.g. 50000 = 50.0A
- Capacity: milliamp-hours (`uint16_t` / `uint32_t`)

### Conditional compilation
Use `#if IS_TMOTOR`, `#if IS_XAG`, `#if IS_HOBBYWING`, `#if USES_CAN_BUS` — not `#ifdef`. These are always defined as 0 or 1 by `config_controller.h`.

## Component Reference

### ADC — `ADS1115/`
I2C 16-bit ADC (Adafruit ADS1X15). All analog readings go through `ads1115.readChannel(N)`. Channels: 0=Throttle, 1=MotorTemp, 2=EscTemp (XAG), 3=Battery voltage (XAG/Tmotor/Hobbywing). Initialized first in `setup()`.

### Throttle — `Throttle/`
Hall sensor input. Accepts a `ReadFn` (value) and `ReadOkFn` (was the read good/fresh). Handles arming state machine, calibration and an 8-sample moving average. Calibration is every boot and not saved, decided by `ThrottleCalibrationLogic.h` (host-tested in `test/ThrottleCalibrationLogicTest.cpp`): the max step accepts a stable 3 s hold (`STABILITY_BAND` 40 counts, no absolute threshold) only if it sits at least `MIN_SPAN` above the lowest reading seen since boot, so an untouched throttle is silent and a throttle held open at power-on must be released and squeezed again (`Throttle` feeds the logic only once its 8-sample window is full, so the zero-filled start never counts as that lowest reading); the min step needs a stable hold at least `MIN_SPAN` (600 counts) below the max, goes back to the max step if the reading rises `RESQUEEZE_MARGIN` (80) above it, and restarts when the rest hold is less than `MIN_SPAN` below the max: silently when the hold is still at the max (the pilot kept squeezing; the cue sounds again), with a warning beep (`SoundEvent::ArmingBlocked`) after a partial release. Sounds: `CalibrationStep` = max captured, release now; `CalibrationComplete` = done. `getDemandPpm()` / `getThrottlePercentage()` give the pilot demand (`ThrottleDemand.h`, host-tested in `test/ThrottleDemandTest.cpp`): 0 while the gate is released, a continuous rescale from the engage point, >= 97 % of travel = 100 %; every consumer (PWM, log, `$XCTOD`, BLE `throttlePct`, arming check) uses it. `setArmed()` refuses while `isEngaged()` (D21). `throttle.isArmed()` gates ESC output. A separate engage/release hysteresis gate (`ThrottleEngagementLogic`, host-tested in `test/ThrottleEngagementLogicTest.cpp`) protects against Hall-sensor drift/noise at idle — `throttle.isEngaged()` must be true (filtered reading > `throttlePinMin + 2%` of range, released below `+1%`) before the output stage leaves minimum.

Throttle signal validity is split into two host-tested pieces:
- `ThrottleSignalLogic` (`test/ThrottleSignalLogicTest.cpp`) — a generic fault-escalation state machine. Takes a per-tick "is this sample valid" bool plus a `ThrottleSignalConfig{debounceMs, disarmMs, recoveryMs}` and returns `Ok` / `ForceZero` / `Disarm`. `Throttle` is wired-only and uses `{0,0,0}` (any invalid sample disarms immediately, `DisarmReason::ThrottleWiredInvalid`); the generic `ForceZero`/recovery stages are unused since the wireless remote was removed (2026-11-17) and kept, tested, for when a second source returns.
- `ThrottleWiredValidity` (`test/ThrottleWiredValidityTest.cpp`) — decides whether a *wired* sample itself is valid: the filtered reading must sit inside the calibrated band (asymmetric -20%/+10% margin, clamped inside `[1, adcMaxValue-1]` so it can still catch an open-circuit or short-to-rail reading regardless of calibration span), and the I2C read must not have failed 3+ times in a row (small tolerance for a transient bus glitch).

### Temperature — `Temperature/`
NTC thermistor via Steinhart-Hart (beta=3600, R0=10kΩ). Accepts `ReadFn` + `ReadOkFn` + `adcVoltageRef`. Multiple instances: `motorTemp` (all builds), `escTemp` (XAG only; Tmotor and Hobbywing read ESC temperature from CAN). `isValid()` checks the averaged raw ADC counts against a fixed physical band (91-2954, i.e. -20..150°C) plus I2C read health, via the shared `SensorReadingValidity` (`src/ADS1115/SensorReadingValidity.h`) — also used by `BatteryVoltageSensor`.

### Buzzer — `Buzzer/`
Pure LEDC PWM tone driver: `toneOn(freqHz)`, `toneOff()`, `setVolume(percent)`,
`recalibrate()`. No timing, no patterns, no priority -- that all lives in `Sound/`.
Volume is configurable at runtime and maps 0-100% directly to the 8-bit duty cycle (0 =
silent); the saved volume is applied in `setup()` from `Settings::getBuzzerVolume()`.
Empirical tuning for the current 3.3 V hardware with BC337 transistor stage and passive
piezo buzzer:
- Duty-cycle sweep found the highest perceived volume at about 85% (`217/255`) -- this is
  the default volume; higher duty cycles actually sound quieter on this piezo.
- Frequency sweep found the loudest useful range between `2000 Hz` and `2500 Hz`.

### Sound — `Sound/`
Layered audio policy on top of `Buzzer`. Two layers, resolved every `handle()` tick:
- **Events** (`SoundEvent`, `sound.play(id)`) -- momentary, finite, queued (ring of 4;
  overflow drops the newest so an in-flight sequence is never truncated).
- **State** (`SoundState`, `sound.setState(id)`) -- exactly one persistent sound, declared
  every loop tick from current system state rather than triggered on an edge. Calling
  `setState()` with the same id every tick is a no-op; only a transition restarts the
  cycle. An active event always preempts the state sound immediately; the state resumes
  from the start of its cycle once the queue drains.

`Sound/SoundLogic.h` is the pure decision engine (no Arduino deps, host-tested in
`test/SoundLogicTest.cpp`, same pattern as `PowerAlertLogic.h`).
`SoundPattern.reps == 0` means genuinely continuous -- there is no counter that can
expire mid-flight (a fixed repeat count doing exactly that, at `reps=255`, once caused the
armed alert to silence itself after ~102s). `Sound/PeriodicTrigger.h` is the shared
periodic-fire timing used by `PowerAlertLogic`. (The wireless link-loss warning,
`SoundEvent::LinkLoss`, went away with the remote.)

`SoundState::FaultDisarm` is the alarm for an *unrequested* disarm -- throttle out of
band or battery voltage lost mid-flight. `Throttle::setDisarmed()`
plays `SoundEvent::Disarmed` only for a `Manual` reason; every other reason is announced
by this **state**, declared in `updateSoundState()` from the latched `DisarmReason`.

It has to be a state, not an event. An in-flight event cannot be cancelled and calls
`stateRunner_.stop()` on every tick it runs, so a long fault alarm on the event layer
kept sounding straight through a successful re-arm and queued every other beep behind
itself (the pattern was `reps=255`, ~97 s). As a state it stops on the very next tick
once the condition clears -- and `setArmed()` resets `lastDisarmReason` to `None`, so
re-arming silences it immediately. The pattern is continuous (`reps=0`); the bound is
`SOUND_FAULT_DISARM_ALARM_MS` (60 s) applied to the *condition* in `updateSoundState()`,
so a fault the pilot can't clear on the spot doesn't sound until the pack is flat.

General rule this illustrates: a sound that must stop when a condition clears belongs on
the state layer. The event layer is for momentary, finite, fire-and-forget sounds only.

`sound.getBeepEvents()` returns a ring buffer of up to 8 `BeepEvent` snapshots (oldest
first), each `{seq, frequency, onMs, offMs, reps, layer, active}` -- `layer` is 0 for a
queued event, 1 for the state layer. `BleControl` reads this and pushes each new entry as
an `EVT_BEEP` event, using a high-water mark on `seq` so nothing is resent. The state layer
only publishes on a real transition (one entry starting it, one stopping it), never
repeatedly. A client that connects mid-flight gets no backfill.

### Power — `Power/`
Computes ESC PWM from throttle position, applying battery voltage limiting and the motor/ESC temperature ceilings. `getPwm()` is called every loop to get the current pulse width for `esc.writeMicroseconds()`; `Power` owns a `ThrottleOutputLogic output_` built from `BoardConfig::throttleOutput` and feeds it `ThrottleOutputInput{millis(), calibrated, armed, demandPpm, ceilingPpm (getPower() x 10000), disarmScale, rpmFresh, rpm}`; `outputToPwm()` maps the result onto `ESC_MIN_PWM..ESC_MAX_PWM`. `handleEsc()` writes `power.getPwm()` every tick with no disarm branch: after any disarm the stage ramps down itself. `isThrottleClipped()` is `output_.isClipped()`, and `isOutputAboveMinimum()` feeds `isMotorRunning()` (armed and output above minimum).

**Throttle output stage** (`ThrottleOutput/ThrottleOutputLogic.h`, pure, host-tested in `test/ThrottleOutputLogicTest.cpp`). States: Stopped (output minimum; the gate opening goes to Starting, or straight to Running with `softStart` off), Starting (upward slew from the current output at `startRampRatePpmPerS` up to `startRampTopPpm`, held at `wakeLevelPpm` during `wakeWaitMs`; no offset; released to Running by fresh RPM >= `releaseRpm` or, only once the output is at the ramp top, after `releaseMaxMs`; the gate releasing returns to Stopped), Running (instant response, `offset + (1 - offset) x demand`; to Stopped only with the output at minimum and the motor confirmed stopped: fresh RPM 0 for `rpmStopConfirmMs`, or `coastStopMs` without fresh RPM; RPM 0 under command never counts). Disarm or uncalibrated forces the target to minimum and the downward-only decel limiter (`decelRatePpmPerS`) brings the output down. The limiter ceiling and the button disarm scale cap the target before the decel limiter. Per-board values in `BoardConfig` (the soft-start ramp was removed 2026-11-28; T-Motor: no soft start, offset 0, stop by RPM 500 ms / coast 3 s; XAG: 1.2 s ESC wake-up at 5 % (the ESC moves a stopped motor ~1.0 s after the first pulse) with ramp top = wake level and rate 0, so it goes straight to the demand after the wait, offset 0, coast 800 ms; Hobbywing: no soft start, stop by RPM 500 ms / coast 3 s; decel full to minimum in 1 s, 2 s on XAG) are provisional until the bench measurements in the spec.
`getActiveLimitCauses()` returns a bitmask (`PowerLimitCause`) of which limiters are currently active. Enum values: `POWER_LIMIT_BATTERY`, `POWER_LIMIT_MOTOR_TEMP`, `POWER_LIMIT_ESC_TEMP`.
**Temperature ceilings.** `calcPower()` (every 500 ms) computes the battery ceiling first, then the motor and ESC ceilings, each with the reading, the protecting flag, the configured maximum and a reference level: the lower of the pilot demand, the battery ceiling and the other channel's previous ceiling. Disarmed neither is updated (100 %); `onArmed()` and power control off reset both. `settings.getMotorTempReductionStart()` / `getEscTempReductionStart()` are not read anywhere in `src/Power/`.

*Motor:* `ThermalLimitController` (`ThermalLimitController.h`, pure, host-tested in `test/ThermalLimitControllerTest.cpp` and, closed loop, `test/ThermalLimitPlantTest.cpp`; Python reference `lim8.py`, local only). Besides the reading it gets `appliedOutputPct` (the lower of the demand and the previous total ceiling), `pilotDemandPct` (the demand alone) and the sensor constants (`ThermalLimitParams`). Exponent 5: `q = (applied/100)^5`, `h` its low-pass over `tauH`. Target = maximum - 4 °C. At or under the target the ceiling heat is `qs + max(0, target - T - G x max(0, h - qs)) / B`; over it, `qs x max(0, 1 - (T - target) / 4 °C)`; the ceiling is its fifth root, never under the floor `100 x (0.1 x qs)^(1/5)` (`THERMAL_LIMIT_FLOOR_HEAT_FRACTION`; `floorPct()`). It moves at most 10 %/s down and 5 %/s up; within `THERMAL_LIMIT_NEAR_TARGET_MC` (8 °C) of the target, and over it, the climb rate is the sensor's `upNearTargetPctPerS`: 2 %/s in-winding (1 %/s damped the swing more in simulation but passed the maximum with the sensor delayed 8 s in `ThermalLimitPlantTest`), 5 %/s external (unchanged). The climb with the reading not protecting stays 5 %/s.

`G` is the rise of the reading still to come once the heat is cut. With `learnsGain` (in-winding) it is measured on every update that has a rise rate (least squares over `rateWindowMs`) and at least 0.25 of heat above `qs`: `clamp(gainSeconds x max(0, rate) / (h - qs), gainMinC, anticipationGainC)`, followed with a 1 s time constant up and 3 s down, and back to the prior (`anticipationGainC`) on `resetSession()` (keeping it between boosts passed the maximum by up to 10 °C in simulation). The band is `clamp(bandFactor x G, bandMinC, 40 °C)`. Constants: in-winding `{G 60, tauH 4 s, learns, 5 s, min 10, band 1.5 x G min 10, window 4 s, climb near the target 2 %/s}`; external NTC `{G 70 fixed, tauH 8 s, band 20, window 6 s, climb near the target 5 %/s}`; a T-Motor forced to the NTC uses the external set.

`qs`, the sustainable level, starts at 40 % throttle and is learned from least-squares slopes over 10 s and 30 s and a 30 s slow heat average: raised (20 s time constant, step `error / (B + G)`) when the pilot is held at the ceiling under the target, the 30 s slope is at most +0.01 °C/s and the heat is steady; raised to the steady heat whenever a reading under the target is not rising; lowered (15 s) over the target with the 10 s slope above +0.02 °C/s, the pilot at the ceiling, `h` within 20 % of the slow average and at or under 1.2 x `qs`; clamped to [0, 0.6]. `qs` is RAM only: `resetSession()` (arm, power control off, change of params) keeps it, a reboot does not. With the reading not protecting, nothing is learned, the slope history is cleared and the ceiling climbs at 5 %/s.

Emergency cutoff (`updateCutoff()`, `cutoffActive()`; ceiling 0, latched, kept by `resetSession()` and through a lost reading). Rise at the floor: `applied <= floor + 0.5`, `referencePct >= floor`, reading over the maximum, motor powered (`appliedOutputPct >= 2`), and the reading `cutoffRiseC` (5 / 10 °C) above the lowest reading of that floor-hold episode. Temperature: `T + cutoffLeadS x rate >= min(maximum + cutoffOffsetC, cutoffCapMc)` (10 °C / 155 °C with a 2 s lead in-winding, 15 °C / 145 °C without lead external), rate above 0.1 °C/s, powered for 5 s, held for 900 ms (two updates). The lead exists because the CAN reading is filtered over 2 s and dropped above 160 °C: a locked rotor (about 4 °C/s) takes the raw value out of range while the filtered one is still under the cutoff temperature, after which the protection would be suspended and the ceiling would climb back. Released only with the reading valid, at or under the target, and `pilotDemandPct == 0`; since the controller is not updated while disarmed, a cutoff latched before a disarm is released on the first update after arming, if the motor has cooled. Not hardware-validated.

*ESC:* `ThermalHoldController` (`ThermalHoldController.h`, host-tested in `test/ThermalHoldControllerTest.cpp` and `test/ThermalHoldPlantTest.cpp`) holds the reading ~4 °C under the maximum (PI on the temperature predicted 30 s ahead from a 12 s rise rate), moves the ceiling at most 10 %/s down (3 %/s while the reading is more than 40 °C under the maximum) and 2 %/s up, makes no predictive cut below 20 % reference or until the prediction is 3 °C past the target, and can reach 0 % at or above the maximum. When the trusted reading stops, the ceiling climbs at 2 %/s and the rate history is cleared.

**Reported limit.** `getActiveLimitCauses()` sets the battery and ESC bits while their ceiling is below 100 %; the motor bit only while the motor ceiling clips the pilot (`referencePct > ceiling`), held 10 s (`LimitReportHold.h`, host-tested in `test/LimitReportHoldTest.cpp`). `getReportedPower()` (BLE `powerPct`, `$XCTOD`, CSV log) is the lowest of the battery and ESC ceilings and, while that bit is set, the motor ceiling; `getPower()` (PWM) is always the lowest of all three.

**Temperature protection never disarms.** Motor and ESC temp derating apply only while the reading the limiter trusts is valid (`isMotorTempProtecting()` / `isEscTempProtecting()`, passed to the temperature controllers on each update, not debounced). For motor temp that means valid *and* coming from the configured source: on Tmotor, `Settings::getMotorTempSource()` picks CAN (default) or NTC; the telemetry still falls back from CAN to the NTC so the pilot sees a number, but the two sensors sit in different places and read differently, so derating never runs on the fallback. XAG and Hobbywing have one source (origin `None`). Recovery is immediate too — there is no "invalid at arm disables it for the session" rule for temperatures.

`updateTempProtection()` (main loop, every tick, armed or not) feeds one `TempProtectionMonitor` per signal (`src/Power/TempProtectionMonitor.h`, host-tested in `test/TempProtectionMonitorTest.cpp`): the protection becomes *suspended* after `TEMP_PROTECTION_DEBOUNCE_MS` (2 s) of continuous loss and un-suspended after 2 s of continuous validity, so a flaky CAN bus cannot alternate the alarm. `getSuspendedTempProtections()` returns the debounced state as `POWER_LIMIT_MOTOR_TEMP`/`POWER_LIMIT_ESC_TEMP` bits (always 0 with power control disabled) for `TempProtectionAlert` and `TELEMETRY.flags`.

**Battery voltage keeps the arm-time contract** via `SignalArmContract` (`src/Power/SignalArmContract.h`, host-tested in `test/SignalArmContractTest.cpp`): `onArmed()` (called by `Throttle::setArmed()` on a successful arm) opens it; `Power::checkSignalLoss()` advances it once per main-loop iteration — never from a BLE callback, since disarming isn't safe to run concurrently with the loop. Valid at arm and invalid mid-flight disarms (`DisarmReason::BatteryVoltageLost`); already invalid at arm disables battery limiting for the whole session, even if it later reads valid again.

Two properties keep that disarm off noise, both host-tested:
- **The arm snapshot is deferred.** `onArmed()` takes no validity argument — it only marks a snapshot as due, and the first `checkSignalLoss()` captures it. Arming runs in `button.check()` at the top of `loop()` while the telemetry cache is refreshed near the bottom, so a snapshot taken inside `onArmed()` reads the *previous* iteration's sample and is then compared against the current one, with every slow component in between (BLE, BMS) widening the gap. When ESC temp still used the contract, its 1 s CAN freshness window made that straddle alone disarm on the very tick after arming.
- **Loss is debounced by `SIGNAL_LOSS_GRACE_MS` (2 s).** The signal must read invalid continuously for the full window; any valid sample resets the timer. `shouldLimit()` is *not* debounced — an invalid sample stops the signal from driving the limiter immediately; the grace only delays the disarm.

`checkSignalLoss()` early-returns when disarmed so the debounce timer doesn't accumulate across sessions.

### PowerAlert — `PowerAlert/`
Audible + visual alert when a limiter is reported (`getActiveLimitCauses()`, see Power), while armed; the beep additionally requires the throttle to be clipped (above the ceiling), held 10 s so hovering at the ceiling does not re-beep, while `limitCauses` keeps reporting the battery and ESC ceilings below 100 % and the motor one while it clips (10 s hold). Pure decision logic is in `PowerAlertLogic.h` (host-testable, no Arduino deps — see `test/PowerAlertLogicTest.cpp`). The component (`PowerAlert.cpp`) reads `power.getActiveLimitCauses()` + `power.isThrottleClipped()` + `throttle.isArmed()`, calls `sound.play(SoundEvent::PowerAlert)` on entry and every `POWER_ALERT_BEEP_INTERVAL_MS` (10 s) while limited and clipped. `PowerAlertLogic` is a thin wrapper over the shared `PeriodicTrigger` (see `Sound/`). Exposes `getActiveCauses()`, read by BLE telemetry (`TELEMETRY.limitCauses`). It carries no sequence number: the 10 s re-fire is `PowerAlertLogic`'s, and clients only need the persistent cause bitmask.

### TempProtectionAlert — `TempProtectionAlert/`
Alarm for a temperature protection that stopped working (see Power). Reads `power.getSuspendedTempProtections()` + `throttle.isArmed()`; timing is the pure `TempProtectionAlertLogic.h` (host-tested in `test/TempProtectionAlertLogicTest.cpp`). While armed: a falling two-note motif (`SoundEvent::TempProtectionLostHigh` + `LostLow`, 2500→2000 Hz) the moment a protection is suspended — including on arming with one already out — and again at 10, 30, 60 s and every 60 s after; another protection joining restarts the schedule. A rising motif (`RestoredLow` + `RestoredHigh`) plays once when *every* protection is back; a partial recovery plays nothing and the reminders continue. Silent while disarmed.

### BmsAlert — `BmsAlert/`
Warn-only BMS alerts — never feeds `Power`. `BmsAlertLogic.h` (pure, host-tested in `test/BmsAlertLogicTest.cpp`) turns BMS readings into a debounced bitmask (`BmsAlertBit::LowCell` / `HighDelta` / `HighTemp`): low cell = weakest cell ≤ `batteryMinVoltage ÷ BMS cell count` **and** delta above the gate (default 100 mV); high delta above 200 mV; BMS max temperature ≥ 55 °C. Thresholds live in `Settings` (`CFG BMS`), 3 s debounce on both edges plus hysteresis. `BmsAlert.cpp` gates the readings on BMS data availability, which every driver clears when the link drops (see BluetoothBms), so a lost BMS clears its alerts at once; it reuses `TempProtectionAlertLogic` for the sound cadence (armed only): `SoundEvent::BmsAlert`, and the rising "all clear" motif. `getActiveAlerts()` feeds `TELEMETRY.bmsAlerts`.

### BatteryMonitor — `BatteryMonitor/`
Coulomb counting SoC. `init()` loads capacity from `Settings`. `update(bool motorRunning)` integrates current from `telemetry.getBatteryCurrentMilliAmps()`. Recalibrates from voltage via `BatteryRecalibrationLogic.h` (host-tested): once at boot after 2 s (re-armed mid-session by `onSeriesCellsChanged()` when a saved cell-count changes) with the motor stopped and the voltage valid and settled (within 300 mV, forced after 10 s), a full set; a repeating long-rest event every 5 min of quiet may correct a count 20 or more points below the voltage estimate upward (`LongRestCorrection.h`, host-tested), and the last recalibration kind and delta are exposed for the CSV log; then once per stop after 30 s with the motor stopped, a downward-only 10 % nudge with current, a full set without. Driven by motor state, not by a current threshold, because the Tmotor reports a residual current at idle. `usableMahFromVoltage()` returns the voltage-based usable mAh on the same scale as `getRemainingMah()`, so the two compare directly. The capacity in use is the BMS-reported one when `BmsCapacitySync` has set it (`setBmsCapacity()`, runtime only, keeps the SoC % via `CapacityRescale.h`, host-tested in `test/CapacityRescaleTest.cpp`), else the configured one; `setCapacity()` is the `CFG_SET` path and resets to full only when the configured value is the one in use.

### RemainingTime — `RemainingTime/`
Remaining **motor** time in whole minutes (floored): usable energy ÷ a slow average of the current drawn while the motor runs. Pure logic in `RemainingTimeLogic.h` (host-tested in `test/RemainingTimeLogicTest.cpp`); `RemainingTime.cpp` gathers inputs after `batteryMonitor.update()` each tick.

- **Average:** EMA over 10 s blocks of motor-on time (`isMotorRunning()`), tau 120 s when current rises and 600 s when it falls (so light cruise never makes the estimate optimistic). Seeded from `Settings::getReferenceCurrentA()` (factory 90 A Tmotor / 90 A Hobbywing / 75 A XAG from `BoardConfig`) at boot and on a `CFG_SET` that changes it. Frozen whenever the motor is not running and whenever current is not measured, so a glide never drags it toward zero.
- **Quality:** `CoulombCount` when `isCurrentAvailable()` (energy = `batteryMonitor.getRemainingMah()`), `Voltage` otherwise if the pack voltage is valid, else `Unavailable`. In voltage mode the energy is anchored on `usableMahFromVoltage()` after 30 s at rest, dead-reckoned at the average while the motor runs, floored at the loaded-voltage reading, and carried over from the last coulomb count when current disappears mid-flight.
- **Publication:** recomputed every 10 s, immediately on a quality change.
- **Learning:** on disarm, if the arm session had ≥ 180 s of motor time with current measured throughout, `reference = round((reference + flightAvg) / 2)`, clamped 10–300 A, saved to NVS. A flight whose motor-on average is under 10 A teaches nothing: that average means a sensor reading zero, and it must not drag the seed down. Learning does not reseed the in-flight average.

### BmsCapacitySync — `BmsCapacitySync/`
Hands the BMS-reported nominal capacity to `BatteryMonitor` as the capacity in use, at runtime only (never `Settings`/NVS). Pure decision in `BmsCapacitySyncLogic.h` (host-tested in `test/BmsCapacitySyncLogicTest.cpp`); `BmsCapacitySync::handle()` runs just before `batteryMonitor.update()` each tick. See the root CLAUDE.md "BMS capacity sync".

### Settings — `Settings/`
Persistent config via ESP32 `Preferences` (NVS). Stores: battery capacity, pack voltage range (`uint32_t` mV) and series cell count (`batCells`), motor/ESC temp limits, BMS type and MAC, config PIN, and buzzer volume (key `buzzVol`, 0-100%, default 85%). Initialized first in `setup()`.

### Telemetry — `Telemetry/`
Unified facade over build-specific telemetry sources. `telemetry.getXxx()` delegates via a `TelemetryBackend` struct (function pointers, set at init time). Falls back to `bluetoothBms` data if the primary source returns zero. Consumers should always use `telemetry`, never call `tmotorTelemetry` directly. Battery current goes through `CurrentPlausibility.h` (host-tested): a magnitude above 1000 A is dropped to 0 and counted per episode (`getRejectedCurrentCount()`), and an implausible backend value never falls back to the BMS.

- `TmotorTelemetry`: aggregates `batterySensor` + `tmotorCan`; motor temp falls back to ADS1115 when CAN temp is stale. The selected source is reported alongside the value via `getMotorTempOrigin()` (`Can`/`Ntc`) so the UI can show where the reading came from; XAG reports `None` since it has a single source.
- `XagTelemetry`: aggregates `motorTemp`, `escTemp`, `batterySensor` (all ADS1115)
- `HobbywingTelemetry`: battery voltage from the ADS1115 divider (`batterySensor`) and motor temp from the NTC (`motorTemp`, origin `None`) only; current, RPM and ESC temperature come from `hobbywingCan`

### CAN Bus — `Canbus/`
Wraps ESP32 TWAI driver. `canbus.receive(&msg)` returns `true` only for frames that should be routed to the ESC handler (returns `false` for internally consumed protocol frames like NodeStatus and GetNodeInfo). `checkCanbus()` in `main.cpp` drains the receive queue each loop and dispatches to `tmotorCan.parseEscMessage()` (Tmotor) or `hobbywingCan.parseEscMessage()` (Hobbywing).

The RX queue is set to `CAN_RX_QUEUE_LEN` (32) instead of the driver default of 5, and `MAX_CAN_FRAMES_PER_TICK` matches it — an ESC_STATUS is a 3-frame transfer that is discarded whole if any one frame is dropped, so a shallow queue plus a slow loop iteration silently costs entire telemetry updates.

`canbus.handleBusRecovery()` runs first in `checkCanbus()` and is **required**, not defensive. Transmitting with nothing to acknowledge (CAN cable unplugged, ESC unpowered) adds 8 TEC per attempt and the driver auto-retransmits, so at 400 Hz RawCommand this controller crosses the 256-count bus-off threshold within milliseconds. Bus-off is latching: the peripheral detaches and stops **both** TX and RX until software calls `twai_initiate_recovery()`, then `twai_start()` once the state reaches `TWAI_STATE_STOPPED`. Without this, unplugging the CAN cable killed the bus permanently — reconnecting never restored telemetry, because the driver had already given up. While the cable is out, recovery completes against the idle-recessive line and immediately re-faults; that cycling is intended (see the comment in `Canbus.cpp`), and is what makes reconnection recover within a few hundred ms.

### Tmotor — `Tmotor/`
TM-UAVCAN v2.3 ESC (T-Motor). `TmotorCan`: multi-frame transfer reassembly for ESC_STATUS (1034), where `EscStatusRpm.h` (host-tested in `test/EscStatusRpmTest.cpp`) keeps the previous RPM on a transfer too short to hold the RPM field instead of reporting a false 0, and `hasRpm()` / `telemetry.isRpmFresh()` expose RPM freshness (the output stage's release and stop rules use it); handles Status 5 (1154), the only CAN motor-temp source; sends RawCommand (1030) at 400 Hz. `TmotorTelemetry`: snapshot aggregator.

Status 5 samples above `MOTOR_TEMP_MAX_VALID` are dropped, and the value is EMA-filtered (tau 2 s, re-seeded after 1 s without a plausible sample) in `MotorTempFilter.h` (host-tested in `test/MotorTempFilterTest.cpp`); freshness (1 s) comes from the same filter.

Status 5 (1154) is only emitted when the ESC's CloudLink-configured "Status protocol" is `DRONECAN-S` — `CUBECAN` mode sends none of Status 1-5 on this ESC/firmware, confirmed by a 150+ second bench capture across every open/closed × protocol combination (see [issue #73](https://github.com/rodrigomedeirosbrazil/fly-controller/issues/73)). `TmotorCan::sendStatusUploadSet()` (byte 29 of the section-0x10 payload) already sets `DRONECAN-S`, but **a protocol change only takes effect after the ESC itself is power-cycled** — restarting this firmware alone re-detects the ESC and re-sends the SET, but does not make the ESC re-read it. A freshly connected ESC showing no motor temperature on Telemetry needs one manual power-cycle, not a code change.

### Hobbywing — `Hobbywing/`
Hobbywing DroneCAN ESC at 500 kbps. The throttle reaches the ESC **only by PWM** on `ESC_PIN` (GPIO7, 1050–1950 µs); this code sends nothing on CAN, so the only frames the controller puts on the bus are the generic `Canbus` NodeStatus (1 Hz) and GetNodeInfo reply.

- `HobbywingCanParser.h` — pure and host-tested (`test/HobbywingCanParserTest.cpp`). Decodes StatusMsg1 `0x4E52` (RPM, direction) and StatusMsg2 `0x4E53` (current in 0.1 A, read signed with negatives clamped to 0; ESC temperature in °C). Accepts only single-frame transfers of the exact length, and `classifyEscTemp(fresh, celsius, maxValid)` returns `Stale` / `Invalid` / `Valid`. The voltage bytes of StatusMsg2 are deliberately ignored.
- `HobbywingCan` — receive-only, with per-message freshness (1000 ms).
- `HobbywingTelemetry` — battery voltage from the voltage divider (ADS1115 channel 3) and motor temperature from the NTC (channel 1) only, never from CAN; current, RPM and ESC temperature from CAN.
- `BoardConfig` for this build: current sensor present, no soft start in the output stage (the ESC does it), battery limiting on, 60000 mAh, ESC temperature 80 °C → 110 °C, reference current 90 A.
- The build requires the board with the battery voltage divider; older boards without it are not supported.
- StatusMsg3 (`0x4E54`) is not decoded: it may carry more temperatures, but that is unverified.

### Xag — `Xag/`
XAG-specific PWM-only build. No CAN bus. `XagTelemetry` reads from ADC sensors only.

### Sensors — `Sensors/`
`BatteryVoltageSensor`: voltage divider via `ReadFn` + `ReadOkFn` + divider ratio + ADS1115 VREF. Used in XAG, Tmotor and Hobbywing builds. `isValid()` checks the EMA-smoothed millivolt reading against a fixed plausible range (5000-115000 mV) plus I2C read health, via `SensorReadingValidity`. A sample with the pin at 3.2 V or more is invalid too (`AdcRail.h`): the ADS1115 runs from 3.3 V, so a railed input would otherwise read ~76 V on the 14S divider and pass the range.

### BluetoothBms — `BluetoothBms/`
Facade over the JBD, Daly, JK and ANT BLE BMS backends. Provides pack voltage, current, SoC, cell voltages. Acts as a fallback voltage/current source in `Telemetry`. Also supports BLE scanning for BMS device discovery, triggered from fly-app (`BMS_SCAN_START` / `BMS_SCAN_STATUS` / `BMS_SCAN_RESULT`). The scan-result accessors keep their `getWebScanResult*` names. `getDesignCapacityMah()` returns the pack's nominal capacity (JBD, JK, ANT) and 0 when not connected or unknown, feeding `BmsCapacitySync`. All four drivers clear their decoded readings and `hasData()`/`hasCellData()` in `applyResetConnectionLocked()`, so a dropped link reads as "no BMS data" rather than as frozen live values — which matters in flight, since a BMS never reconnects while armed.

### DalyBms / JbdBms / JkBms
Per-vendor BLE BMS protocol implementations behind the `BluetoothBms` facade. They (and ANT, below) are all instantiated; routing is by `Settings::getBmsType()` at runtime (`BmsTypeJbd`/`BmsTypeDaly`/`BmsTypeJk`). JK uses the JK02 BLE protocol — fixed 300-byte frames, header `55 AA EB 90`, cells at frame offset 6, checksum at the last byte. Frame decoding lives in the host-tested `JkBms/JkBmsParser.h` (`test/JkBmsParserTest.cpp`); the aggregate-field base offset (pack voltage / current / temps / SoC) varies by firmware (118/134/150 seen), so it is auto-located by scanning for the `uint32` matching the cell-voltage sum (pack voltage = sum of series cells) rather than hard-coded. The JK is kicked once and then streams cell-info frames on its own (re-requesting on each poll makes it beep). Before each `connect()` the JBD/Daly/JK drivers call `applyBmsPreferredConnParams()` (`BmsLinkParams.h`): 60-100 ms interval, latency 0, 6 s timeout, since the BMS is polled every 2 s and the 12.5-25 ms default only burned airtime shared with the phone link. The short-lived probe in `detectBmsTypeByMac` keeps the defaults. A JK frame is rejected when its base offset is unconfirmed or its current is implausible; `getRejectedFrameCount()` counts one per checksum failure at a header position (one per lost frame, since the resync skips to the next header) plus one per parser rejection. The driver keeps two timestamps: the `0x96` re-kick keys on the last checksum-valid cell-info frame *received*, so a JK streaming only rejected frames is not re-kicked (it beeps on each kick), and the readings clear after 10 s without an *accepted* frame (`getStaleClearCount()`). **Known, unaddressed gap:** JBD and Daly do not clear stale readings while the link stays up. The JK parser also decodes remaining and nominal capacity at +24/+28 from the located pack-voltage field, always from the scan-confirmed base (there is no fixed-offset fallback any more).

### AntBms — `AntBms/`
Fourth BLE BMS backend (`BmsTypeAnt = 4`), cloned from the JkBms driver (connect task + TX task, mutex, session id) behind the `BluetoothBms` facade. Protocol is the new ANT `7E A1`: service `0000ffe0-…`, characteristic `0000ffe1-…` (write-without-response + notify), frame `7E A1 func addrLo addrHi len [data] crcLo crcHi AA 55` with CRC16/Modbus. Status is requested every 2 s; no auth/unlock frame and no other write is ever sent, so the BMS hardware/software version is not read. Decoding and the chunk-tolerant frame assembler live in the host-tested `AntBmsParser.h` (`test/AntBmsParserTest.cpp`). Current is **negated**: `mA = -(raw int16) * 100`, so positive means charge like the other BMS drivers. No valid status for 10 s clears the readings (link kept); a disconnect clears everything. The driver does not connect while armed and calls `applyBmsPreferredConnParams()` before each `connect()`.

**Name disambiguation:** ANT and JK both serve FFE0, so a UUID cannot tell them apart. `completeWebScan` classifies by name (`antNameLooksLikeAnt`) before the UUID checks. `detectBmsTypeByMac` has only the MAC, so it reports an ANT as JK; the fly-app uses the scan.

**One client at a time.** The pack's BLE module answers a single client: while the vendor app on a phone (or, on some packs, the pack's own BLE display) holds it, status requests go unanswered and the readings go stale after 10 s. The driver keeps the link and resumes on its own once the other client lets go; it does not reconnect to recover.

**Validated on hardware:** a 14S JNFN pack on an XAG controller, on the ground (2026-11-22): every field matched the vendor app, with no CRC or length error. Still unconfirmed: the current sign (the pack sat at 0 A), whose only effect is the BMS current shown in the fly-app, since `Telemetry` uses its absolute value. A one-off diagnostic build that logged raw frames to `/antdiag.txt` was used for that test and removed afterwards; restore it from commit `29b406d` in PR #94 (branch `feat/ant-bms`); the PR was squash-merged, so it is not on `main`.

### BleServerHost — `BleServerHost/`
Owns the BLE radio: `BLEDevice::init`, TX power caps, the `BLEServer`, and advertising policy. Callbacks from the Bluedroid task only raise flags; `handle()` reconciles advertising from the main `loop()` task, so `startAdvertising` and `stopAdvertising` are only ever reached from one task context. Without this, a connect landing mid-BMS-scan could switch advertising back on against `BluetoothBms`' suppression. `onConnect` restarts advertising (gated by the same flag), which is what lets XCTrack and the fly-app be connected simultaneously — Bluedroid stops advertising on the first connection, so without this fix they could never both be connected at once.

Link policy lives in the pure, host-tested `BleLinkPolicy.h` (`test/BleLinkPolicyTest.cpp`): on each peripheral-role connect (`link_role == 1`; BMS client links arrive as role 0 and are skipped) the host requests the phone parameters 30-45 ms / latency 0 / 6 s timeout, and a `BLEDevice::setCustomGapHandler` handler re-requests them once per link if the applied timeout ends under 6 s (it only calls the GAP API and sets per-link flags). Advertising is 20-40 ms with no phone connected and 250-400 ms with one. The `PeripheralLinks` table counts peripheral links only — never `getConnectedCount()`, which includes the BMS client link — and `onDisconnect` ignores BMS links: for each phone leaving it runs `bleControl.onCentralDisconnected()` and the advertising reconcile, and it resets the MTU only when the last **peripheral** link leaves; this fixes a larger MTU carrying over to the next phone while a BMS was connected. The TX-power calls stay explicit, but +9 dBm is already the precompiled default.

### Xctod — `Xctod/`
The NUS GATT service: append-only (fields 1–16 fixed; field 17 `remaining_min`), advertised. Broadcasts telemetry in XCTRACK-compatible format (for paragliding instruments). Sends battery, throttle, motor, ESC, and system status once per second. Registers its service on `BleServerHost`'s `BLEServer`.

### BleControl — `BleControl/`
The Fly Control GATT service: binary telemetry and request/response control protocol for the fly-app. Pure wire contract and dispatch decisions live in `ControlProtocol.h` (host-tested in `test/ControlProtocolTest.cpp`); the Arduino wrapper is in `BleControl.cpp`. The `CMD` write callback runs on the Bluedroid task and only enqueues requests into `ControlRequestQueue`; `BleControl::handle()` drains the queue on the main loop task, so nothing touches controller state from a BLE callback. The service is not advertised; capability detection is by presence discovery after connection. Registers on `BleServerHost`'s `BLEServer`.

Log opcodes (`0x40-0x43`) and `BMS_SCAN_RESULT` (`0x2B`) are handled in `BleControl.cpp`. Every reply is bounded by `rspPayloadLimit(bleServerHost.getNegotiatedMtu())` — payload at most `min(240, MTU - 7)` — because iOS negotiates 185 and a longer notification is cut by the stack. `LOG_READ` and `LOG_DELETE` call `logger.closeLogFile()` first; `LOG_DELETE_ALL` ends with `logger.afterLogFilesClearedFromStorage()`. `LOG_*` answer `ErrBusy` while a DFU image is being received (`opRefusedDuringDfu`, checked after the armed/PIN gate), since flash writes and LittleFS share the loop task. `TELEMETRY` is 79 bytes (BMS pack voltage/current/SoC/cell count/link state appended at 58-68, remaining time/quality/average current at 69-73, BMS nominal capacity at 74, BMS alert bitmask at 78) and `INFO` is 53 (`defaultDividerRatioX100` at 49, `defaultReferenceCurrentA` at 51).

### DfuSession — `BleControl/DfuSession.{h,cpp}`
Firmware update over BLE. `DfuSession.h` is the pure, host-tested transfer engine (`test/DfuSessionTest.cpp`): size validation, the offset acceptance rule, CRC accumulation, commit gating. Only an offset exactly equal to the accepted count is taken — a gap or a resend is dropped, never buffered, because the client restarts from `received()` and out-of-order retention would serve nobody. `DfuSession.cpp` wraps the Arduino `Update` library and owns a 16 KB FreeRTOS stream buffer, sized to absorb the burst that arrives while a flash sector erases; `flush()` moves one 4 KB chunk per loop tick, because every `Update.write()` can block and `loop()` owes the throttle and ESC their timing.

The stream buffer is not decoration. A plain shared buffer raced: `flush()` captured a length, blocked in `Update.write()`, then zeroed the cursor — discarding everything the Bluedroid task staged during the block, after the accepted offset and the running CRC had already counted it. The whole image transferred, `commitAllowed()` passed, and `Update.end(true)` failed on a short partition. A stream buffer is safe for one writer and one reader without a mutex, which is exactly this pair. The handle is *detached* on abort or finish and freed a full loop iteration later by `releaseIfRetired()` — freeing inside `abort()` would trade the data race for a use-after-free, since abort runs on the loop task while a BLE callback may be part-way through `stage()`. `begin()` reclaims a handle still in quarantine rather than allocating a second one, so only one buffer ever exists.

Two library facts drive the split, and both read backwards. `Update.begin()` does **not** erase (it resolves the OTA partition and resets state); the erase is lazy inside `_writeBuffer()`, per 64 KB block as data arrives. So `begin` is inline-safe. `Update.write()` is what blocks for ~150 ms on those erases, so it must not run on the Bluedroid task — the BLE callback stages, `BleControl::handle()` flushes. And the CRC is accumulated over arriving bytes, not read back from flash: the updater withholds the image's first 16 bytes until `end()` so a partial image is never bootable, which makes any read-back before then mismatch by construction.

### Button — `Button/`
Thin wrapper on GPIO5 over `ButtonGestureLogic` (pure, host-tested in `test/ButtonGestureLogicTest.cpp`). Reads the pin with `digitalRead(pin)` (wired only). Feeds the gesture every `check()` and translates intents: `Click` → beep, `Arm` → `throttle.setArmed()`, `Disarm` → `throttle.setDisarmed(Manual)`.

Arming: short click → release → hold 2000 ms, with the hold starting within 600 ms of the click (`armCharge` 0→100). Releasing before the charge completes aborts the whole gesture back to `Idle` — the window closes and re-arming needs a fresh click, so a stray tap can never leave the controller one hold away from armed. Disarming: a hold ramps power down (`powerScale` 100→0 over 2000 ms, symmetric recovery); with the throttle un-engaged a press disarms immediately. `main.cpp` reads `getPowerScale()`/`getArmCharge()` each loop to drive the disarm ramp (`power.setDisarmScale()`) and the gesture tones.

### Logger — `Logger/`
LittleFS CSV logger. `startLogging()` is called when the throttle arms; file is closed on disarm. fly-app lists, downloads and deletes logs over BLE (`LOG_*`, see BleControl).

Pure naming/paging/retention logic lives in `LogListing.h` (host-tested in `test/LogListingTest.cpp`): the log-name validator (shared with the wire contract — 1-24 printable chars, no `/` or `..`, `.csv`/`.txt`), the page builder behind `LOG_LIST`, and the retention picker. `LogStore.{h,cpp}` is the thin LittleFS wrapper and the only caller of the filesystem for both `BleControl` and the Logger's retention.

**Retention.** The Logger keeps 24 KB of the partition free. At the start of each log file (`createNewFile()`) and every 30 s while logging, while free space is under the reserve it deletes the oldest log — smallest name byte-wise among valid names with size > 0, never the file being written — at most 8 deletions per check so the loop tick stays bounded. Legacy clockless `NNNNN.csv` names sort before dated `YYYYMMDD_NNN.csv` and rotate first regardless of real age (LittleFS keeps no trustworthy mtime without a clock). A single flight longer than the free space still fills the partition; failures of `print`/`flush` are logged on serial rather than ignored.

## Pin Assignments (ESP32-C3)

| Pin | Signal |
|-----|--------|
| GPIO0 | Throttle (legacy ADC, unused when ADS1115 present) |
| GPIO1 | Motor temp (legacy ADC) |
| GPIO2 | CAN TX (SN65HVD230) |
| GPIO3 | CAN RX (SN65HVD230) |
| GPIO5 | Button (pull-up) |
| GPIO6 | Buzzer PWM |
| GPIO7 | ESC PWM |
| GPIO20 | I2C SDA (ADS1115) |
| GPIO21 | I2C SCL (ADS1115) |

ADS1115 channels: A0=Throttle, A1=MotorTemp, A2=EscTemp (XAG), A3=Battery voltage (XAG/Tmotor/Hobbywing).
