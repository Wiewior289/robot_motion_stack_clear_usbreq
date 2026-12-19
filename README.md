# robot_motion_stack

A modular Android + STM32 motion-control workspace. The repository keeps independently testable modules separate from hardware-specific applications and firmware integrations.

## Current state

Before continuing implementation, read [Project State and Handoff](docs/PROJECT_STATE_AND_HANDOFF.md) and the [2026-12-17 repository audit](docs/REPOSITORY_AUDIT_2026-12-17.md). The handoff records implementation chronology; the audit digest is the current cross-layer status summary. Keep both synchronized with source, contracts, test results and hardware evidence.

- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe`: Android USB Host / CZAR V1 diagnostic application with LINK and TESTS/LOCAL tabs, local and synthetic IMU profiles, automatic five-profile LOCAL/USB suites, bounded RAM/rotating CSV logging, and SERVICE TIMING V1 requests routed through its single TX owner. Traction DRY_RUN is not integrated. STM32 bench-scoped ARM/DISARM request routing and authoritative responses are implemented through the existing CZAR owner; the matching Java codec and manual console are integrated into the same bounded priority scheduler and sole TX owner. The console supports ARM/DISARM, independent P0 STOP, held direction controls with release-to-STOP, velocity/lease controls, heartbeat cadence and link/lease status readouts.
- `integrations/STM32_firmware/STM32F405_USB_CDC`: STM32F405 USB CDC firmware and frozen CZAR V1 implementation.
- `modules/android_imu_probe`: Android sensor acquisition, timestamp preservation, per-sensor ring buffers and rolling vector averages.
- `modules/robot_motion_payload`: pure-Java application payload and control-link codecs; platform telemetry codecs are not implemented yet.
- `integrations/ANDROID_MOTION_PROBE/app`: standalone Android APK for uncalibrated accelerometer/gyroscope + game-rotation-vector capture and CSV export.
- `protocol/`: canonical protocol contracts and golden vectors.
- `info/`: raw hardware observations and sensor logs. These files are retained as evidence, not treated as protocol specifications.

The existing USB and STM32 implementations are preserved as integrations. The IMU capture
profile is limited to uncalibrated accelerometer/gyroscope channels and the game rotation
vector. CZAR V1 remains the frozen transport envelope. ROBOT MOTION payload V1 defines the
common application header and core IMU_BATCH/MOTION_RESULT messages; ROBOT CONTROL LINK V1
defines control/peripheral messages; PLATFORM TELEMETRY V1 defines the polled traction
telemetry extension. Core and control-link Java/C codecs are implemented; telemetry codecs
are not implemented yet. The STM32F405 USB CDC + CZAR + IMU/MOTION_RESULT path has been built,
flashed and verified on the physical board (2026-12-14); see
`docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md` for the firmware baseline, current CubeMX
pin allocation and test-session measurements. ROBOT CONTROL LINK V1 dispatcher groundwork
exists. The separate BENCH CONTROL V1 extension (0x19/0x1A) routes ARM/DISARM requests through a firmware-owned callback into the Motion Controller and reports its actual state, fault flags and ARM rejection reason; REARM is deliberately unsupported pending fault-clear semantics. A HAL-independent STM32 application-message router validates the common header and request direction before bench dispatch. The vacuum-platform adapter contains atomic encoder feedback projection, differential
wheel targets, PI primitives, non-blocking L298N coast/quiet/deadtime sequencing and a
fail-closed `RobotMotionPlatformOps` bridge. The accepted primary design is an adapter-owned
per-wheel control-mode manager (INACTIVE / STARTUP / CLOSED_LOOP / FAULT) with a shared,
bumpless startup-to-PI handoff and common post-handoff traction fault. The passive per-wheel
startup-acquisition helper remains the qualification mechanism. The single-cycle traction service is implemented in
`robot_stm32_vacuum_traction_service.c` and host-tested. A firmware-owned Motion Controller is bound to the adapter callbacks and stepped from `RobotFirmwareApp_Service()`. The HAL-independent fixed-phase `RobotControlScheduler` is integrated into that service path as a 1,000 µs motion tick with 250 µs maximum start lateness. It paces `RobotMotionController_Step()` and, only when the adapter is initialized and drive is started, the adapter traction cycle. It uses wrap-safe deadlines, execution-time measurement, no catch-up bursts and latched overrun reporting; an overrun causes a one-shot local DISARM/STOP path. These are provisional bench-profile values, not qualified under concurrent Android IMU/USB load. The adapter is now initialized from the live TIM5 capture owner with the measured 235 mm wheel-axis track, 720 selected-edge counts/revolution and 191640 µm nominal wheel circumference. The L298N driver is attached to TIM1_CH1/TIM3_CH2 and both PWM channels are started at zero duty; the fixed-phase motion tick refreshes the atomic encoder snapshot and wheel-speed estimator in standby, then calls the adapter traction service when a valid target exists. Startup/PI/quiet/reversal values are carried from the existing host-test bench fixture as provisional bring-up values, not production-qualified motor constants. The supervised bench profile now supplies bounded controller limits and an explicit initial-ARM exception for the zero-output boot state, because a stationary single-channel encoder has no edge history from which to prove stopped. The adapter reports live capture-snapshot validity, initialized/started drive readiness, software fault/interlock status, and encoder-derived quiet after a wheel has actually been driven. Android ARM is accepted only after the STM32 controller checks the profile, heartbeat, adapter readiness and fault state; successful ARM then requests PC1 relay permit. PC1 is not contact feedback and the physical NC E-STOP remains independent. After motion, STOP completion requires encoder-derived quiet qualification; loss of that evidence times out to FAULT. This is a supervised bench bring-up profile, not a production safety qualification. P0 STOP is accepted independently of readiness and reaches the local controller stop path; with the adapter uninitialized this is a no-output software request, not physical stop evidence. A separate passive service timing probe measures cooperative service execution time and entry interval using TIM2. Its additive SERVICE_TIMING V1 readout (0x17/0x18) uses the existing CZAR response owner; C codec, literal vectors, bench routing and deferred reset are implemented and host-tested. A physical-board snapshot was captured on 2026-12-17: 712,558 completed samples, last/max service execution 79/121 µs, last/max entry interval 81/123 µs, invalid calls 0. The outer USB/IMU/LCD cooperative service continues between motion ticks. Local interlocks, physically qualified stopped-state feedback and hardware commissioning remain incomplete; no motion is enabled.

## Android build

Open the `android/` directory in Android Studio, or use a local Gradle 9.6.0 installation with JDK 17:

```sh
gradle -p android projects
gradle -p android testDebugUnitTest
gradle -p android assembleDebug
```

Build one target:

```sh
gradle -p android :android_imu_probe:testDebugUnitTest
gradle -p android :robot_motion_payload:testDebugUnitTest
gradle -p android :motion_probe:assembleDebug
gradle -p android :usb_probe:assembleDebug
```

APK outputs:

- Motion Probe: `integrations/ANDROID_MOTION_PROBE/app/build/outputs/apk/debug/app-debug.apk`
- USB Probe: `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/build/outputs/apk/debug/stm32_usb_probe-debug.apk`

The Android build uses compile SDK 36, minimum SDK 24 and Java 11 source compatibility. The build tool itself runs on JDK 17. No NDK is configured yet because the current IMU acquisition/filter path is Java-only; add native code only when a measured requirement justifies JNI/C++.

## STM32 service timing diagnostics

The one-shot Linux client is `tools/robot_service_timing.py`. Install pyserial and run one
snapshot after a measurement window:

```sh
python3 -m pip install pyserial
python3 tools/robot_service_timing.py --port /dev/ttyACM0 --operation snapshot --csv timing.csv
```

Use `--operation reset` to capture the pre-reset counters, request a deferred reset, then
verify the reset with one follow-up snapshot. The utility does not poll continuously. On the
current WeAct STM32F4 CoreBoard V1.1, PA11/PA12 are connected to the USB-C D-/D+ path and CDC
has been exercised with the Android host. SB3 is unpopulated; VCC is separated from USB-C
VBUS and reverse-current protection is present. The board can use an external pack/regulator
supply on VCC while USB CDC remains connected, without feeding the host VBUS. This is a
board-specific observation, not a generic statement about other STM32 boards. It is also
separate from the INA226 VBUS sense inputs, whose physical wiring remains unverified. Confirm
the actual Linux CDC device name before running the utility. The full STM32 build must pass
before flashing.

## STM32 build

Open `integrations/STM32_firmware/STM32F405_USB_CDC/STM32F405_USB_CDC.ioc` or the Eclipse project in STM32CubeIDE. Android Gradle and STM32CubeIDE are deliberately separate build systems.

## Architecture rules

1. `modules/` contains reusable logic; `integrations/` contains applications and firmware assembled for a concrete target.
2. Android and STM32 do not share a runtime or build system.
3. `protocol/CZAR_V1.md` is the canonical CZAR V1 contract. Do not silently change its wire format.
4. Raw sensor samples retain their Android event timestamp and are stored separately from filtered values.
5. Requested sensor sampling periods are requests, not timing guarantees. Measure event timestamp deltas and callback latency.
6. Treat protocol/CZAR_V1.md as the frozen transport contract. Treat protocol/ROBOT_MOTION_PAYLOAD_V1.md as the common header/core-message contract, protocol/ROBOT_CONTROL_LINK_V1.md as the control plane, and protocol/PLATFORM_TELEMETRY_V1.md as the polled telemetry extension. Keep sensor acquisition, application serialization and transport framing separate.
7. Keep the Java and C codecs independent of USB/CZAR. Both must pass the same literal
   payload-only golden vectors.

See [Protocol contract index](protocol/README.md), [Project State and Handoff](docs/PROJECT_STATE_AND_HANDOFF.md), [Alpha Viam Rover traction audit](docs/ALPHA_VIAM_ROVER_AUDIT_AND_TRACTION_CONTROL_DESIGN.md), [STM32 control stack architecture and integration order](docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md), [repository layout](docs/architecture/REPOSITORY_LAYOUT.md), [Android IMU pipeline](docs/architecture/ANDROID_IMU_PIPELINE.md), [robot control/link architecture](docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md), [Robot Motion data path](docs/architecture/ROBOT_MOTION_DATA_PATH.md), [application payload V1](protocol/ROBOT_MOTION_PAYLOAD_V1.md), [payload golden vectors](protocol/ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md), [control link V1](protocol/ROBOT_CONTROL_LINK_V1.md), [bench control V1](protocol/BENCH_CONTROL_V1.md), [platform telemetry V1](protocol/PLATFORM_TELEMETRY_V1.md), [telemetry golden vectors](protocol/PLATFORM_TELEMETRY_V1_GOLDEN_VECTORS.md), [STM32 implementation handoff](docs/STM32_INTEGRATIONS/ROBOT_MOTION_PAYLOAD_V1_HANDOFF.md) and the [IMU module contract](modules/android_imu_probe/MODULE_CONTRACT.md).


## Hardware safety and local autonomy

Read [STM32 local autonomy and E-STOP](docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md) before connecting actuator power or adding Android command handling. Android sends bounded requests and timestamped observations; STM32 owns command policy, leases, local state machines, motion execution and safe behavior after link loss. The E-STOP architecture uses a de-energize-to-isolate relay contact in the MAINBOARD battery feed. The relay module's coil-driver board receives its +5 V from the Android-host USB VBUS line through the physical NC E-STOP; this is separate from the STM32 board VCC supply and from the 4S1P-powered actuator MOSFET module. STM32 PC1 (3.3 V logic) connects directly to the relay module S input; the module already contains its own NPN low-side coil driver (Q1 marked J3Y), input LED and R1 marked 151 (150 ohm), plus flyback diode D1. Module + receives Android-host USB VBUS +5 V and module - connects to common logic GND. MOSFET-module CH4 is not used for E-STOP. The physical NC E-STOP contact interrupts the relay module's host-side +5 V feed independently of firmware, while STM32 board logic remains powered from its independent VCC supply. The exact board header order must follow the + / - / S markings, not connector orientation. INA226 `0x41` measures main-brush current and `0x44` vacuum current. Both INA226 VBUS inputs are intended to monitor the post-relay MAINBOARD bus. INA226 VCC/I2C remain on the always-on STM32 board VCC logic domain, which is independent of USB-C connector VBUS; the separate INA226 VBUS measurement wiring is not yet commissioned.
### Latest hardware and perception decisions (2026-12-15)

Both INA226 VBUS inputs are intended to monitor the common MAINBOARD rail downstream of the E-STOP relay contact. INA226 VCC and I2C logic remain powered from the always-on STM32 board VCC supply, independent of USB-C connector VBUS. This is post-relay bus-voltage feedback, not mechanical relay-contact feedback. The WeAct STM32F4 CoreBoard V1.1 USB-C power topology has since been physically clarified by the project owner: SB3 is not populated, board VCC and connector USB VBUS are separated, and the PCB includes reverse-current protection. The intended arrangement is external pack/regulator power on VCC while USB CDC remains connected to the Android host, without backfeed into host VBUS. This statement concerns the STM32 board connector power path only; it does not verify the separate INA226 VBUS sense wiring. Visual odometry is deferred until the Exynos 9810 PCB has its final mechanical mounting and camera angle; hardware/motion fundamentals come first. Vision-derived anomalies require temporal persistence and reference reacquisition/consistency after tracking loss; no frame count or numeric threshold is frozen yet.

The STM32 firmware contains a HAL-independent, age-qualified wheel-speed estimator,
atomic left/right TIM5 snapshot, per-wheel direction epochs, startup acquisition helper,
non-blocking output sequencer and L298N driver. The adapter now has a source-level,
single-cycle traction service with per-wheel modes, independent startup acquisition,
active-wheel feedback gating, shared feed-forward + PI handoff and common post-handoff
feedback fault. Host-test fixtures and CI steps have been added for the service and real
L298N driver; check the current workflow result before assigning HOST_TESTED. The adapter callbacks are bound to a firmware-owned `RobotMotionController` through `RobotMotionPlatformOps`, and the controller is stepped by the fixed-phase `RobotControlScheduler` from `RobotFirmwareApp_Service()`. The current bench firmware initializes the adapter, attaches the L298N driver and starts PWM carriers at zero duty; the controller has a nonzero supervised bench configuration and the dispatcher/ARM path is integrated. These are software bring-up capabilities, not proof of physical motor operation or commissioned safety. Physical stop qualification, independent interlocks and hardware commissioning remain incomplete; missing encoder pulses are not proof of a physical stopped-state.



The 2026-12-15 wheel-control policy is now implemented in the source-level traction service:
per-wheel INACTIVE / STARTUP / CLOSED_LOOP / FAULT modes, independent startup acquisition,
zero-target exclusion from the active-wheel control gate, complete-pair-only odometry
validity, shared bumpless feed-forward + PI handoff, prepared-direction enforcement in the
L298N driver, non-blocking reversal sequencing and common latched COAST-both fault after
post-handoff feedback loss. The new adapter and driver host-test sources and CI steps are
committed; consult the current handoff for the latest workflow result before treating them
as HOST_TESTED. The controller runtime binding exists but remains fail-closed; the adapter is not initialized and the driver/PWM are not attached or started. Caller-supplied duty,
timeouts, speed limits, PI gains and reversal deadtime remain uncommissioned; readiness,
interlocks, ARM, physical stopped-state and motor enable remain fail-closed.

## 2026-12-18 P0 STOP path correction

The traction bring-up branch now accepts ROBOT CONTROL LINK V1 P0 STOP independently
of `motion_controller_ready`; SET_MOTION remains gated by controller readiness.
The firmware Motion Controller consumes a pending STOP before platform-feedback
qualification and issues the local platform stop callback. The uninitialized vacuum
adapter treats STOP as a successful no-output request because no drive can have been
attached or started before adapter initialization. During an active stop, invalid
feedback is never interpreted as physical STOPPED; a configured stop timeout latches
FAULT. Host regression cases cover STOP while disarmed, STOP preemption of active
motion and stop-feedback loss. These are source/test changes only; CI and physical
target verification must be recorded separately.
