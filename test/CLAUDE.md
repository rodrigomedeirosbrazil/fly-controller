# test/ Directory

This directory contains unit tests for the fly-controller firmware. It is the standard PlatformIO test directory, as described in the [PlatformIO Unit Testing docs](https://docs.platformio.org/en/latest/advanced/unit-testing/index.html).

## Contents

- `PowerTest.cpp` - Unit tests for the `Power` class, covering battery limit calculation (PWM mapping is covered by `ThrottleOutputLogicTest.cpp`).
- `PeriodicTriggerTest.cpp` - Unit tests for `PeriodicTrigger` (`src/Sound/PeriodicTrigger.h`), covering fire-on-entry, periodic re-fire, reset-on-clear, and millis() rollover.
- `SoundLogicTest.cpp` - Unit tests for `SoundLogic` (`src/Sound/SoundLogic.h`), covering the continuous state layer never expiring, event preemption and state resumption, `setState()` idempotency, queued-event ordering, queue-overflow drop policy, and millis() rollover across both layers.
- `AdcRailTest.cpp` - Unit tests for `isAdcRailed` (`src/Sensors/AdcRail.h`): a pin at the 3.3 V ADC supply is rejected even when the converted voltage is inside the band (14S divider rails near 76 V), real pack voltages up to 115 V are not.
- `ControlProtocolTest.cpp` - Unit tests for `ControlProtocol` (`src/BleControl/ControlProtocol.h`), covering the CMD/RSP frame codec, the pinned 79-byte telemetry and 53-byte INFO layouts, the log/scan-result opcodes and their gating, the MTU-bounded reply limits, the two-bit signal-state packing, the append rule in both directions of version skew, the auth/armed dispatch gate, the config group structs (including the full-struct rule for CFG_SET POWER (`configPowerSetIsComplete`), the 10 mV wire conversion, the 12-byte ConfigPower layout), the remaining-time quality values, the deferred request queue's FIFO and drop-newest policy, and the beep high-water mark.
- `SettingsValidationTest.cpp` - Unit tests for `SettingsValidation` (`src/Settings/SettingsValidation.h`), covering every extracted range and asserting the thermal ordering check (start below maximum, still validated although the limiter ignores the start); the voltage pair still has no ordering check.
- `ThermalHoldControllerTest.cpp` - Unit tests for `ThermalHoldController` (`src/Power/ThermalHoldController.h`): inactive at 100 %, activation from the pilot's throttle plus headroom, 10 %/s down (3 %/s more than 40 °C under the maximum) and 2 %/s up with real elapsed time, the 3 °C predictive-activation hysteresis, the 12 s rate history, release, the backstop at the maximum, sensor loss releasing at 2 %/s with history cleared, no predictive activation below 20 % reference, the hot re-arm case, the 10 s release hold (restarted by a restricting sample) and no 100 ↔ ceiling flicker with the temperature wandering around the target.
- `ThermalLimitControllerTest.cpp` - Unit tests for `ThermalLimitController` (`src/Power/ThermalLimitController.h`): no clipping on a cold takeoff, the boost with the gain measured in-winding and fixed on the external sensor, the stop at the sustainable level under the target, the floor over the maximum, the 10 %/s down and 5 %/s up limits, the 2 %/s climb within 8 °C of the target on the in-winding sensor (5 %/s on the external one), learning (raise, lower bound from a steady cruise, lowering, nothing learned from the rise after a throttle release), session reset keeping the learned level, params change, sensor loss and return, hot re-arm, a maximum below the reading, millis() rollover, the emergency cutoff (rise at the floor; temperature needing power and a rising reading; the cap under the sensor range; the 2 s lead on a fast in-winding rise; a reading that jumps through the band not tripping; release only cooled with the throttle released, kept through a lost reading and a session reset), and golden traces against the Python reference.
- `ThermalLimitPlantTest.cpp` - Closed-loop tests of `ThermalLimitController` against T-Motor and XAG plants and six variants, six scenarios (four with the pilot pushing, two reducing the throttle at the limit), three noise seeds: peak at or under the maximum while pushing (known overshoots: 2.5 °C allowed with 1.5 times the heat on the external sensor, 8 °C with a sensor coupled half as well), ceiling at or over the start level under the target, settling near the target, no step down, a healthy motor never cut and never under the floor, takeoff not cut, the boost from cold (T-Motor at least 13 s at 100 %, XAG 5 s); and three faults starting at 200 s (locked rotor, airflow lost, eight times the heat): cut within a bounded time and kept cut, a locked rotor with the maximum at 145/150 °C cut before the CAN reading leaves its range, airflow lost at half throttle lowering the floor without a cutoff, and the cutoff returning only with the throttle released.
- `LimitReportHoldTest.cpp` - Unit tests for `LimitReportHold` (`src/Power/LimitReportHold.h`): nothing before the first clipping, the hold time, restart on a new clipping tick, reset, and millis() rollover.
- `ThermalHoldPlantTest.cpp` - Closed-loop tests of `ThermalHoldController` against synthetic T-Motor-like and XAG-like first-order plants with current lag and integer noisy readings: the reading never exceeds the maximum, settles in the margin band, the ceiling does not drift to 0 % over 10 minutes, and no abrupt ceiling step in a surge near the limit.
- `CellSocTest.cpp` - Unit tests for `socFromPackMilliVolts` (`src/BatteryMonitor/CellSoc.h`), the voltage-to-SoC curve per cell: 100 % at 13S, 14S and 24S full packs, the 3.7 V point, 0 % at 2.5 V per cell, above the curve and zero cells.
- `VoltageFormatTest.cpp` - Unit tests for `formatMilliVolts` (`src/Telemetry/VoltageFormat.h`), covering the three-digit decimal at every boundary, values above 65535 (up to 115000) and an exhaustive round-trip over the first 65536 millivolt values — the property the old per-site formatting broke silently.
- `DfuSessionTest.cpp` - Unit tests for `DfuSession` (`src/BleControl/DfuSession.h`), the firmware-update transfer engine: size validation, the offset acceptance rule (exact match only — gaps, resends and overshoots are all dropped rather than buffered), CRC accumulation, commit gating on completeness and CRC, and that abort is safe before begin.
- `AntBmsParserTest.cpp` - Unit tests for `AntBmsParser` (`src/AntBms/AntBmsParser.h`): CRC16/Modbus, the status request, the name matcher, the frame assembler against chunks split anywhere (inside `AA 55`, after `7E`) and payload pairs equal to `AA 55`/`7E A1`, and the status decoder (two real captures, 22S from aiobmsble and 14S from a JNFN pack in the field; rejected cell/probe counts that do not fit the length).
- `LogListingTest.cpp` - Unit tests for `LogListing` (`src/Logger/LogListing.h`): the log-name validator (identical to fly-app's), byte-wise cursor ordering, hiding zero-byte placeholders, page fit at the iOS (178) and Android (240) payload limits, the fixed-window builder over unsorted input, and the retention picker.
- `SignalArmContractTest.cpp` - Unit tests for `SignalArmContract` (`src/Power/SignalArmContract.h`), the battery-voltage arm-time contract: the deferred snapshot, the loss debounce, invalid-at-arm disabling the signal, re-arming, and millis() rollover.
- `TempProtectionMonitorTest.cpp` - Unit tests for `TempProtectionMonitor` (`src/Power/TempProtectionMonitor.h`): both edges debounced, a flapping signal held suspended, millis() rollover.
- `PowerAlertLogicTest.cpp` - Unit tests for `PowerAlertLogic` (`src/PowerAlert/PowerAlertLogic.h`): arm/cause gating, the clipping gate (limited but not clipped is silent), entry beep then every interval, hovering at the ceiling not spamming, the 10 s clip hold, and millis() rollover.
- `TempProtectionAlertLogicTest.cpp` - Unit tests for `TempProtectionAlertLogic` (`src/TempProtectionAlert/TempProtectionAlertLogic.h`): the 0/10/30/60 s-then-60 s backoff, alarm on arming with a protection already suspended, restart when another protection joins, "restored" only when every protection is back, silence while disarmed.
- `RemainingTimeLogicTest.cpp` - Unit tests for `RemainingTimeLogic` (`src/RemainingTime/RemainingTimeLogic.h`), the remaining-flight-time estimator: 10 s motor-time blocks and the asymmetric EMA (tau 120 s up, 600 s down), the average frozen off-motor, 10 s publication with immediate quality changes, voltage-mode anchoring/dead-reckoning/loaded-voltage floor, the coulomb-count-to-voltage switch without a jump, learning (180 s minimum, under-10 A refusal, current-loss veto, ½ blend, clamp, one arm session, no reseed), the 1 A divisor floor, millis() rollover, and a takeoff/climb/cruise/glide profile replay.
- `BmsCapacitySyncLogicTest.cpp` - Unit tests for `BmsCapacitySyncLogic` (`src/BmsCapacitySync/BmsCapacitySyncLogic.h`): the 3 s stability window, restart on a changed or dropped value, alternating values never applying, the range edges and once-per-value out-of-range report, pending while armed, nothing applied when equal to the adopted value, the first value adopted even if equal to the configured one, and millis() rollover.
- `HobbywingCanParserTest.cpp` - Unit tests for `HobbywingCanParser` (`src/Hobbywing/HobbywingCanParser.h`): StatusMsg1 (RPM, direction) and StatusMsg2 (current, ESC temperature) decoding, signed current with negatives clamped to 0, single-frame and exact-length acceptance, and `classifyEscTemp` (`Stale` / `Invalid` / `Valid`).
- `CapacityRescaleTest.cpp` - Unit tests for `rescaleRemainingMah` (`src/BatteryMonitor/CapacityRescale.h`): percentage kept, unknown old capacity reported full, clamp, no overflow.
- `CurrentPlausibilityTest.cpp` - Unit tests for `CurrentPlausibility.h` (`src/Telemetry/`): magnitude of negative currents, INT32_MIN rejected, the inclusive 1000 A limit, high real currents passing, no BMS fall-through on an implausible backend value, BMS fallback, and the per-episode reject counter.
- `LongRestCorrectionTest.cpp` - Unit tests for `LongRestCorrection.h` (`src/BatteryMonitor/`): the upward-only correction past the 20-point gap, normal post-flight voltage recovery ignored, the inclusive threshold, a lower voltage never correcting, and zero capacity.
- `JkBmsParserTest.cpp` (extended) - frame rejection for an unconfirmed base offset or implausible current, and reverse current accepted.
- `BatteryRecalibrationLogicTest.cpp` (extended: boot on a settled voltage with its band and 10 s cap, and the repeating 5 min long-rest event) - Unit tests for `BatteryRecalibrationLogic` (`src/BatteryMonitor/BatteryRecalibrationLogic.h`): boot calibration after 2 s of motor-stopped, valid-voltage quiet and only once per power-on, boot waiting for a valid voltage or a stopped motor, rest recalibration 30 s after a stop and once per stop event, re-arming only after the motor runs, a motor blip or invalid-voltage gap restarting the wait, and millis() rollover.
- `BmsAlertLogicTest.cpp` - Unit tests for `BmsAlertLogic` (`src/BmsAlert/BmsAlertLogic.h`): the per-cell cutoff (zero cells disables low cell), low cell needing both the cutoff and the delta gate, enter/exit hysteresis for all three alerts, 3 s debounce on both edges, flapping never raising, an unavailable source clearing immediately and resetting its timer, independent bits, and millis() rollover.
- `BleLinkPolicyTest.cpp` - Unit tests for `BleLinkPolicy` (`src/BleServerHost/BleLinkPolicy.h`): the phone connection parameters against Apple's accessory rules (and rejection of each violated rule), advertising interval by peripheral-link count, the peripheral-only link table (central/BMS links ignored, duplicates, unknown addresses, 4-link capacity, last-peripheral-leaving), and the once-per-link re-request rule.
- `MotorTempFilterTest.cpp` - Unit tests for `MotorTempFilter` (`src/Tmotor/MotorTempFilter.h`): seeding on the first sample, the tau step response and its independence from the sample rate, attenuation of alternating noise, zero-dt no-op, samples above the ceiling dropped (inclusive limit, negatives rejected), staleness 1 s after the last plausible sample, re-seed after a gap and not inside the window, millis() rollover, and reset.
- `ThrottleOutputLogicTest.cpp` - Unit tests for `ThrottleOutputLogic` (`src/ThrottleOutput/ThrottleOutputLogic.h`): state transitions per board config, the start slew and ramp-top cap, the shipped XAG wake-only config (straight to demand after the wait), release by RPM and by time (only at the ramp top), stale-RPM fallback, RPM 0 under command not stopping, re-open before stop confirmation, the decel limiter (down rate, instant up), ceiling placement and clip detection, disarm and fault-disarm ramps, uncalibrated, millis() rollover and the safety invariants.
- `ThrottleDemandTest.cpp` - Unit tests for the pilot-demand mapping (`src/Throttle/ThrottleDemand.h`): the engage gate, continuous rescale without a 0 to 5 % jump, the top 3 % of travel reading 100 %.
- `ThrottleCalibrationLogicTest.cpp` - Unit tests for `ThrottleCalibrationLogic` (`src/Throttle/ThrottleCalibrationLogic.h`): the normal procedure, throttle untouched at power-on (no event at all), throttle held open at power-on (needs a release first), a squeeze under `MIN_SPAN` ignored, re-squeeze during the min step, partial release (restart with beep), holding too long (silent restart, cue again), stability band, hold mean, rollover.
- `EscStatusRpmTest.cpp` - Unit tests for `EscStatusRpm` (`src/Tmotor/EscStatusRpm.h`): short ESC_STATUS frames keep the previous RPM and do not count as fresh RPM.
- `README` - Default PlatformIO README for the test directory.

## How PlatformIO Testing Works

PlatformIO's test runner compiles and uploads test code to the target device (ESP32-C3), runs the tests, and reports results over serial. Tests in this project use the **Unity** testing framework, which is bundled with PlatformIO.

Since the ESP32-C3 is a microcontroller without a standard OS, tests must either:
- Run natively on the device (flashed and executed via serial), or
- Run on the host (native environment) by mocking or reimplementing hardware-dependent code.

Currently, `PowerTest.cpp` uses the **native host approach**: hardware dependencies (`Canbus`, `Throttle`, `MotorTemp`) are replaced with plain C++ mock structs, and Arduino-specific functions (`map`, `constrain`) are reimplemented locally. This allows the tests to compile and run without a connected device.

## Running Tests

```bash
# Run all tests (using PlatformIO from the project root)
~/.platformio/penv/bin/pio test

# Run tests for a specific environment
~/.platformio/penv/bin/pio test -e lolin_c3_mini

# Run a specific test file
~/.platformio/penv/bin/pio test --filter PowerTest
```

Tests must be run from the project root (where `platformio.ini` lives), not from within `test/`.

## Writing Tests for Embedded/Arduino Firmware

### File naming and structure

- Each test file should be a self-contained `.cpp` file in `test/`.
- Name test files after the class or module under test (e.g., `PowerTest.cpp`).

### Mocking hardware dependencies

The firmware depends on hardware peripherals (CAN bus, ADC, sensors). Tests must not rely on actual hardware. Instead:

- Define lightweight mock structs that replicate only the interface methods the class under test calls.
- Embed mocks directly in the test file or a shared `test/mocks/` header.
- Copy and adapt the class under test into the test file if it cannot be compiled without the full Arduino/ESP-IDF environment, removing hardware-specific includes.

### Reimplementing Arduino built-ins

Arduino's `map()` and `constrain()` are not available on the host. Reimplement them as static methods or free functions within the test file, matching Arduino's integer semantics exactly.

### Assertions

- Use `assert()` from `<cassert>` for host-native tests.
- For on-device PlatformIO/Unity tests, use `TEST_ASSERT_*` macros from `unity.h` and wrap tests in `setUp()`/`tearDown()`/`RUN_TEST()` as required by the Unity framework.

### Test function conventions

- Prefix each test function with `test_` followed by the method or scenario name (e.g., `test_calcBatteryLimit`).
- Each test function should cover one logical behavior, including boundary conditions and failure cases.
- Print a confirmation message at the end of each test function (`std::cout << "test_X passed\n"`) for easy diagnosis when running natively.
- Call all test functions from `main()` and return `0` on success.

### Avoid global state between tests

- Instantiate a fresh object at the start of each test function, or explicitly reset all relevant state, to prevent one test from influencing another.
