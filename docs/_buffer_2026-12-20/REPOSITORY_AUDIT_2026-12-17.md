# Repository audit — 2026-12-17

Repository: `Wiewior289/robot_motion_stack_clear_usbreq`  
Branch: `work/repository-contract-audit-2026-12-15`  
Source/runtime revision audited: `7e5bfa065a9b57efc01a34d809f99a7a1d88b171`  
Documentation status verified through `e58687c0dcb5cc6e9f7e7e98734a69f7e6fa4061` (documentation-only commits after the source/runtime audit)

This is a current status digest, not a replacement for normative protocol or hardware contracts. Older dated handoff entries describe earlier implementation stages. Use this digest and current source/contracts for present behavior.

## 1. Executive state

The repository contains a substantial, independently testable Android/STM32 motion-control stack. Firmware has a real dispatcher-to-controller software binding and calls the controller cooperatively from `RobotFirmwareApp_Service()`. It does **not** yet have an operational traction loop: the platform adapter is not initialized, controller limits are zero, dispatcher readiness is false, there is no runtime local ARM path, and PWM/L298N outputs are not attached or started.

| Layer | Current state |
|---|---|
| CZAR V1 / USB CDC | Frozen transport envelope; Android USB Host and STM32 CDC integrations exist. |
| IMU diagnostic path | Integrated Android IMU batching -> CZAR -> STM32 detector/result path; physical board baseline exists. |
| Control messages | HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET codecs/routing exist; dispatcher/controller boundary is bound. |
| Motion Controller | Initialized and stepped cooperatively; fail-closed because configuration is zero and readiness remains false. |
| Traction adapter | Adapter callbacks are bound; source-level single-cycle service exists in `robot_stm32_vacuum_traction_service.c` and is host-tested. Firmware calls neither adapter Init nor that Service function. |
| Control scheduler | Portable primitive and host tests exist; scheduler is not called from firmware service. |
| Physical motion | Disabled and not commissioned. |

No firmware or Android application source was changed during this documentation audit.

## 2. Android / transport

The integrated application is `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe`. It owns the Android USB Host / CDC session and uses asynchronous `UsbRequest` with one TX owner and one completion dispatcher. It contains:
- IMU sample acquisition and batching through `modules/android_imu_probe`;
- bounded priority scheduling and a single USB TX owner;
- HEARTBEAT producer;
- STOP and SET_MOTION request producers, including a distinct `MOTION STOP` UI button;
- response correlation and diagnostic recording for existing motion-status/result paths.

These producers are requests, not evidence that the robot can move or physically stop. Android does not own PWM, wheel PI or final actuator permission. The separate `integrations/ANDROID_MOTION_PROBE/app` is an IMU capture/CSV APK, not the USB control application.

ADB over Wi-Fi and scrcpy are debug/UI channels, not a second control transport. They do not replace USB CDC between Android and STM32.

## 3. STM32 source and runtime

### Implemented and called

`RobotFirmwareApp_Init()` starts TIM2, initializes the service timing probe, starts TIM5 wheel pulse capture, initializes the firmware-owned `RobotMotionController` against `motion_bench.control_dispatcher` and the adapter's `RobotMotionPlatformOps`, and explicitly holds dispatcher readiness false.

`RobotFirmwareApp_Service()` calls `RobotMotionController_Step()` within the full cooperative service. This is the existing main-loop cadence, not a fixed-rate motion-control tick.

The dispatcher has bounded P0 STOP and P1 SET_MOTION slots, heartbeat progression, command freshness/replay protection and lease/watchdog state. The controller consumes those slots in Step. With `motion_controller_ready == 0`, the running dispatcher returns `REJECTED_BAD_STATE` for both STOP and SET_MOTION. The controller is bound; rejection is due to the deliberate readiness gate, not a missing controller.

### Implemented in source, not active in target runtime

Source-level modules include:
- TIM5 pulse capture and atomic left/right snapshots;
- age-qualified wheel-speed estimator and direction-epoch tracking;
- differential target calculation;
- per-wheel PI;
- per-wheel startup acquisition and shared startup-to-PI handoff;
- non-blocking coast/quiet/deadtime and direction-reversal sequencing;
- signed-duty L298N driver;
- vacuum-platform adapter callback bridge and `RobotMotionPlatformOps`;
- adapter-owned single-cycle traction service in `robot_stm32_vacuum_traction_service.c`;
- portable `RobotMotionController`;
- fixed-phase `RobotControlScheduler`.

The STM32CubeIDE project includes the full `Core` source path, and the adapter host fixture calls the single-cycle traction service. However, the application runtime only binds the controller to adapter callbacks: `RobotFirmwareApp_Init()` does **not** call `RobotStm32VacuumPlatformAdapter_Init()`, and `RobotFirmwareApp_Service()` does **not** call `RobotStm32VacuumPlatformAdapter_Service()`. Thus the adapter-owned estimator/startup/PI/output cycle is not active in runtime. The L298N driver is not initialized, attached or started; no traction PWM channel is started.

The scheduler is not called by `RobotFirmwareApp_Service()`; no motion-control period or scheduler overrun-to-safe-state integration has been selected.

### Safety and enablement boundary

- `RobotMotionControllerConfig` is all-zero; ARM cannot succeed.
- There is no runtime caller of `RobotMotionController_Arm()`.
- PC13 is allocated in CubeMX but not sampled/debounced or connected to local ARM policy.
- `RobotEstopRelay_Init()` forces PC1 LOW; `RobotEstopRelay_RequestPermit()` has no runtime caller.
- No qualified physical interlock or relay-contact feedback path exists.
- The default peripheral backend reports MOSFET channels unavailable/UNKNOWN/rejected.
- No INA226 acquisition driver was found in the active firmware source.
- No production event-to-actuator procedure engine is integrated.

A queued Android STOP, transport ACK or application response is not a physical E-STOP or proof of standstill.

## 4. Physical service timing evidence

The physical snapshot captured on 2026-12-17:
- sample count: 712,558;
- last / max service execution: 79 / 121 µs;
- last / max entry interval: 81 / 123 µs;
- invalid calls: 0.

The probe surrounds the complete `RobotFirmwareApp_Service()`, including controller Step, peripheral manager, LED, CZAR RX/TX/parser, LCD observer/renderer/driver and probe overhead. This baseline did not include active Android IMU or intentionally saturated USB traffic. It is not a zero-load measurement.

The 79 and 81 µs last values are different measurements. The 121 and 123 µs maxima may belong to different samples. Do not compare/divide them to infer CPU utilization or slack. The snapshot is aggregate-only and does not qualify a fixed control period.

SERVICE TIMING V1 readout uses 0x17/0x18; response body 0x18 is 32 bytes (44 bytes including the 12-byte application header). The Linux client `tools/robot_service_timing.py` is one-shot. The Android USB Probe does not currently decode SERVICE_TIMING_RESPONSE.

## 5. Hardware power-domain reconciliation

For the inspected WeAct STM32F4 64-pin CoreBoard V1.1:
- SB3 is not populated; only bare solder pads are present.
- USB-C connector VBUS and board VCC are separated.
- The PCB includes reverse-current protection.
- STM32 logic VCC is intended to be supplied from the robot pack through the logic regulator while the Android USB cable remains connected for CDC data. This does not feed the Android host's USB VBUS.

These observations apply to the inspected board revision only.

Keep three distinct electrical nets/roles separate in every document:
1. **Android-host USB VBUS +5 V:** powers the relay-driver module through the physical NC E-STOP contact.
2. **STM32 board VCC:** independent logic supply for STM32 and INA226 VCC/I2C.
3. **INA226 VBUS sense:** intended to observe the MAINBOARD rail downstream of the E-STOP relay contact; physical wiring and acquisition remain uncommissioned.

The relay module's onboard Q1 drives its coil; PC1 connects directly to S. PC1 is a firmware permit output, not proof of mechanical relay state. The physical NC E-STOP contact interrupts module supply independently of firmware. Actuator MOSFET CH4 is not used for E-STOP.

## 6. Contract and documentation corrections made

- Updated README, project handoff, hardware contracts, firmware baseline and safety architecture to record the inspected board's SB3/VCC/USB-C VBUS topology.
- Replaced ambiguous “STM32 USB-side +5 V” wording with “Android-host USB VBUS +5 V” where the text refers to the relay module supply, distinct from STM32 board VCC.
- Corrected SERVICE TIMING V1 registry entry for 0x18 from 28-byte to 32-byte body. The fields and literal vector already described 32 bytes.
- Corrected old descriptions that claimed the controller was not connected to firmware. Current state is controller initialized/bound/stepped cooperatively, but still fail-closed.
- Corrected old descriptions that claimed adapter estimator/startup/PI source was absent. Those modules exist in source; adapter Init remains withheld.
- Marked old pre-binding implementation plans and handoffs as historical where they contradicted current source.
- Marked the early echo-only CZAR integration README as historical and corrected its obsolete claim that the current firmware has no application dispatcher.
- Changed the provisional timing profile's watchdog/lease/STOP statements from active-sounding prose to explicit target requirements.
- Updated the control-link contract: STOP/SET_MOTION are rejected because readiness remains false, not because a controller is absent.
- Rewrote the data-path document to distinguish the integrated Android USB Probe from the separate standalone Motion Probe.
- Kept CZAR V1, C/Java runtime logic, Android UI behavior and physical wiring unchanged.

## 7. Verification and CI evidence

At source/runtime audit revision `7e5bfa065a9b57efc01a34d809f99a7a1d88b171`:
- Android workflow PASS, run `49909382916`.
- Latest STM32F405 firmware build PASS, run `49908570463` on `7f2124210efe6bb8df419658318b56fb8f616a9d`.
- Comparison showed the intervening commits through the source/runtime audit revision were documentation-only; firmware source was unchanged.

Documentation verification through `e58687c0dcb5cc6e9f7e7e98734a69f7e6fa4061`:
- Android workflow on `b715bc7ccf624260a5b321019ad32e2b9388ac6c`: PASS, run `50178193420`.
- Android workflow on `eef2237e5aef0afe630b7b9e894280b11f953be3`: IN_PROGRESS at the last recorded check, run `50178627328`. The later `e58687c` commit only changes documentation.
- The comparison from STM32-tested revision `7f2124210efe6bb8df419658318b56fb8f616a9d` through `e58687c` contains documentation files only; firmware source is unchanged.
- No new STM32 build was required by the workflow's firmware path filter because no firmware source or build configuration changed.

This audit did not flash firmware, change hardware wiring, activate the relay, initialize the adapter, start PWM or energize motors.

## 8. Recommended next engineering sequence

1. Complete loaded timing characterization on physical STM32: Android IMU batching, normal USB CDC traffic and defined higher-load cases. Keep ADB Wi-Fi/scrcpy separate from the USB CDC control path and record their effect on Exynos load.
2. Select a control period and start-lateness tolerance from measured worst-case behavior; define an explicit scheduler-overrun response that returns the controller to a safe state.
3. Review the adapter as one chain against host tests and current contracts. Confirm input capture, estimator age/scale, active-wheel gate, startup handoff, PI limits, reversal sequencing and stop/fault behavior.
4. Implement and qualify local PC13 release-at-boot/debounce/ARM policy, relay-permit policy and the required physical interlock/feedback chain.
5. Supply production adapter/controller configuration only from measured geometry, encoder scaling, speed/current/thermal limits and stop/reversal behavior.
6. Only after those gates are met, perform staged motor-power commissioning with an independent reachable power cutoff. Until then, keep dispatcher readiness false and all traction outputs disabled.

Do not use this audit digest as permission to enable motion. It is a reconciliation of repository state and open engineering gates.
