# Project state and handoff

**Audit date:** 2026-12-15  
**Audited base:** `feature/stm32-test-platform-adapter-v1`  
**Base commit:** `220f81891b91f88252796066bb76efab9877acd5`  
**Initial reconciliation HEAD:** `c59c177fa2c9b7026ee56fba4c4d8788dae605ce`  
**Audit branch:** `work/repository-contract-audit-2026-12-15`  
**Document role:** factual handoff snapshot. It does not replace protocol contracts, hardware contracts or test fixtures.

> Read this file before continuing implementation or changing a contract. It records the distinction between code that exists, code on the active runtime path, on-target evidence and hardware commissioning. Do not promote a proposal to a requirement by copying it into code.


## Current reconciled snapshot (2026-12-17)

- Audited branch: `work/repository-contract-audit-2026-12-15`.
- Audited source/runtime HEAD: `7e5bfa065a9b57efc01a34d809f99a7a1d88b171`. Documentation reconciliation and final audit clean-up have since advanced the branch through `e58687c0dcb5cc6e9f7e7e98734a69f7e6fa4061`; those commits changed documentation only, not firmware or Android source.
- Android workflow at source/runtime audit HEAD: PASS, run `49909382916`. Android workflow at documentation revision `b715bc7` later completed PASS, run `50178193420`; run `50178627328` for `eef2237` was in progress at the latest check, and `e58687c` contains documentation-only changes after it.
- Latest STM32F405 build: PASS, run `49908570463` on `7f2124210efe6bb8df419658318b56fb8f616a9d`. The commits from that STM32-tested revision through the current documentation HEAD contain documentation-only changes; firmware sources are unchanged.
- The controller is instantiated, bound to the bench dispatcher and platform-ops callbacks, and stepped from `RobotFirmwareApp_Service()`. This is a fail-closed cooperative runtime binding, not an enabled motion path.
- The scheduler primitive is implemented and host-tested but is not called by the firmware runtime. It does not yet pace `RobotMotionController_Step()`.
- The vacuum adapter callback bridge and single-cycle traction service exist in source; the service implementation is in `robot_stm32_vacuum_traction_service.c` and is host-tested. Firmware binds only the callbacks: it calls neither adapter Init nor adapter Service. Controller configuration is zero; dispatcher readiness is false; no runtime ARM caller, active PC13 debounce path, relay-permit request path or initialized PWM/L298N output exists.
- A physical service-timing snapshot is now available (2026-12-17); see the target evidence note appended below.
- USB-C board VBUS/VCC isolation is confirmed for the current WeAct board: SB3 is unpopulated, reverse-current protection is present, and external VCC supply can coexist with the Android USB CDC data connection without backfeed. This is distinct from INA226 VBUS sensing, which remains a separate uncommissioned measurement path.

This snapshot supersedes older status sentences below where they describe the earlier pre-binding/pre-readout state. Historical implementation chronology is retained for traceability; the latest source state is described here and in the current contracts.

## STM32 traction runtime integration (2026-12-19)

Branch: `work/traction-bringup-contract-2026-12-18`.

The firmware runtime now performs the following at initialization:

- Starts the existing TIM5 CH1/CH2 single-edge capture owner.
- Initializes `RobotStm32VacuumPlatformAdapter` with that live encoder owner.
- Uses the measured BB-8H drive-wheel axis spacing of **235 mm**; wheel pulse geometry remains 720 selected-edge counts/revolution and 191640 µm nominal circumference.
- Initializes `RobotL298nDrive` on TIM1_CH1 (left / PA8) and TIM3_CH2 (right / PA7), with PB12–PB15 direction GPIOs, attaches it to the adapter and starts both PWM channels at zero duty.
- On every fixed-phase motion tick, refreshes the atomic left/right encoder snapshot and speed estimates, including while in standby. When a valid target exists, the same tick runs the adapter's single-cycle startup/PI/output service.

The startup/PI/quiet/reversal values are currently carried over from the existing host-test bench fixture: startup duty 200‰, first-edge and period timeouts 50 ms, estimator edge age 100 ms, stop qualifier 10 mm/s + 50 ms quiet floor, 50 ms reversal deadtime, PI Kp=1.0/Ki=0, maximum wheel speed 500 mm/s and maximum duty 1000‰. These are provisional bring-up values, not production-qualified motor constants. They must be recorded as such in any hardware test report.

Important boundary (supersedes the earlier pre-ARM snapshot): controller configuration is now nonzero and the adapter is initialized, attached to the L298N driver, and starts PWM carriers at zero duty. The adapter derives platform readiness/interlock state from software initialization and latched faults; this is not physical contact feedback or proof of commissioned traction. The supervised bench configuration allows initial ARM from the known zero-output boot state without encoder-derived stopped proof. After a wheel has been driven, STOP completion still requires encoder-derived quiet qualification. Android ARM and SET_MOTION are therefore no longer categorically fail-closed at the software layer, but physical movement, direction, current behavior, stop distance and independent safety-chain behavior remain unverified on target. Do not treat successful ARM or CI as hardware commissioning.

## Android bench-test integration snapshot (2026-12-18)

Implementation branch: `work/android-bench-tabs-recorder-2026-12-18`.

The Android USB Probe now contains LINK and TESTS/LOCAL tabs. The TESTS/LOCAL tab supports local physical SensorManager capture and deterministic synthetic IMU profiles (stationary, smooth tilt, directional sweep, impulse and mixed). Local-only mode enters the existing bounded sample queue and batch collector but does not enqueue USB telemetry. Separate USB end-to-end synthetic profile buttons use the existing IMU batch scheduler and single CZAR TX owner. HEARTBEAT remains on its existing producer. The test tab exposes P0 MOTION STOP and a zero-velocity SET_MOTION request for command-path validation; these are not physical motion/stop qualification.

Android SERVICE TIMING V1 request/response codec is implemented against the literal 0x17/0x18 vectors. A coalesced P2 diagnostic slot was added to the shared Java priority scheduler; it is serviced by the existing TX owner, after P0/P1 and before IMU telemetry. It does not create another USB writer or change CZAR V1 or the frozen 32-byte response body.

SessionLogger retains the newest 8,192 rows in RAM and rotates eight CSV segments, each capped at 16 MiB. The maximum retained CSV footprint is approximately 128 MiB per session; segment wrap overwrites the oldest segment. This replaces unbounded single-file growth. The RAM ring is process-local and is not persistent across process death.

Boundary: traction DRY_RUN with synthetic encoder feedback/mock outputs is not implemented by this Android change. The STM32 traction service still lacks an active firmware runtime call; PWM/L298N remain unattached/unstarted. The production event/action procedure engine is also not integrated. Do not mark those scenarios as run.

Android CI for the initial integrated branch revision: run `50185700600` was in progress at the time this handoff update was written. Update this status from the final workflow result before merging or distributing an APK.

## Automatic Android bench suite (2026-12-18)

The TESTS/LOCAL tab now has automatic LOCAL and USB suites. Each executes five deterministic profiles in order: STATIONARY, SMOOTH_TILT, DIRECTIONAL_SWEEP, IMPULSE and MIXED. Each profile uses its own SessionLogger session and bounded CSV rotation, with a shared suite ID, phase markers, session duration and counters. The workload window is 8 seconds per profile.

The LOCAL suite uses the local sample queue and collector without USB TX. The USB suite requires an attached STM32, sends the synthetic stream through the existing USB/CZAR TX owner and takes one read-only SERVICE TIMING SNAPSHOT after each workload window. The 8-second workload timer starts only after the capture pipeline has reported ready; USB mode then allows up to 3.5 seconds for the diagnostic exchange before draining the session. Each profile has its own bounded CSV, and a suite-level `bench_suite_<run_id>.csv` aggregates Android counters plus STM32 sample/max timing/invalid-call fields for USB profiles. It does not issue automatic timing RESET and does not activate motor outputs. The cancel control stops the active phase and prevents subsequent phases.

This is an application-level deterministic workload runner. It is not a physical robot motion model, does not execute the traction DRY_RUN service, and does not imply a commissioned event/action table. Build/test evidence must be updated from the workflow for the exact runner commit before distributing an APK.

## 1. Evidence and status vocabulary

Use these labels in documentation and handoffs. A status applies to a specific capability, not to an entire module.

| Label | Meaning |
|---|---|
| `PROPOSAL` | Discussed or documented as a possible design. Not a binding interface or implemented behavior. |
| `DECIDED` | Explicitly agreed requirement. The decision source and scope must be linked. |
| `FROZEN` | Normative interface/format. Changes require an additive version or an explicit migration decision. |
| `IMPLEMENTED` | Source code exists. This alone does not mean it is called by the firmware/application. |
| `HOST_TESTED` | A host-side test exists and was run successfully in a recorded test result. A test source file alone is not proof of a recent passing run. |
| `INTEGRATED` | The implementation is called from the actual application/runtime path. |
| `VERIFIED_ON_TARGET` | A recorded test was performed on the named physical target and the evidence is linked. |
| `COMMISSIONED` | Physical wiring, polarity, limits, feedback and acceptance criteria have been measured and approved for the stated operating envelope. |
| `SUPERSEDED` | Historical information. Kept for traceability, but must not be used to implement current behavior. |

Do not use an unqualified word such as “done”, “supported” or “verified” where the distinction above matters.

## 2. Current repository boundaries

The repository is one source-control unit, not one executable.

- `modules/`: reusable, transport-independent or platform-independent logic.
- `integrations/`: Android applications and target-specific firmware integrations.
- `protocol/`: normative transport, common application header/core payload, control-link and platform-telemetry contracts plus literal golden vectors.
- `docs/architecture/`: responsibility boundaries and system-level integration plan.
- `docs/measurements/` and `info/`: measurements and raw evidence. Preserve raw evidence; put interpretations in documentation.
- `tests/`, test sources under modules, and `.github/workflows/`: verification sources and CI.

Do not move CubeMX-generated sources, change the `.ioc`, or reorganize integration projects as a documentation-only cleanup.

## 3. Verified implementation snapshot

The table describes the audited source tree. “Implemented” does not mean commissioned.

| Area | Audited state | Important boundary |
|---|---|---|
| CZAR V1 transport | `FROZEN`; C framing/parser and Android transport implementation exist | CZAR payload is opaque. Do not merge application semantics into the transport parser. |
| Robot Motion payload V1 | Java and C codecs and payload golden-vector files exist | Keep codecs independent of USB/CZAR. Verify both codecs against literal fixtures; do not generate fixtures from the codec under test. |
| Android IMU acquisition | Reusable `android_imu_probe` module exists; Motion Probe and USB Probe consume the acquisition functionality in separate applications | Requested sensor periods are not measured event cadence. Preserve event timestamp, callback timestamp and delivery delay separately. |
| Android USB CDC | Current USB Probe transport uses `UsbRequest`, not the old `bulkTransfer()` implementation | One IN request, one TX owner, one completion dispatcher calling `requestWait()` for IN and OUT; RX completion delivery is separate. |
| Android TX scheduling | Bounded control and telemetry queues exist in the USB Probe; STOP has a dedicated priority slot | STOP can preempt queued work, not an item already owned by the TX worker or a USB transfer already in flight. |
| Android HEARTBEAT / STOP / SET_MOTION producers | Producer and response-correlation paths exist in the USB Probe | They exercise host scheduling and transport. They do not make the running STM32 motion path executable. |
| STM32 USB/CZAR/IMU bench path | README and firmware baseline record a physical-board test on 2026-12-14 | This evidence validates the diagnostic USB/IMU/result path, not motor motion or physical stopping. |
| STM32 control dispatcher | Module and bench routing exist: heartbeat freshness, command freshness/replay protection, P0 STOP, P1 motion slot and lease/watchdog state; the firmware-owned controller is now bound to this dispatcher | Readiness remains false, so motion commands are rejected. The controller binding is not motor execution. |
| STM32 RobotMotionController | Portable state machine and platform-ops interface are instantiated in firmware and stepped from RobotFirmwareApp_Service() | Fail-closed only: zero controller config, uninitialized platform adapter, no ARM path, no verified fixed-rate service schedule. |
| PWM and L298N low-level drivers | STM32 PWM primitive, signed-duty L298N driver and adapter output sequencers exist | Driver is not initialized/attached/started by the runtime binding; no PWM output is enabled. Binding/configuring a timer is not permission to energize a motor. |
| Wheel pulse capture and speed estimate | TIM5 CH1/CH2 capture and atomic left/right snapshot with TIM2 sample timestamp; age-qualified estimator, per-wheel direction epoch and encoder-derived low-speed quiet qualifier are consumed by the vacuum adapter; host tests exist. | Single-channel optical inputs infer direction from applied H-bridge state; no-edge/stale is not physical STOP. Adapter callbacks are bound but adapter Init is withheld until production configuration is commissioned. |
| Differential kinematics and wheel PI | Adapter computes left/right targets, runs separate PI states on valid dual-wheel feedback, and applies signed duty through L298N sequencers | Startup acquisition, PI/geometry tuning and runtime integration remain incomplete; readiness/interlocks/stopped remain fail-closed. |
| Peripheral command manager | Generic command/replay/lease/interlock/readback manager exists; the bench routes PERIPHERAL_COMMAND and emits PERIPHERAL_STATUS | The default bench backend reports channels unavailable. No physical peripheral output is enabled by that backend. |
| INA226 | Hardware allocation is documented | No INA226 acquisition/driver path was found in the active STM32 firmware tree during this audit. |
| Event procedure engine | Not found as an integrated production state machine | Detector output is not an actuator procedure. Event execution is a later stage. |
| YOLO11 | Separate Android Camera2/AHardwareBuffer/NCNN/Vulkan test application exists | Its legacy STM32 packet builder is not connected to a transport. YOLO is not integrated into the canonical USB/CZAR control path. |

### 3.1 Actual data paths

Current diagnostic data path:

```text
Android SensorManager
  -> android_imu_probe
  -> USB Probe sample/batch handling
  -> Robot Motion payload V1 codec
  -> Android TX scheduler / single TX owner
  -> UsbRequest bulk OUT
  -> CZAR V1
  -> STM32 USB CDC RX ring / CZAR parser
  -> RobotMotionBench / payload codec / detector
  -> MOTION_RESULT
  -> CZAR V1 / USB CDC IN
  -> Android response decoder / diagnostics
```

The control request path is now connected through the controller boundary, but remains fail-closed:

```text
MOTION_COMMAND / DRIVE_PRESET
  -> CZAR V1 parser / RobotMotionBench
  -> RobotApplicationRouter
  -> RobotControlDispatcher (STOP slot / SET_MOTION slot, freshness, lease)
  -> firmware-owned RobotMotionController
  -> RobotMotionPlatformOps callbacks
  -> vacuum-platform adapter [BOUND, NOT INITIALIZED]
  -> encoder / estimator / differential targets / PI / L298N sequencers
     [SOURCE EXISTS; OUTPUT DRIVER NOT ATTACHED OR STARTED]
```

`RobotMotionController_Step()` is called from `RobotFirmwareApp_Service()` at the existing cooperative main-loop cadence. The controller config is zero, the adapter is not initialized, and the separate `RobotStm32VacuumPlatformAdapter_Service()` cycle in `robot_stm32_vacuum_traction_service.c` is not called by the firmware application. Dispatcher readiness is false. The runtime has no caller of `RobotMotionController_Arm()`; PC13 is only configured in CubeMX and is not sampled/debounced by application logic. Therefore no motion request can reach an active traction-output path. Do not change the readiness gate merely to make a command return ACCEPTED.


Peripheral path:

```text
PERIPHERAL_COMMAND
  -> RobotMotionBench
  -> RobotPeripheralController
  -> default bench callbacks: unavailable / UNKNOWN / rejected
```

A physical backend must replace the unavailable callbacks only after its mapping, polarity, feedback and interlocks are commissioned.

## 4. Hardware capability and mapping baseline

The current hardware contract describes the first test platform as a differential-drive vacuum-robot chassis. It is not the later mower platform. Do not reuse mower blade/ESC assumptions in this adapter.

### 4.1 Logical MOSFET channels

The hardware contract assigns the four-channel module as follows:

| Module channel | Logical function | Current software representation |
|---|---|---|
| CH1 | Main brush | Actuator ID 1 |
| CH2 | Both side-brush motors connected in parallel | One logical actuator, ID 2 |
| CH3 | Vacuum | Actuator ID 3 |
| CH4 | Not used for E-STOP | Actuator MOSFET module is powered directly from 4S1P; relay module is powered from Android-host USB VBUS +5 V and PC1 drives S directly |

There are three logical peripheral actuators, not four independently controllable motors. The side-brush pair has one command/state and switches together. Do not create left/right software controls for this physical CH2 arrangement.

### 4.2 Current CubeMX allocation (not proof of physical commissioning)

The firmware baseline records these current project allocations:

| MCU signal | Current project allocation |
|---|---|
| PA11 / PA12 | USB FS DM / DP |
| PB10 / PB11 | I2C2 SCL / SDA |
| PB12–PB15 | L298N traction direction GPIOs |
| PA8 / TIM1_CH1 | PWM |
| PA7 / TIM3_CH2 | PWM |
| PC6 / TIM8_CH1 | PWM |
| PA0 / TIM5_CH1 | Left single-channel wheel pulse input |
| PA1 / TIM5_CH2 | Right single-channel wheel pulse input |
| PC0 | Shared side-brush enable label |
| PC1 | `ESTOP_RELAY_EN` direct 3.3 V logic command to relay-module S input; onboard Q1 drives coil |
| PC2 | Main-brush enable label |
| TIM2 | 1 MHz application timebase |

These are generated-project allocations. They are not a substitute for checking the assembled connector wiring, electrical polarity, board topology, current/thermal limits and actual waveforms. The hardware contract still describes physical pin-map commissioning as outstanding. A prior proposal in `NOTATKA_STM32_HARDWARE.md` differs from the current `.ioc`; do not wire from that proposal.

### 4.3 Current monitor allocation

The accepted logical INA226 assignments are `0x41` (A1=GND, A0=VS) for main-brush current and `0x44` (A1=VS, A0=GND) for vacuum-motor current. Traction and side-brush current channels are not assigned. The R100 shunt range is documented as approximately ±0.8192 A at the INA226 shunt input; verify actual current and resistor dissipation before using any threshold.

INA226 is supervisory measurement, not a fast hardware short-circuit trip. Branch protection and physical isolation must not depend solely on the I2C measurement path.

## 5. Contract status and known reconciliation work

### 5.1 Transport and application contracts

- `protocol/CZAR_V1.md` is the canonical frozen transport envelope. Its payload remains opaque to CZAR.
- `protocol/ROBOT_MOTION_PAYLOAD_V1.md` is the separate application payload contract. Keep its Java and C codecs independent of transport.
- `protocol/ROBOT_CONTROL_LINK_V1.md` defines HEARTBEAT, MOTION_COMMAND/MOTION_STATUS, DRIVE_PRESET and PERIPHERAL_COMMAND/PERIPHERAL_STATUS. `protocol/PLATFORM_TELEMETRY_V1.md` separately defines the polled telemetry pair 0x15/0x16. Wire contracts are defined; runtime integration and telemetry codecs remain incomplete.
- VISION_EVENT (0x20) remains a proposal/reserved type; no complete body contract, codecs, golden vectors or active producer/consumer path exist. Do not transmit it.
- CZAR transport ACK confirms transport response receipt; it is not application command acceptance and is not physical stop completion.

### 5.2 Contract reconciliation status after the 2026-12-15 documentation pass

The following conflicts were reconciled in the current work branch:

| Area | Reconciliation |
|---|---|
| Application message registry | `ROBOT_MOTION_PAYLOAD_V1.md` now lists control messages defined by `ROBOT_CONTROL_LINK_V1.md` and telemetry messages defined by `PLATFORM_TELEMETRY_V1.md`. The common header and original IMU_BATCH/MOTION_RESULT bodies remain unchanged. |
| Telemetry | Added `PLATFORM_TELEMETRY_V1.md` with request 0x15 / response 0x16 and a 72-byte response body; added literal payload vectors. C/Java codecs and runtime routing remain outstanding. |
| Transport ownership | Control-link docs now describe the active UsbRequest implementation, one TX Owner and one completion dispatcher. The old bulkTransfer latency note is explicitly historical. |
| Android console | The manual-control UI is an additional tab in the existing USB Probe app, not a separate APK or a second USB writer. |
| ARM | No Android ARM command. First-stage re-arm is a deliberate local operator reset/re-arm action; physical control is allocated to the WeAct onboard USER KEY on PC13 (`LOCAL_ARM_BTN`, active HIGH, input with pull-down); firmware integration remains pending. Reset/re-arm never resumes motion automatically. |
| E-STOP | PC1 connects directly to the Songle relay module S input; the onboard Q1 drives the coil. Module + is fed from Android-host USB VBUS +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. The external-transistor-stage proposal is superseded. |
| Feedback terminology | The first platform uses single-channel optical pulse sensors, not quadrature/Hall feedback. Direction is inferred from H-bridge command. INA226 assignments cover main-brush and vacuum current only; no traction-current channel is assigned. |

Remaining documentation review items:

| File / area | Remaining work |
|---|---|
| `docs/architecture/NOTATKA_STM32_HARDWARE.md` | Historical proposal only; retain as evidence and ensure its superseded status remains unmistakable. |
| `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md` | Roadmap refreshed; continue keeping its snapshot metadata aligned with the current handoff and physical commissioning status. |
| `modules/robot_motion_payload/MODULE_CONTRACT.md` | Telemetry codec responsibility is documented; implementation and tests remain pending. |
| Protocol implementation | Add C/Java codecs and independent tests for 0x15/0x16 using the literal vectors. |
| Fault registry | `FAULT_FLAGS` remains an opaque aggregate mask; its bit meanings need one canonical registry before the Android UI assigns labels. |

### 5.3 Legacy/proposal sources

- `docs/architecture/NOTATKA_STM32_HARDWARE.md` is a supporting hardware note. The current CubeMX allocation and firmware pin map are authoritative in `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md`; resolve any discrepancy against the live `.ioc` and the current hardware contract.
- The old YOLO `STM32UartProtocol.kt` builds an AA55/CRC16 packet, but the inspected `sendToSTM32()` path does not write that packet to a USB/UART transport. Current callers pass `eStop=false`. This is not an active vision transport or emergency-stop path.
- The two YOLO project copies are nearly identical: 56 of 59 paths have identical blob hashes; only `MainActivity.kt`, `TelemetryServer.kt` and `dashboard.html` differ. Treat them as two maintained variants until their intended relationship is decided. Do not delete one by filename alone.

## 6. Safety boundaries that must remain explicit

1. A successful USB transfer or CZAR ACK is not proof that STM32 accepted or executed a motion command.
2. A MOTION_STATUS ACCEPTED result is not proof that wheels physically stopped.
3. The current dispatcher STOP slot is not a physical emergency stop because no active MotionController/platform adapter consumes it.
4. The current firmware app does not instantiate the L298N driver or start motor PWM for movement.
5. The current peripheral backend rejects all actuator channels as unavailable.
6. No INA226 acquisition/threshold path was found in the active firmware.
7. SUPERSEDED: MOSFET CH4 relay-coil switching. Current path is Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. The relay NO power contact disconnects the battery feed to MAINBOARD; STM32 logic remains powered from independent board VCC while USB CDC remains connected to Android. The physical NC E-STOP contact interrupts relay energization independently of MCU.
8. YOLO must not be treated as a safety dependency or as a source of physical STOP until a versioned vision message, freshness semantics, transport path and STM32-local action policy are specified and tested.
9. Do not enable outputs by setting dispatcher readiness true. Readiness must follow a commissioned adapter with valid, age-qualified feedback and interlocks.

## 7. Implementation order

Use the staged order already present in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`. This handoff clarifies the exit gates; it does not invent a replacement architecture.

### Stage 0 — Reconcile contracts and hardware capability

- Keep the contract registry synchronized: CZAR V1 transport; ROBOT MOTION V1 common header/core messages; ROBOT CONTROL LINK V1 control/peripheral messages; PLATFORM TELEMETRY V1 poll/response. Update the registry and golden vectors with every additive message.
- Keep historical proposals `SUPERSEDED`; do not copy old pin, transport or relay assumptions into active contracts.
- Freeze the actuator MOSFET channels: CH1 main brush, CH2 side-brush pair, CH3 vacuum. CH4 is not used for E-STOP; retain one logical side-brush actuator.
- Verify the assembled-board wiring and connector mapping against the schematic and the current `.ioc`.
- Record active polarity, logic levels, motor-driver/MOSFET topology, PWM capability and branch protection. Preserve USB, I2C2 and TIM2 allocations.
- Keep traction and peripheral outputs unavailable.

**Exit gate:** there is one reviewed mapping from logical channels to MCU pins/connectors, with unknown electrical values explicitly marked unresolved. No guessed polarity or current limit.

### Stage 1 — Complete the STM32F405 motion platform adapter

- Use the existing TIM5 pulse-capture module; add age/validity logic and a wheel-speed estimator from pulse count/period.
- Establish zero-speed/stale-signal semantics. No pulse edge must not automatically become valid zero speed.
- Calibrate counts/revolution and rolling circumference on the assembled wheels.
- Use the existing differential kinematics and integer PI primitives.
- Implement adapter feedback through `RobotMotionPlatformOps`.
- Bind the existing L298N driver only after its actual pin mapping and polarity are confirmed.
- Implement non-blocking coast/quiet/deadtime direction reversal and fault behavior.
- Keep the adapter HAL/pin-specific; do not put GPIO numbers or L298N details into the portable controller.

**Exit gate:** adapter host tests pass; hardware tests begin with motor power isolated, then one wheel lifted and current-limited; feedback age, direction inference, coast/brake and stop behavior are measured. No chassis operation yet.

### Stage 2 — Integrate RobotMotionController into firmware

- Instantiate the controller and adapter in static firmware-owned storage.
- Keep ARM out of the Android protocol. The local input is PC13 `LOCAL_ARM_BTN` on the WeAct onboard USER KEY. The `.ioc` assignment exists; firmware debounce, edge qualification and ARM invocation remain pending. Current `RobotMotionController_Arm()` rejects `FAULT` and no fault-clear API exists, so fault acknowledgement/recovery must be designed separately. A reset/re-arm must not resume motion automatically.
- Call `RobotMotionController_Step()` from the measured deterministic service schedule.
- Connect dispatcher readiness/status to controller/adapter validity, not a hardcoded success flag.
- Exercise command freshness, replay rejection, lease expiry, heartbeat timeout, STOP priority, disarm and fault latch.
- Keep outputs disabled on invalid/stale feedback or failed interlocks.

**Exit gate:** command-to-controller-to-adapter path is measured with wheels lifted; STOP/watchdog produces a locally measured stop; no implicit arming or restart.

### Stage 3 — Commission peripheral hardware and current supervision

- Implement hardware callbacks for Main brush (CH1), Side-brush Pair (CH2) and Vacuum (CH3). CH4 has no E-STOP role.
- Keep the side-brush pair as one logical actuator; CH4 is not allocated to E-STOP.
- Implement truthful availability, interlock, set and readback behavior.
- Add INA226 `0x41` main-brush and `0x44` vacuum acquisition with sample validity/age, calibration, filtering and channel-specific overload policy.
- Do not claim traction or side-brush current feedback without hardware and a data path; vacuum current is assigned to INA226 `0x44`.
- Treat INA226 as supervisory sensing, not the independent fast protection path.

**Exit gate:** each logical channel has verified OFF/ON/PWM behavior as applicable, truthful readback, local lease/interlock handling, measured current range and independent branch protection.

### Stage 4 — Build the Android operator console and close telemetry runtime

- Add motion control as a separate tab in the existing USB Probe app. Reuse its USB session, service, scheduler, TX Owner and response dispatcher; do not create a second writer or USB connection. Keep Motion Probe and YOLO apps separate.
- Reuse the canonical CZAR V1 transport owner and transport-independent codecs.
- Add/finish Android producers and UI for DRIVE_PRESET and PERIPHERAL_COMMAND using the reconciled contracts/codecs; route all traffic through the existing scheduler and single TX Owner.
- Implement C/Java codecs and tests for PLATFORM_TELEMETRY_REQUEST (0x15) and PLATFORM_TELEMETRY (0x16) against the literal vectors.
- Implement a coherent STM32 telemetry snapshot producer and the correlated P2 poll/response path. Polling must never delay P0 STOP or P1 control/heartbeat.
- Display transport completion, application acceptance and physical execution as separate states.
- Display the fields defined by PLATFORM_TELEMETRY V1 with validity and age. Show INA226 current/peripheral state as unavailable until their own telemetry fields and acquisition paths exist. Map controller-owned FAULT_FLAGS bits using `protocol/ROBOT_FAULT_FLAGS_V1.md`; show platform-adapter bits as raw values until the active adapter contract allocates them.
- Keep one TX owner and the existing completion ownership rules.

**Exit gate:** manual control, STOP priority, telemetry correlation/freshness, lease expiry and reconnect pass on a constrained test setup; no value is shown as valid without source feedback.

### Stage 5 — Implement STM32-local event procedures

- Define a complete event/action table from agreed project requirements and existing tests.
- Separate sensor candidate, confirmation, classification, latch/rearm and action execution.
- Correlate IMU with active motion, encoder/current feedback and platform interlocks.
- Use bounded non-blocking procedure phases, explicit preemption, timeout, cancellation and safe terminal state.
- A procedure may not bypass interlocks, restart after a fault, or resurrect an expired command lease.
- Keep all final decisions and execution local to STM32.

**Exit gate:** deterministic host replay plus injected STOP/fault/communication loss tests; then controlled hardware validation with observable phase and feedback records.

### Stage 6 — Integrate YOLO/vision observations

- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.



- Keep the current YOLO detector independent while manual platform control is commissioned.
- Define VISION_EVENT completely: class/track, confidence, coordinate frame, capture timestamp, observation age, sequence/loss policy and stale-data rejection.
- Implement the same contract in the Android producer and STM32 consumer, with golden vectors and tests.
- Route vision through the existing priority scheduler and one TX owner. Vision must never starve STOP/HEARTBEAT.
- Vision observations are not direct actuator commands. STM32 owns the final state, interlocks and action.

**Exit gate:** measured vision freshness and bounded latency under full IMU/control load; local safe behavior when the camera, YOLO process or Android link disappears.

## 8. Required verification inventory

Before declaring a stage complete, link:
- exact commit SHA;
- exact build/test command and result;
- test target (host, Android emulator/device, STM32 target);
- physical hardware revision and wiring/configuration used;
- raw logs/CSV or measurement reference;
- known limitations and remaining commissioning values.

At the earlier repository audit, no status checks or workflow runs were returned and the work branch was not included in the observed push filters. CI status and branch filters were not re-queried during this documentation-only contract reconciliation pass. Do not claim current CI is green from the existence of workflow files; recheck before treating CI as a gate.

## 9. Repository cleanup policy

- The 51 tracked STM32 `.bak` snapshots were removed in the audit branch after the explicit cleanup decision. Their removal is recorded in the branch diff; do not restore them as active source files.
- Do not deduplicate all identical blobs mechanically. Some are intentional Gradle wrappers, mirrored protocol notes or model assets.
- Keep the two YOLO project variants separate until the three changed files and their intended purpose are reviewed.
- Treat `android/debug.keystore` as a debug artifact only; never use it as a production signing identity.
- Do not change generated CubeMX files, the `.ioc`, timer allocation or pin mapping without a dedicated hardware review and a separate commit.

## 10. Handoff procedure for any LLM/code session

At the start of every session:

1. Read this file and the root README.
2. Read the canonical contract(s) for the module being changed and their golden vectors.
3. Read the relevant module/hardware contract and the current implementation file(s).
4. Check the current branch, HEAD, worktree/working changes, and relevant CI/test status.
5. Confirm that the proposed change is not already implemented under another module or branch.
6. State the target behavior, exact files to change, dependency boundary and acceptance tests before editing.

Before ending or handing off a session, update this file with:
- current commit SHA and branch;
- files actually changed;
- commands actually run and their results;
- tests not run;
- decisions made (with source);
- open questions and next exact task.

Do not write a planned change as completed. Do not leave an agreed decision in a “proposal” paragraph. Move resolved proposals to the canonical contract/decision record, then remove or mark the old proposal as superseded.

---

**Audit limitation:** this is a repository/source audit of the stated commit and selected architecture, protocol, hardware and integration files. It is not a fresh local build, a physical hardware test, a complete line-by-line audit of every source file, or approval to energize hardware.


## 11. Hardware-map update and E-STOP relay

The 2026-12-15 hardware allocation is the accepted production logical pin/channel map for the current test platform. PC1 is allocated as `ESTOP_RELAY_EN`. Current firmware uses PC1 as the relay permit output. The `.ioc` now additionally assigns PC13 as `LOCAL_ARM_BTN`, using the WeAct onboard USER KEY. The pin is configured as an input with pull-down; the application does not yet sample/debounce it or connect it to `RobotMotionController_Arm()`. No runtime path currently uses the button to request relay energization.

Physical E-STOP architecture: a normally-closed E-STOP contact must interrupt the relay coil circuit independently of the MCU. Relay de-energized is the default power-off state. A normally-open power contact interrupts the battery feed to MAINBOARD. STM32 board logic remains powered from independent board VCC; USB CDC remains connected to Android as the data path. The contact topology, DC rating, motor inrush/stall capability, coil driver, flyback suppression, external PC1 pull-down and actual N-MOSFET output topology must be reviewed before connecting power. PC1 is a permit request, not physical contact feedback and not a certified safety function.

### INA226 address records

The hardware contract records two address strap configurations on I2C2 PB10/PB11:
- A1=GND, A0=VS (A0 jumper): 7-bit address `0x41`.
- A1=VS, A0=GND (A1 jumper): 7-bit address `0x44`.

Accepted logical assignment is INA226 `0x41` (A1=GND, A0=VS) = main-brush current and INA226 `0x44` (A1=VS, A0=GND) = vacuum-motor current. Physical module straps and I2C scan must still be checked before firmware address constants are committed.

## 12. Local autonomy and command/event responsibility

Android is a supervisor/operator and sensor/vision producer, not a motor-level controller. It sends bounded, versioned requests and timestamped observations. It does not write GPIO, PWM, direction pins or relay outputs directly.

STM32 owns command validation, session/sequence/replay checks and lease expiry; the local command-to-action table and state transitions; deterministic motion control, encoder feedback and local current supervision; local E-STOP/relay permission, watchdog and fault latch; event confirmation, procedure execution, preemption and safe terminal state; and safe behavior when USB/Android disappears.

The intended pipeline is:

```text
Android sensors / YOLO / operator
  -> timestamp + sequence + validity
  -> bounded priority scheduler
  -> one USB TX owner / UsbRequest completion dispatcher
  -> USB CDC / CZAR V1 framing, CRC and transaction ACK
  -> STM32 parser + bounded ingress
  -> ROBOT CONTROL LINK V1 validation / session / sequence / lease
  -> local command/event table
  -> deterministic STM32 state machine
  -> motion controller / platform adapter / peripheral controller
  -> local GPIO/PWM/relay/driver actions
  -> feedback, status and timestamped telemetry
```

CZAR ACK means transport transaction receipt only. Application ACCEPTED means the local dispatcher accepted a request only. Neither proves physical motion or physical stop. Physical STOP completion must be based on local outputs and measured wheel state.

When Android link is lost, STM32 does not wait for Android to decide what to do: command leases expire locally, traction command is invalidated, outputs transition to the locally defined safe state, peripheral leases expire, and the fault/stop state remains latched until the explicit local recovery/ARM procedure succeeds. No automatic re-arm or continuation from a stale command is allowed.

The detailed policy table, service priority model and implementation stages are maintained in `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`.


## 13. Accepted production hardware decisions (2026-12-15)

| Item | Accepted allocation / behavior |
|---|---|
| PC0 -> MOSFET CH2 | Both side-brush motors in parallel, one logical actuator |
| PC1 `ESTOP_RELAY_EN` -> relay-module S | Direct 3.3 V logic input; onboard Q1 drives coil |
| PC2 -> MOSFET CH1 | Main brush |
| PC6 / TIM8_CH1 -> MOSFET CH3 | Vacuum PWM |
| INA226 `0x41` (A1=GND, A0=VS) | Main-brush current |
| INA226 `0x44` (A1=VS, A0=GND) | Vacuum-motor current |
| Relay power contact | NO contact in series with battery feed to MAINBOARD |
| STM32 power | Independent board VCC from the robot-pack logic regulator; USB-C connector VBUS is isolated; USB CDC remains connected to Android for data |
| Relay-module supply | Android-host USB VBUS +5 V through the physical NC E-STOP contact |
| Physical E-STOP | NC contact in series with relay-coil supply, independent of MCU |

SUPERSEDED inventory assumption: the earlier unidentified Omron relay was replaced by the photographed Songle SRD-05VDC-SL-C relay module. Its printed DC ratings and inductive-load suitability require separate verification.

The relay path is Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. This host-side +5 V powers the relay module only. The STM32 logic rail is the separate board VCC input described in the 2026-12-17 USB-C correction. The `.ioc` assigns PC13 as the local ARM input, but active firmware still lacks button sampling/debounce and the ARM source integration, complete FB/interlock predicate, runtime relay-permit integration, STOP/fault/watchdog wiring and post-relay INA226 VBUS acquisition. No physical E-STOP test is claimed by this historical documentation update.

Android supplies bounded requests and timestamped observations only. STM32 makes all decisions to accept/reject actuator commands using local feedback, interlocks, freshness/lease and fault state. Android cannot directly command GPIO/PWM/MOSFET outputs or decide the final actuator permission. The physical NC E-STOP loop remains independent of Android and firmware.


## 14. Contract reconciliation update (2026-12-15)

The following documents were updated on this branch to carry the accepted hardware and ownership decisions consistently: `README.md`, `docs/PROJECT_STATE_AND_HANDOFF.md`, `docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md`, `docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md`, `docs/architecture/NOTATKA_STM32_HARDWARE.md`, `docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md`, `docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md`, `docs/STM32_DRIVE_PRESET_AND_EVENT_POLICY.md`, `docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md` and `protocol/ROBOT_CONTROL_LINK_V1.md`.

The selected production logical GPIO allocation is accepted: PA0/TIM5_CH1 left encoder; PA1/TIM5_CH2 right encoder; PA8/TIM1_CH1 L298N ENA; PA7/TIM3_CH2 L298N ENB; PB12-PB15 L298N IN1-IN4; PC0 MOSFET CH2 side-brush pair; PC1 ESTOP_RELAY_EN directly to relay-module S; onboard Q1 drives the coil; PC2 MOSFET CH1 main brush; PC6/TIM8_CH1 MOSFET CH3 vacuum; PB10/PB11 I2C2; PA11/PA12 USB FS; TIM2 1 MHz 32-bit timebase.

Accepted INA226 assignment is `0x41` (A1=GND, A0=VS) main brush and `0x44` (A1=VS, A0=GND) vacuum. These logical assignments are accepted; physical strap confirmation and I2C scan remain commissioning checks.

SUPERSEDED: E-STOP topology is no longer PC1 -> MOSFET CH4 -> bare relay coil. Current prototype path is Android-host USB VBUS +5 V through physical NC E-STOP to module +, module - to common GND, and PC1 directly to S. The onboard Q1 drives the relay coil. The relay NO contact remains in series with the battery feed to MAINBOARD; STM32 board logic remains powered from independent board VCC; USB CDC remains connected as the data path; physical NC E-STOP interrupts relay energization independently.

Android only sends bounded requests and timestamped observations. STM32 owns command acceptance/rejection and execution decisions based on local FB, interlocks, ARM state, leases, watchdogs and fault state. No Android-originated command can directly energize a GPIO/PWM/MOSFET output or bypass STM32-local validation.

Verification performed for this update: GitHub branch comparison and source-file readback for the ten documents listed above. No local build, host tests, firmware flash, I2C scan, relay test or physical commissioning was performed.
## 15. Accepted sensing and perception decisions (2026-12-15)

### INA226 post-relay MAINBOARD voltage observation

The intended topology is:

- INA226 #1 (0x41) and INA226 #2 (0x44) retain their accepted logical current-monitor assignments: main brush and vacuum respectively.
- Both INA226 VBUS inputs are intended to observe the common MAINBOARD supply rail downstream of the relay's normally-open power contact.
- Both INA226 VCC supplies and their I2C logic remain on the always-on STM32 board VCC supply (independent of USB-C connector VBUS), independent of the switched MAINBOARD battery rail.
- This adds post-relay bus-voltage feedback. It does not provide mechanical auxiliary-contact feedback and cannot, by itself, prove that relay contacts physically opened. A persistent downstream voltage with relay permission OFF is an isolation anomaly, subject to validated discharge time, thresholds, backfeed analysis and sensor validity.
- The VBUS wiring, common-node topology, VCC supply domain, capacitor discharge and possible alternate/backfeed paths have not yet been physically verified. No thresholds, delays or fault timing are frozen.

### Relay module identification

A photographed single-channel relay module carries a Songle SRD-05VDC-SL-C relay. Its case markings include 10 A at 30 VDC and 10 A at 28 VDC, in addition to 10 A AC ratings. This supersedes the earlier assumption that the only available relay was an unidentified Omron part. The complete board is a relay-driver module, not a bare relay: the 3-pin control header, trigger polarity, supply requirements and terminal order must be verified from board markings/continuity before wiring. The selected prototype topology is Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly. MOSFET CH4 is not used. The module's onboard Q1 (J3Y) is the NPN coil driver, R1 marking 151 is 150 ohm, LED1 is in the input/base path and D1 is the flyback diode. The module interface decision is closed; bench commissioning remains. The printed DC rating is not sufficient by itself to approve motor-load interruption; verify inductive-load rating, actual battery voltage, inrush/stall current, suppression and module thermal limits.

### Lift, impact and vision anomaly policy

- Lift/tip detection is a latched safety event, especially for the mower/blade platform. An accelerometer can detect a transient change in specific force/orientation; it does not measure static height. A lift candidate must be confirmed from a time window and then latched until explicit local re-arm. Blade and drive actions remain platform-specific and must be specified in the mower adapter contract.
- Strong impact is a separate event class. Preserve signed XYZ acceleration and gyro observations over a window; do not infer physical impact direction from a single signed accelerometer sample before mounting/sign validation.
- A vision-derived anomaly is not confirmed from one YOLO frame. The agreed policy is temporal persistence across multiple frames. If the visual tracking reference is lost, acquire a new reference and require consistent observations against it before confirming the anomaly. The exact N-of-M/consecutive-frame rule, time window, confidence threshold and reacquisition criteria are not yet selected.
- YOLO object detection and visual odometry are separate functions. YOLO class/box detections alone do not measure robot displacement or yaw. Visual odometry requires a distinct tracking/motion-estimation stage.
- Visual odometry is deliberately deferred until the Exynos 9810 PCB and camera have their final physical mounting and angle. The current priority is the base hardware, safe actuation and local feedback.
- When implemented, compare age-qualified visual motion against timestamped Android command history and, where available, wheel odometry and IMU gyro. Preserve source timestamps/clock domains and sequence/reference identity. A disagreement is a supervisory anomaly input; STM32 retains final stop/latch authority. Stale frames or a lost reference cannot independently confirm a motion anomaly.

### Current implementation boundary

These are accepted design decisions and hardware observations, not implemented firmware behavior. No INA226 VBUS acquisition path, lift/impact event state machine, visual odometry pipeline or multi-frame vision confirmation is claimed as integrated or commissioned. The photographed relay board has not been electrically characterized or approved for battery isolation.
## 16. Documentation reconciliation: relay module, INA226 VBUS and staged vision (2026-12-15)

### Decisions recorded

- Use the complete photographed single-channel Songle SRD-05VDC-SL-C relay module as the selected relay hardware; do not extract the relay from the Omron assembly. The board's input pinout, active level, supply and contact terminal mapping still require electrical verification.
- Both INA226 VBUS inputs are intended to monitor the common MAINBOARD rail downstream of the relay contact. Both INA226 VCC/I2C supplies remain on the always-on STM32 board VCC supply (independent of USB-C connector VBUS). This is post-relay bus-voltage feedback, not mechanical relay-contact feedback.
- Lift/tip is a latched event requiring explicit local re-arm. Strong impact remains a separate event and requires a signed XYZ/gyro time window and physical sign validation.
- Vision-derived anomalies require persistence across multiple frames. After loss of visual reference, reacquire a reference and require consistent observations before confirmation. Numeric frame counts, thresholds and time windows remain open.
- YOLO object detection is distinct from visual odometry. Visual odometry is deferred until the Exynos 9810 PCB/camera have final mounting geometry; base hardware and local feedback take priority. STM32 remains the final stop/latch authority.

### Files changed in this documentation batch

- README.md
- docs/PROJECT_STATE_AND_HANDOFF.md
- docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md
- docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md
- docs/architecture/ROBOT_CONTROL_LINK_AND_SAFETY.md
- docs/architecture/ROBOT_TEST_CONSOLE_AND_EVENT_CONTRACT.md
- docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md

No firmware source, CubeMX configuration, protocol bytes, codec, golden vector or GPIO allocation was changed. Historical Omron/bare-coil descriptions are superseded for the selected relay inventory; do not use them as wiring instructions for the relay module.

### Verification and limitations

- Confirmed the work branch exists and is 25 commits ahead / 0 behind the audited base before this documentation batch. The base commit was 220f81891b91f88252796066bb76efab9877acd5.
- Re-read the current README, handoff, hardware, local autonomy, control-link, console/event and STM32 baseline documents before editing.
- Re-read the updated files after each documentation batch. The latest correction replaces the earlier external-transistor-stage proposal with direct PC1-to-S wiring based on the supplied module schematic and close-up board marking.
- No local build, host tests, Android build, firmware flash, I2C scan, relay electrical test, VBUS continuity test or physical commissioning was performed.
- SUPERSEDED wiring question: PC1-direct-to-IN versus CH4 relay path. The accepted prototype wiring is Android-host USB VBUS +5 V -> physical NC E-STOP -> relay-module +; common GND -> module -; PC1 -> module S directly; CH4 is not used. No external transistor is required; the module has onboard NPN Q1 (J3Y), R1=150 ohm, LED1 and flyback diode D1.

The commit at the end of the preceding documentation batch was b0c55e1c9494155276515b575810669990490c35; this handoff update is a subsequent documentation commit on the same work branch.
## 17. Corrected E-STOP relay-control topology (2026-12-15)

The user confirmed the actuator MOSFET module is powered directly from the 4S1P pack. Consequently its CH4 cannot serve as an independent relay-control supply and is removed from the E-STOP path.

Accepted block-level topology:

1. 4S1P powers the actuator MOSFET module and actuator power domain.
2. Android-host USB VBUS +5 V supplies the relay-control domain independently of the 4S1P-powered actuator module.
3. STM32 PC1 (ESTOP_RELAY_EN, 3.3 V) connects directly to the relay module S input.
4. The relay module's onboard NPN Q1 (J3Y) drives the coil; R1 marking 151 is 150 ohm in the LED/base path and D1 is the flyback diode.
5. A physical NC E-STOP contact interrupts relay energization independently of firmware.
6. The relay NO power contact disconnects the battery feed to MAINBOARD. STM32 board logic remains powered from independent board VCC; USB CDC remains connected as the data path and can continue observing post-relay INA226 VBUS.

This supersedes the previous PC1 -> MOSFET CH4 -> bare Omron coil path and all descriptions assigning CH4 to E-STOP. PC1 remains named ESTOP_RELAY_EN; the firmware default-LOW behavior remains appropriate at the logical level. No firmware, GPIO allocation or CubeMX file was changed in this documentation update.

SUPERSEDED checklist: the external-transistor-stage questions are closed by the module schematic and direct S-input wiring recorded in §18. Remaining prototype commissioning checks are listed in §18; no external transistor is part of the selected wiring.

Documentation files updated for this correction: README.md, docs/architecture/STM32_LOCAL_AUTONOMY_AND_ESTOP.md, docs/architecture/ROBOT_TEST_PLATFORM_HARDWARE.md, and docs/STM32F405_FIRMWARE_BASELINE_AND_GPIO_MAP.md. No build or physical test was performed.

## 18. Final relay-module interface decision for the prototype (2026-12-15)

The relay module wiring decision is closed for the prototype. The supplied schematic and close-up board markings establish the onboard driver; no external transistor stage is added.

- Module +: Android-host USB VBUS +5 V, with the physical NC E-STOP contact in series with this supply feed.
- Module -: common logic GND shared with STM32.
- Module S: direct connection to STM32 PC1 ESTOP_RELAY_EN (3.3 V logic).
- Onboard Q1 marked J3Y: NPN low-side relay-coil driver.
- R1 marked 151: 150 ohm, in the input LED/base path.
- LED1: input indicator; D1: coil flyback diode.
- Relay NO contact: series interruption of the 4S1P battery feed to MAINBOARD.
- MOSFET actuator module CH4: not used for E-STOP.
- INA226 VBUS: intended post-relay MAINBOARD bus observation; INA226 VCC/I2C remain on the always-on STM32 board VCC supply (independent of USB-C connector VBUS).

This supersedes the earlier external-transistor-stage proposal. The prototype interface design is closed; only bench commissioning remains: verify the board's + / - / S and COM/NO/NC markings by inspection/continuity, test S activation from 3.3 V, test physical NC interruption, verify post-relay VBUS decay/backfeed behavior, and confirm the relay's DC/inductive-load capability for the actual MAINBOARD current. No electrical or load test is claimed by this documentation change.


## 19. Contract reconciliation and user decisions (2026-12-15)

The user approved the following implementation decisions:

1. Extend the existing Android USB Probe with a separate motion-control tab. Do not put motion controls on the existing diagnostic screen and do not create a second USB transport owner.
2. First-stage ARM/re-arm is local and manual. There is no Android ARM message. The local physical control is the onboard WeAct USER KEY on PC13 (`LOCAL_ARM_BTN`); firmware debounce and ARM integration remain pending. Reset, reconnect, HEARTBEAT and event-latch clear must not automatically resume movement.
3. Add detailed traction telemetry as an additive application message family. Because the current CZAR adapter is stop-and-wait, telemetry is polled: PLATFORM_TELEMETRY_REQUEST (0x15, Android -> STM32) and PLATFORM_TELEMETRY (0x16, STM32 -> Android). P2 polling shares the existing TX Owner. The 72-byte telemetry body reports command/state, requested and estimated velocities, pulse counts, wheel velocities, feedback ages, validity, interlocks and aggregate fault flags.
4. Keep the existing CZAR V1 frame and core IMU_BATCH/MOTION_RESULT bytes unchanged. The shared registry now includes control/peripheral types 0x03 and 0x10–0x14, polled telemetry 0x15/0x16, configuration 0x30/0x31 and result V2 0x32/0x33. VISION_EVENT 0x20 remains a proposal. See `protocol/README.md` for the canonical index.
5. The shared FAULT_FLAGS bit registry is defined in `protocol/ROBOT_FAULT_FLAGS_V1.md`; controller-owned bits are mapped and platform-specific lower 24 bits remain reserved for the future adapter.
6. The selected E-STOP prototype wiring is direct PC1 -> relay-module S; the module's onboard Q1 drives the coil. Module + is fed from Android-host USB VBUS +5 V through the physical NC E-STOP, module - is common GND, and MOSFET CH4 is unused. No external transistor stage is required.
7. The current wheel sensors are single-channel optical pulse sensors. Direction is inferred from the applied H-bridge direction; it is not measured quadrature direction.

This pass changed documentation/contracts only. No C/Java codec, firmware runtime, Android UI, CubeMX file, GPIO allocation or hardware wiring was changed. No local build, host test, Android build, firmware flash or physical commissioning was performed. The new telemetry wire contract and vectors are defined but not yet implemented.

## 20. CubeMX PC13 regeneration and firmware build (2026-12-15)

The user regenerated the STM32F405 CubeMX project after assigning the onboard WeAct USER KEY to PC13 and pushed the generated files to the work branch.

- Repository branch: `work/repository-contract-audit-2026-12-15`
- Commit: `ebfd3a835e5759f29d6991c4b096624883ff6346` (`CubeMX_build_PC13`)
- The commit updates `Core/Inc/main.h`, `Core/Src/gpio.c`, the CubeMX `.ioc`, and the CubeMX configuration report/text export.
- Generated symbol: `LOCAL_ARM_BTN_Pin = GPIO_PIN_13`, `LOCAL_ARM_BTN_GPIO_Port = GPIOC`.
- Generated GPIO configuration: PC13 input, internal pull-down, no EXTI.
- The output initialization still writes PC0/PC1/PC2 and PB12–PB15 LOW before configuring them as push-pull outputs.
- The repository comparison against `feature/stm32-test-platform-adapter-v1` is 138 commits ahead / 0 behind.

User-reported STM32CubeIDE build result:
- Target: `STM32F405_USB_CDC.elf`
- Result: 0 errors, 1 warning.
- `.text`: 88,480 B; `.data`: 336 B; `.bss`: 37,968 B; total: 126,784 B.
- Sole warning: `robot_peripheral_controller.c:71: fill_status defined but not used (-Wunused-function)`.

Source audit confirms `fill_status()` is a file-local static helper with no call sites in the current `robot_peripheral_controller.c`. It is dead code and does not prevent linking. Track its removal or intentional reuse as a small warning-cleanup task; do not suppress the compiler warning globally.

Evidence boundary: the build result and size figures are user-reported from STM32CubeIDE. The repository state, generated PC13 configuration and unused helper were independently read back from GitHub. No independent local cross-build, flash, or physical PC13 button test was performed.

PC13 is now allocated and generated, but local ARM behavior is still not implemented: no debounce, startup released-state qualification, fresh-edge handling or call into `RobotMotionController_Arm()` exists yet. The ARM input is not an E-STOP and must not clear arbitrary controller faults.

Next implementation stage remains the concrete STM32F405 vacuum-platform adapter (Stage 1 in `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`). Before enabling any controller readiness or ARM path, close the adapter feedback contract: age-qualified wheel-speed estimates, stale/no-pulse semantics, differential kinematics, PI integration, L298N output sequencing and coherent platform feedback. The local PC13 ARM path belongs in the subsequent controller-integration stage and must remain a permission input, not a direct actuator/relay output.

## 21. Stage 1 slice: HAL-independent wheel-speed estimator (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_speed_estimator.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c`

The estimator consumes a HAL-independent projection of one wheel's encoder snapshot. It uses
the existing `RobotWheelEncoderMath_ComputeSpeedMmS()` primitive with one pulse per measured
period, then applies age qualification using TIM2's 1 MHz timestamp domain.

Statuses:
- `NO_EDGE`: no edge since capture initialization.
- `NO_PERIOD`: first edge received, no complete pulse interval yet.
- `VALID`: fresh edge, nonzero period and known inferred direction.
- `DIRECTION_UNKNOWN`: pulse magnitude available, but direction was passed as zero.
- `STALE`: edge age exceeded the caller-supplied threshold; speed outputs are zero.
- `INVALID`: capture inactive or no usable estimate.

The estimator never reports physical STOP. No-edge/stale feedback must remain invalid for
closed-loop control and stop-completion proof. Direction is not measured by the single-channel
optical sensor; the future adapter must pass a sign only when the applied H-bridge direction is
known to have remained stable throughout the measured pulse interval. During coast/reversal or
an uncertain direction epoch, pass zero.

Configuration requires caller-supplied counts/revolution, wheel circumference in micrometres,
and maximum edge age. The 720 counts/revolution / 191640 um scale remains nominal hardware-note
data; the 100000 us value in the host fixture is test-only. No production speed scale, freshness
timeout, minimum pulse rate or stop threshold has been commissioned.

### Verification

Host test command is recorded in `tests/README.md`. The estimator source and test were compiled
with `cc -std=c99 -Wall -Wextra -Werror -pedantic`; the recorded run output was:

```
ROBOT WHEEL SPEED ESTIMATOR tests: PASS
```

The test covers no-edge startup, first edge/no period, forward/reverse inferred sign, active
pulse with unknown direction, stale rejection, age boundary across TIM2 uint32 wrap, invalid
configuration/arguments and inactive capture. The STM32 GitHub Actions workflow now includes
this host-test compile/run step before the firmware cross-build; no Actions run for this branch
has been observed yet.

The CubeIDE project has recursive `Core` source entries and the repository build script discovers
all `.c` files under `Core/Src`, so the new source is in the existing source-tree inclusion
pattern. No CubeIDE rebuild of this new commit, ARM cross-build, firmware flash or physical
encoder test has yet been performed.

### Remaining Stage 1 work

1. Build per-wheel estimator inputs from the atomic TIM5 snapshot.
2. Define how the adapter proves direction stability across each pulse interval, especially
   during coast and reversal.
3. Select measured/commissioned geometry and freshness parameters; keep nominal values separate.
4. Implement differential target generation, PI state, bounded control cadence and L298N output
   sequencing with non-blocking coast/quiet/deadtime handling.
5. Produce coherent feedback validity, interlocks, faults and measured stopped-state semantics.

Historical checkpoint at this 2026-12-15 encoder-estimator slice: adapter/controller runtime
binding had not yet been added. This status was superseded by later adapter source integration
and the 2026-12-16 firmware Motion Controller runtime binding. Current state: controller
initialized and stepped cooperatively; adapter Init withheld; PWM/L298N outputs not started.



## 22. Stage 1 slice: H-bridge direction epoch tracker (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_direction_tracker.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_direction_tracker.c`

The helper records the timestamp of each change in adapter-confirmed applied direction
(-1, coast/unknown 0, +1). It supplies a nonzero inferred sign only when the latest transition
is strictly earlier than the complete pulse interval represented by the ending TIM2 edge
timestamp and TIM5 pulse-period duration. A transition within the interval, after the ending
edge, or an interval above INT32_MAX returns unknown direction. Unsigned subtraction handles
TIM2 wrap; the comparison is conservative when uint32 ordering is ambiguous.

### Existing source contract confirmed

- `RobotWheelEncoder_GetSnapshot()` masks interrupts around the complete left+right
  snapshot and now captures `snapshot_timestamp_us` from TIM2 inside that same critical section.
  The adapter uses this timestamp for age qualification, avoiding a pre-snapshot caller timestamp
  racing with a new capture ISR.
- `RobotWheelSpeedEstimator_Estimate()` remains HAL-independent and receives each wheel's
  projected fields separately.
- `RobotDifferentialDrive_UpdateWheelPI()` is the existing PI primitive; there is no separate
  `robot_wheel_speed_pi.c/.h` module.
- `RobotL298nDrive_SetWheel()` rejects a direct nonzero sign reversal, zeros PWM, and returns
  `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`. The adapter must explicitly represent coast,
  perform its non-blocking quiet/deadtime sequence, then apply the new direction.
- `RobotMotionPlatformFeedback.stopped` is contractually a physically validated stop threshold,
  not a zero setpoint or zero PWM indication.

### Verification and boundary

The helper has a host test for startup unknown state, forward/reverse direction, transition
inside the pulse interval, transition after the ending edge, coast, uint32 timestamp wrap,
invalid direction and ambiguous pulse duration. The STM32 workflow now includes this test and
adds the active work branch to its push filters; the earlier workflow branch list did not include
this work branch, so push-triggered CI would not have run there.

Historical checkpoint for the initial H-bridge direction-tracker helper: it had not yet been
consumed by the adapter. Later adapter changes integrated direction tracking, PI and L298N
sequencing into the source-level service. The adapter is still not initialized in firmware and
no physical target commissioning is claimed.

### Remaining Stage 1 work

1. Project the atomic left/right encoder snapshot into separate estimator inputs and run the
   direction tracker for each wheel.
2. Implement target generation, PI gating on valid feedback, and a startup strategy that does
   not silently reinterpret invalid encoder feedback as measured zero speed.
3. Implement independent per-wheel non-blocking coast/quiet/deadtime/reversal states.
4. Define commissioning-only geometry, control cadence, freshness, quiet/stop thresholds and
   PI/startup parameters; leave adapter readiness false while required values are absent.
5. Produce one coherent feedback snapshot with validity, interlocks, faults and a defensible
   stopped-state threshold before integrating `RobotMotionController`.


## 23. Stage 1 slice: vacuum-platform encoder feedback adapter (2026-12-15)

Implementation refinement: `RobotWheelEncoderSnapshot` now carries a TIM2 sample timestamp read
inside the same interrupt-masked critical section as both wheel channels. The adapter no longer
accepts a caller-supplied `now_us` that could predate an encoder ISR occurring during snapshot
acquisition. Host fixtures set this snapshot timestamp explicitly.


### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_stm32_vacuum_platform_adapter.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_stm32_vacuum_platform_adapter.c`
- `docs/STM32_INTEGRATIONS/test_robot_stm32_vacuum_platform_adapter.c`
- `tests/stm32_host_stubs/stm32f4xx_hal.h`

The adapter binds an already initialized `RobotWheelEncoder` capture owner and requires
caller-supplied estimator configuration for both wheels. Each update obtains exactly one
`RobotWheelEncoder_GetSnapshot()` result, projects the left and right channels independently,
uses the matching direction tracker, and invokes the existing age-qualified estimator.

The published feedback contains both wheel estimates, the sample timestamp, a per-wheel
validity mask, `snapshot_valid` and aggregate `feedback_valid`. The latter is true only when
both wheel estimates are `VALID`. A successful snapshot read is not conflated with valid wheel
feedback. A failed snapshot read clears the published snapshot so an old valid pair cannot be
reused as current data.

### Host verification

The adapter host test uses a mock implementation of the encoder snapshot provider and a minimal
HAL type stub. It covers separate left/right projections and signs, independent invalidation
when only one wheel crosses a direction epoch, stale/no-edge states, and snapshot-read failure.
The local host compile used C99 with `-Wall -Wextra -Werror -pedantic`; the equivalent
adapter/estimator/tracker integration scenarios passed. The repository workflow now contains
the same compile/run test command before the STM32 cross-build and includes both test and stub
paths in push and pull-request filters.

This host test does not execute the real TIM5 ISR or prove the interrupt-masked snapshot on
hardware. It validates the adapter logic against a deterministic snapshot provider.

### Explicit implementation boundary

This adapter slice is not yet a complete `RobotMotionPlatformOps` implementation. It does not
generate differential wheel targets, run PI, bind/start PWM, sequence L298N outputs, infer
physical stopped state, or run from `RobotFirmwareApp_Service()`. It does not change any motor
output behavior. Estimator scaling and freshness values are supplied by the caller; test fixture
values are not production configuration.

### Remaining Stage 1 work

1. Add differential target generation using the existing `RobotDifferentialDrive` primitive.
2. Define a safe startup/open-loop acquisition phase so invalid encoder feedback is never
   silently treated as measured zero by PI.
3. Add PI updates with bounded cadence and explicit invalid-feedback behavior.
4. Bind L298N and implement per-wheel non-blocking coast, quiet qualification, deadtime and
   direction application.
5. Define commissioned stop threshold/quiet duration and produce the final
   `RobotMotionPlatformFeedback` validity, readiness, interlock, fault and stopped semantics.
6. Only after those are tested, connect the adapter to `RobotMotionController`; keep firmware
   outputs disabled until the separate commissioning stage.


## 24. Stage 1 adapter host verification and CI reconciliation (2026-12-15)

GitHub Actions run `49600034261` executed the repository's host test steps after the adapter
slice was added:
- wheel-speed estimator host tests: PASS;
- wheel direction tracker host tests: PASS;
- vacuum-platform adapter encoder-feedback host tests: PASS.

The job then failed in the pre-existing static LCD observer contract test, before the STM32
cross-build step. The two reported assertions are outside the motion adapter:
- `test_main_observer_does_not_invent_motion_state` expects `LCD_DiagnosticInit();` directly
  in `main.c`, while the current entrypoint delegates initialization to
  `RobotFirmwareApp_Init()` and the LCD initialization is owned there;
- `test_mapping_is_fail_closed_until_verified` expects
  `LCD2004_PCF8574_MAPPING_VERIFIED 0U`, while the current board config sets it to `1U`
  based on the separately documented board-trace mapping decision.

These assertions require their own contract reconciliation. They were not changed as part of
the motion adapter work. The workflow was reordered so the STM32 compile/link step runs before
the unrelated LCD observer contract test; subsequent run `49600420719` passed the estimator, direction-tracker and adapter encoder-feedback host tests and passed the STM32F405 compile/link step. The LCD observer contract test then failed, so artifact upload was skipped. This cross-build evidence covers the encoder-feedback adapter slice, not the later differential-target/PI additions.

## 25. Stage 1 slice: differential wheel targets and feedback-gated PI (2026-12-15)

### Repository implementation

Extended `robot_stm32_vacuum_platform_adapter` with:
- caller-supplied `RobotDifferentialDriveConfig`;
- `SetBodyVelocityTarget()`, using the existing differential kinematics primitive;
- independent `RobotDifferentialDriveWheelState` for left and right PI;
- `UpdateWheelControl()`, which only updates PI when both wheel estimates are valid and the
  elapsed sample interval is nonzero and within `max_update_interval_us`;
- `GetControlOutput()`, returning wheel targets, signed duty requests and a separate
  `control_valid` qualifier.

A target sign change resets that wheel's integral state. Invalid feedback resets both PI states,
zeros both duty requests and invalidates the control output. The first valid feedback sample
establishes the PI time origin and produces no duty request; a later valid sample is required
before PI can run. At this differential-target/PI implementation checkpoint, L298N/PWM output calls had not yet
been added. Later sections document adapter-side L298N binding and sequencing; firmware still
does not initialize or start the output driver.

### Explicit startup limitation

No open-loop startup/breakaway duty or startup timeout is selected. Therefore the current PI path
deliberately does not initiate movement from an invalid/no-edge standstill estimate. This avoids
silently treating missing encoder feedback as measured zero speed, but means a separate bounded
startup acquisition policy is required before closed-loop motion can begin. Its values must be
commissioned, not inferred from nominal motor data.

### Verification status

The adapter host test now covers differential wheel targets, PI output calculation with separate
signed wheel measurements, first-sample time-origin behavior, and PI inhibition/reset when one
wheel's direction epoch becomes ambiguous. The CI host-test compile command links
`robot_differential_drive.c` with the adapter. The test fixture values (300 mm track width,
500 mm/s wheel limit, proportional gain Q8=256 and zero integral gain) are test-only, not
production tuning.

At this historical differential/PI host-test checkpoint, L298N/PWM operations, controller
callback binding and startup/runtime scheduling were not yet present. Later dated sections
document the source-level driver, startup and controller-binding additions. Physical stop
qualification and hardware commissioning remain incomplete.

## 26. Differential/PI host-test link correction (2026-12-15)

The first CI run of the differential-target/PI adapter test (`49600926338`) exposed a test
command defect, not a C implementation defect: the adapter test linked the adapter source but
omitted the existing `robot_differential_drive.c` implementation, producing unresolved
references to the differential target and PI functions. The source was initially added to the
direction-tracker test command by an imprecise workflow edit. The workflow and
`tests/README.md` were corrected so `robot_differential_drive.c` is linked by the adapter test
only. Corrected run `49601411660` completed the wheel-speed estimator, direction-tracker and adapter
target/PI host tests successfully and passed the STM32F405 compile/link step. The same unrelated
LCD observer contract test then failed after the build, so artifact upload was skipped. This
verifies the differential-target/PI code compiles for the STM32 target and its host test passes;
it does not verify motor behavior or commissioning.

## 28. Stage 1 slice: non-blocking wheel-output reversal sequencer (2026-12-15)

### Repository implementation

Added:
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_wheel_output_sequencer.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_output_sequencer.c`
- `docs/STM32_INTEGRATIONS/test_robot_wheel_output_sequencer.c`

The portable per-wheel sequencer plans `COAST`, `WAIT`, `APPLY` and `HOLD` actions. A
nonzero sign reversal first requires a confirmed coast, then both caller-supplied reversal
deadtime and an external encoder-derived quiet qualification before the latest requested sign
can be applied. Section 31 records the quiet qualifier implementation. First-ever
energization does not require reversal deadtime. Zero duty coasts an energized wheel and holds
an already coasted wheel. All state transitions are explicit and non-blocking.

Hardware confirmation is intentionally separate from planning:
- call `ConfirmCoast()` only after `RobotL298nDrive_Coast()` reports success;
- call `ConfirmApplied()` only after `RobotL298nDrive_SetWheel()` reports success;
- if the L298N driver unexpectedly reports `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED`, record
  the resulting coast and restart the deadtime.

The adapter now binds the sequencer to `RobotL298nDrive` through explicit attach/start/apply
APIs. `StartDrive()` is separate from adapter initialization and starts both PWM channels at
zero. `ApplyDriveOutput()` executes coast/quiet/deadtime/apply actions without blocking, confirms
sequencer state only after the driver reports success, and latches output faults. The deadtime
alone is not a physical stopped-state proof; encoder quiet is a parameterized speed bound under
the assumption that pulse capture is healthy. Neither the speed threshold nor deadtime has been
commissioned for the actual motors/chassis.

### Verification

The portable host test covers first energization, coast-before-reversal, exact deadtime boundary,
latest requested direction during the wait, same-direction duty update, zero-duty coast/hold,
uint32 timer wrap and invalid inputs. A C99 `-Wall -Wextra -Werror -pedantic` local compile/run
passed using an equivalent harness; the repository workflow now includes the host test before
the STM32 compile/link step. No L298N hardware operation or physical test is claimed.

## 29. Stage 1 slice: L298N binding in vacuum-platform adapter (2026-12-15)

### Repository implementation

The adapter now accepts an initialized but not-started `RobotL298nDrive` through
`AttachDrive()`. It requires a caller-supplied reversal deadtime in the unambiguous uint32
half-range. `StartDrive()` explicitly calls `RobotL298nDrive_StartZero()`; no adapter init
function starts PWM.

`ApplyDriveOutput()` processes each wheel independently:
- valid PI output is passed to the per-wheel output sequencer; invalid control feedback requests
  coast;
- `COAST` calls `RobotL298nDrive_Coast()`, then confirms coast and records direction zero;
- `WAIT`/ `HOLD` perform no blocking work;
- `APPLY` calls `RobotL298nDrive_SetWheel()`, then confirms the applied sign and updates the
  direction epoch only after success;
- an unexpected `ROBOT_L298N_DIRECTION_CHANGE_REQUIRED` is treated as driver-confirmed coast;
- other driver errors latch `output_fault` and request `RobotL298nDrive_Stop()`.

TIM2 is sampled after the hardware operation to timestamp the applied direction. The adapter does
not call the L298N driver from ISR context and contains no delay loop.

### Remaining functional gate

This integration is not yet an operational drive path. With the current safety policy, PI requires
valid encoder feedback, but a stationary wheel has no valid pulse period. Therefore the robot
cannot initiate movement from rest using PI duty alone. A bounded startup acquisition policy is
required before runtime integration: per-wheel startup duty, acquisition timeout, feedback
handoff, and fault behavior must be explicit and parameterized. No values are selected here.
Also still missing are final `RobotMotionPlatformFeedback` stop/readiness semantics,
`RobotMotionPlatformOps` callbacks and `RobotFirmwareApp_Service()` integration.

The adapter host test now uses mocked L298N and TIM2 providers to verify explicit zero-duty
start, per-wheel independent operation, coast-before-reversal, exact deadtime boundary, direction
epoch updates, invalid-feedback coast, stale PI-duty expiry, rejected re-init with a started
drive, PWM-start failure and latched output failure. The STM32 workflow compiles this test with
the real adapter/sequencer and mocked HAL/L298N boundary. No motor output was enabled by this
source change. No physical test or commissioning is claimed.

## 30. Stage 1 slice: RobotMotionPlatformOps bridge (2026-12-15)

### Repository implementation

Added a concrete callback bridge in `robot_stm32_vacuum_platform_adapter`:
- `GetMotionPlatformOps()` returns a static `RobotMotionPlatformOps` table;
- `ReadMotionFeedback()` copies coherent wheel feedback and derives body linear/angular
  velocity only when both wheel estimates are valid;
- `ApplyBodyVelocity()` validates and stores the body-velocity target through the existing
  differential-drive target generator; it does not write PWM inline;
- `RequestStop()` clears body/wheel targets, invalidates PI state and requests coast through
  the existing non-blocking L298N output sequencers.

### Deliberately fail-closed fields

The adapter reports `platform_ready = 0`, `interlocks_ok = 0` and `stopped = 0`. These are
not placeholders to be changed to one for convenience:
- the accepted relay architecture has no mechanical contact feedback;
- the physical local interlock chain is not yet implemented in the application;
- no commissioned physical stopped-speed threshold or independent stop qualification exists.

Consequently `RobotMotionController_Arm()` must reject this adapter feedback. The callbacks are
not instantiated or scheduled by `RobotFirmwareApp_Service()`; no motion command can reach the
motor driver through the active application path.

### Verification boundary

The adapter host test covers the callback table, body target storage without inline PWM,
feedback-derived velocity with both wheel estimates valid, fail-closed readiness/interlock/stop
fields, and stop-to-coast behavior using mocked TIM2/L298N providers. The last observed STM32
workflow run `49604297421` predates the corrected test fixture fields and failed in the adapter
test because it referenced a non-existent `RobotL298nDrive.command[]` member. The current test
uses the real driver contract fields `left_command_permille` and `right_command_permille`,
and adds coast-failure coverage. GitHub Actions has not reported a new run for these API-created
commits, so this latest callback/test slice is not yet CI-verified. No target build or physical
test is claimed for this slice.


## 31. Stage 1 slice: encoder-derived quiet gate for L298N reversal (2026-12-15)

### Contract reconciliation

A source review of `robot_l298n_drive.c` found that its direct-reversal refusal contract
requires coast followed by a commissioned zero-speed/quiet condition and deadtime. The earlier
adapter sequencer enforced deadtime only. That was insufficient and has now been corrected:
the sequencer requires both `quiet_qualified == 1` and elapsed reversal deadtime before returning
`APPLY` after a prior energization.

### New portable module

Added:
- `robot_wheel_stop_qualifier.h/.c`;
- `docs/STM32_INTEGRATIONS/test_robot_wheel_stop_qualifier.c`.

For each wheel, the qualifier begins only after confirmed H-bridge coast and a valid atomic
snapshot with a previously observed pulse. It derives the no-pulse interval from the configured
wheel circumference, counts/revolution and maximum qualified speed using ceiling division.
It then requires both:
- no new encoder pulse for at least that derived interval;
- at least `min_coast_quiet_us` elapsed since the qualification window began.

Any new pulse restarts the pulse-age interval. Missing edge history, capture loss or ambiguous
timer age yields UNKNOWN. UNKNOWN cannot authorize reversal. The adapter starts the qualification
window from the first valid snapshot after coast, which is conservative relative to the coast
operation timestamp.

### Important limitation

QUIET means encoder-derived wheel speed is bounded below the configured threshold, assuming the
single-channel optical pulse path is operating and does not miss edges. It does not mean
mathematical zero speed, and it is not a redundant or certified safety channel. Production
thresholds and quiet duration remain caller-supplied and uncommissioned. The adapter must not
reverse when the qualifier is UNKNOWN.

The adapter config now requires per-wheel stop-qualification geometry, maximum qualified speed
and minimum quiet duration. Host fixtures use 720 counts/revolution, 191640 µm circumference,
10 mm/s and 50 ms solely to test arithmetic and state transitions. These are not production
settings.

### Verification status

The stop qualifier has a standalone C99 host test for interval arithmetic, exact threshold
boundary, pulse restart, no-edge UNKNOWN, capture loss, uint32 timer wrap and invalid config.
The adapter host test exercises coast, quiet-window start, deadtime boundary and subsequent
reverse application. The STM32 workflow includes both tests and links the qualifier into the
adapter host test. GitHub Actions has not reported a new run for the API-created commits, so this
slice remains unverified by a fresh CI run and no ARM cross-build is claimed for it.


## 33. Wheel startup acquisition contract (2026-12-15)

The agreed behavior is specified in docs/STM32_WHEEL_STARTUP_ACQUISITION.md. This supersedes
earlier statements in sections 25 and 29 that startup duty/timeouts were undecided as a design
question. Production duty and timeout values remain uncommissioned.

A HAL-independent per-wheel startup acquisition helper now exists. It detects a pulse-count
change from a captured baseline, then waits for a fresh estimator-qualified period and stable
inferred H-bridge direction. It has separate first-edge and period-acquisition timeouts. Pulse
count alone is not valid speed feedback. Its host test and CI step cover state progression,
timeouts, timer wrap and pulse-count wrap.

Historical checkpoint before the later adapter-owned startup/traction-service implementation:
the helper had not yet been integrated, and startup duty/bumpless handoff were still open.
Subsequent implementation sections in this handoff document the adapter-owned service,
per-wheel control modes and coordinated startup-to-PI handoff in source/host tests. The adapter
is not initialized in firmware; runtime readiness, ARM, interlocks and physical commissioning
remain separate gates.


## 12. Decision update — active-wheel control and complete-pair odometry (2026-12-15)

DECIDED: zero-target wheels are commanded PWM=0/COAST and excluded from startup acquisition and PI feedback gating. Their missing encoder edges are permitted for the traction-control gate only; estimator status remains NO_EDGE/NO_PERIOD/STALE and is never fabricated as zero speed. A zero target plus PWM=0 is not proof of physical stop. Continued encoder edges remain evidence of motion and cannot satisfy STOP or reversal quiet qualification.

DECIDED: the traction-control gate requires valid, fresh, direction-qualified feedback from every wheel with a nonzero target. Mixed-sign targets (for example left +250 mm/s, right -50 mm/s) make both wheels active. Equal magnitude/opposite sign is an in-place turn; both encoders are mandatory.

DECIDED: odometry has a stricter completeness rule than traction control. Differential body velocity requires a valid pair of wheel estimates. If one wheel estimate is unavailable, odometry is invalid/unavailable; never synthesize zero for the missing wheel. Maintain separate per-wheel estimate status, active-wheel control validity and complete-pair odometry validity.

HISTORICAL IMPLEMENTATION STATUS at this decision checkpoint: the adapter still had an aggregate feedback gate and lacked the active-wheel/complete-pair/startup handoff features. Later 2026-12-15 source changes implement these features in the adapter's source-level traction service and host fixtures. Current runtime boundary: adapter Init is not called by firmware, dispatcher readiness remains false, and interlocks/physical stopped-state remain fail-closed. No motor runtime enablement is authorized.


## 20. Primary wheel-control adapter decision and implementation handoff (2026-12-15)

### Accepted architectural direction

The user accepted the per-wheel control-mode manager as the primary adapter policy.
This is a binding design decision, not a cosmetic exception and not yet implemented
runtime behavior.

Each wheel is managed by:

```c
typedef enum
{
    WHEEL_CONTROL_INACTIVE,
    WHEEL_CONTROL_STARTUP,
    WHEEL_CONTROL_CLOSED_LOOP,
    WHEEL_CONTROL_FAULT
} WheelControlMode;
```

- INACTIVE: target exactly zero; request PWM=0/COAST; skip startup and PI for this
  wheel. Estimator truth is preserved; INACTIVE does not prove physical stop.
- STARTUP: target nonzero but wheel feedback is not yet qualified; use the existing
  passive `RobotWheelStartupAcquisition` helper and caller-configured bounded
  open-loop startup duty.
- CLOSED_LOOP: entered only after every currently active wheel is ready and the
  adapter opens one shared handoff gate. PI state must be seeded/tracked against the
  currently applied startup duty and latest measured speed for bumpless transfer.
- FAULT: terminal wheel/control fault; common adapter policy coasts both wheels and
  prevents automatic restart.

The adapter owns both wheel modes, shared handoff, PI transition, fault arbitration and
all traction outputs. The helper remains passive and only qualifies per-wheel startup
feedback. The continuous adapter service owns the deterministic sequence:
atomic encoder pair snapshot -> both estimates -> per-wheel mode progression -> shared
handoff/PI -> output sequencers -> L298N -> coherent feedback. No application or
per-wheel secondary PWM writer is permitted.

A zero-target wheel is excluded from startup and PI control and is coasted. Odometry
still requires two valid wheel estimates. Every nonzero target is active, including
mixed-sign targets and in-place turns. After handoff, invalid/stale/direction-ambiguous
feedback from any active wheel latches common FAULT and COASTs both wheels. The
open-loop startup phase is not a recovery fallback; no automatic retry is allowed.
Explicit manager-level recovery/reset and re-arm remain a separate policy.

Canonical normative detail: `docs/STM32_WHEEL_STARTUP_ACQUISITION.md`.
Architecture and implementation order: `docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`.

### Audited implementation facts and gaps

**Historical only.** The following findings and required sequence describe the repository before the later adapter-service, per-wheel-mode, startup handoff, L298N driver and firmware Motion Controller binding commits. They are not the current implementation status. Use the current reconciled snapshot at the start of this handoff and the dated sections below for present state.

At branch HEAD `c0bb4166e4a52d3e47257a6061a08390031b284d`, the repository had these
implemented primitives: atomic TIM5 encoder pair snapshot, per-wheel speed estimator,
direction epoch tracker, differential target calculation, PI controller, output
sequencers, stop/quiet qualifier, L298N driver, adapter feedback projection and
`RobotWheelStartupAcquisition` helper.

The adapter is still partial:
- public API exposes separate feedback update, PI update and output apply functions;
- PI currently requires both wheel estimates, without the accepted active-wheel gate;
- no per-wheel `WheelControlMode` manager exists;
- no adapter-owned startup duty/config orchestration or shared startup-to-PI handoff exists;
- no bumpless PI seed/track API exists;
- post-handoff active-wheel feedback loss does not yet latch the required common traction
  fault and COAST-both behavior;
- complete-pair odometry validity and active-wheel control validity are not yet exposed
  as two independent runtime outputs;
- firmware runtime does not instantiate the adapter or enable motion.

A further concrete mismatch was found: the L298N header documents
`PrepareDirection()` before encoder baseline and nonzero PWM, and the adapter calls it
before `SetWheel()`; however, `RobotL298nDrive` has no prepared-direction state and
`SetWheel()` still writes direction GPIOs itself. The direction-preparation contract
is therefore not yet enforced by the driver. Close this gap and add driver host tests
before startup duty is integrated.

### Required implementation sequence

1. Close and test L298N prepared-direction state and ordering.
2. Implement per-wheel modes and active-wheel control validity in the adapter.
3. Integrate the passive startup helper, bounded caller-supplied startup duty and
   independent wheel progression.
4. Implement one shared handoff gate and bumpless PI seeding.
5. Implement post-handoff common traction fault, both-wheel COAST and no auto-retry.
6. Implement the deterministic continuous adapter service and host tests.
7. Only then plan firmware runtime service integration. Keep readiness, interlocks,
   ARM, physical stopped-state and motor enable fail-closed until separately verified
   and commissioned.

### Documentation-only update status

Updated in this decision batch: `README.md`,
`docs/STM32_WHEEL_STARTUP_ACQUISITION.md`,
`docs/STM32_L298N_DRIVE_ADAPTER.md`,
`docs/architecture/STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md`,
and this handoff.

No C source/header, CubeMX file, protocol, hardware pin map or test source was changed.
No host test, Android build, STM32 target build, firmware flash or physical test was run.
Do not infer CI PASS or motor readiness from this documentation update.


### Verification harness findings for the next implementation

The current adapter host test replaces `RobotL298nDrive_StartZero()`,
`PrepareDirection()`, `SetWheel()`, `Coast()` and `Stop()` with test-local
mocks. It therefore verifies adapter sequencing against the mock contract, not the
real L298N driver implementation or GPIO/PWM ordering. The existing CI workflow
builds the STM32 firmware and runs adapter/helper/sequencer host tests, but it has no
dedicated host test for `robot_l298n_drive.c`. The current CI adapter test also does
not exercise per-wheel control modes, startup duty, shared PI handoff, PI seeding or
common post-handoff traction fault because those adapter features do not exist yet.

The workflow's push path filter includes the STM32 firmware tree and selected test
sources, but not the Markdown contract files changed in this documentation batch.
Therefore this docs-only commit does not itself imply that the firmware workflow ran.
Before implementation, add a real-driver host harness with mock HAL/PWM observations,
then extend the adapter harness for the accepted mode/handoff/fault cases. The
workflow should explicitly cover the new driver test and relevant adapter tests.


---

## 2026-12-15 implementation update: traction service and Alpha Rover audit

This addendum supersedes the earlier "implementation not yet present" status for the
adapter-owned wheel-mode manager and the L298N prepared-direction contract. Historical
audit snapshots above are retained as history; use this addendum for the current source
state.

### External reference conclusion

The full relevant source path in alpharover/alpha_viam_rover was inspected, including
the single-channel QuadEncoder, L298NSystemHardware::read(), set_motor(),
its PI/feed-forward state, the URDF, README and ADR-0001. The repository itself marks
its encoders as work in progress, and ADR-0001 documents the initial PI loop as future
work. The useful reusable concept is nominal linear velocity-to-PWM feed-forward with
per-wheel PI and duty slew limiting.

The reference's single-channel implementation signs pulses using the latest commanded
direction without period-wide direction qualification or a direction epoch. Its
velocity error uses absolute values and therefore hides physical motion against the
command. Those parts were not copied. The existing project direction tracker and
period-based estimator are retained.

See docs/ALPHA_VIAM_ROVER_AUDIT_AND_TRACTION_CONTROL_DESIGN.md for source-by-source
findings and the applied decisions.

### Implemented source changes

- The wheel-speed controller now combines a nominal linear target-speed/PWM feed-forward
  term with the existing Q8 PI correction. Signed measured velocity is projected onto
  the commanded direction, magnitude anti-windup is applied at zero and maximum duty,
  and PI output polarity cannot independently reverse the motor. The new
  RobotDifferentialDrive_TrackWheelPI() seeds the integral to the currently applied
  startup duty for bumpless shared handoff.
- The L298N driver stores prepared direction independently for left and right wheels.
  SetWheel(nonzero) requires a matching prepared token and no longer writes direction
  GPIOs. COAST/BRAKE/STOP clear the token. Same-direction duty updates do not repeat
  direction preparation.
- The existing passive RobotWheelStartupAcquisition helper is now integrated in
  RobotStm32VacuumPlatformAdapter_Service(). Each active wheel acquires independently;
  all nonzero-target wheels remain on startup duty until one common PI handoff.
- Zero-target wheels are coasted and excluded from the traction control gate, while
  complete-pair odometry remains invalid unless both wheel estimates are valid.
- A commanded sign reversal passes through COAST, encoder quiet qualification and
  deadtime, then a new prepared direction epoch, a fresh post-prepare atomic baseline
  and startup reacquisition. This is a commanded transition only, not a way to recover
  from an unexpected feedback failure.
- After handoff, invalid feedback on any active wheel latches a common FAULT and COASTs
  both wheels. A STARTUP wheel that had become READY but loses current valid feedback
  while waiting for its peer also faults rather than allowing stale handoff.
- If a zero target arrives after PrepareDirection but before the startup PWM is applied,
  the service explicitly coasts the driver and clears the pending prepared token.

### Verification status and boundaries

The new host test sources cover the updated PI, the real L298N driver with a GPIO/PWM
host shim, shared startup-to-PI handoff, one-active/one-inactive control gating,
post-handoff common fault, and cancellation of a prepared-but-not-energized direction.
The workflow is configured to compile these tests and the STM32 target. Their presence
in the repository is not proof of a PASS; the matching GitHub Actions result must be
checked and recorded separately.

Historical checkpoint at the 2026-12-15 traction-service implementation: the adapter-owned
service was implemented in source but its firmware binding had not yet been added. The later
2026-12-16 runtime binding connects the controller to the adapter callbacks and steps the
controller cooperatively. Adapter Init and runtime traction execution remain withheld. No
claim is made here for target PWM/GPIO timing, motor behavior, electrical noise immunity,
measured deadtime, stop threshold or hardware commissioning. Startup duty, acquisition
timeouts, reversal deadtime, motor speed limits and PI parameters remain caller-supplied.


### Stop-qualifier floor correction after CI failure (2026-12-15)

The first integration-test run on commit 862d87b failed at the existing reversal test's
50 ms boundary. Inspection found a real pre-existing contract defect in
`RobotWheelStopQualifier`: `min_coast_quiet_us` was validated but not included in the
computed required interval. The helper used only the geometry/speed-derived pulse interval,
which could authorize a reversal earlier than the configured minimum quiet duration.

The implementation now computes the required interval as the maximum of the geometry/speed
pulse interval and `min_coast_quiet_us`. The host test asserts the interval equals the configured
50 ms floor and checks immediately-before/at-threshold behavior. The updated CI run must
confirm the fix and all subsequent target-build steps before HOST_TESTED / TARGET_BUILD_PASS
is recorded.


### CI checkpoint after commit 1e61419 (2026-12-15)

The STM32 workflow for commit 1e61419 completed the following host tests successfully: wheel speed estimator, direction tracker, adapter/service integration, feed-forward + PI, and the real L298N driver host test. It then failed before executing the stop-qualifier test because that test's compile command omitted `-Itests/stm32_host_stubs`; `robot_wheel_stop_qualifier.h` includes the encoder header, which includes `stm32f4xx_hal.h`. This is a workflow include-path defect, not a stop-qualifier assertion or algorithm failure. The CI command has been corrected to include the existing host HAL stub. The next workflow run must execute the stop-qualifier boundary test, output sequencer/startup tests, and ARM target compile/link before target-build verification can be called PASS.

The Android workflow on the same commit remains independently failing at `RobotControlLinkV1Test.peripheralCommandAndStatusGoldenVectorsAreByteExact` (`RobotControlLinkV1Test.java:107`, 1 failure in 41 tests). The same failure is present on the previous traction commits; no Android protocol or motion-payload source was changed in this traction work. Treat it as an outstanding pre-existing Android test failure until separately diagnosed.


### Sequencer semantic correction from host test (2026-12-15)

The first implementation added a same-direction restart bypass based on the last energized sign. The existing `test_latest_requested_sign_wins_during_wait` correctly exposed that this is too permissive after a COAST has actually been confirmed: when a pending reversal is cancelled and the latest target returns to the previous sign, the sequence must remain in WAIT until both the configured coast/deadtime interval and encoder quiet qualification are satisfied. The bypass is removed. Only first-ever energization bypasses the quiet/deadtime gate; a same-direction duty update while the wheel is still energized remains an immediate APPLY. Any confirmed COAST after prior energization rearms the gate for the next nonzero command, whichever sign is requested. This preserves the pre-existing sequencer test/contract and avoids treating a momentary requested reversal as proof that the rotor has stopped.


## 2026-12-16 STM32 application-router audit and implementation

### Repository snapshot and source path

Audited branch: `work/repository-contract-audit-2026-12-15`  
Base HEAD before this change: `a46ce5786f31e41b1bba70812266ebd30823a128`

The repository does not contain a separate `robot_czar_link.c`. The transport implementation is `czar_protocol.c/.h`; the firmware application owns the parser callback, stop-and-wait transaction state and USB TX pump in `robot_firmware_app.c`.

Actual request path before the change:

```text
main.c
  -> RobotFirmwareApp_PreInit / Init / Service
  -> CDC_Read + CzarParser_Feed
  -> CZAR_OnFrame
  -> RobotMotionBench_Accept
  -> CZAR_TxPump
  -> RobotMotionBench_ProcessWithTrace
  -> response payload
  -> Czar_BuildResponse / CDC_Transmit_FS
  -> matching ACK / RobotMotionBench_Complete
```

`main.c` remains a CubeMX entry point and calls the application service continuously. `robot_firmware_app.c` owns the USB/CZAR transaction and response lifecycle. The bench routed CONFIG_COMMAND, PERIPHERAL_COMMAND, HEARTBEAT, MOTION_COMMAND and DRIVE_PRESET internally, then sent every remaining payload to the IMU decoder. There was no standalone common application-message router.

### Contract-derived routing

The common application header is checked before invoking any message handler. Routing recognizes Android-to-STM32 request types:

- `0x01 IMU_BATCH`
- `0x10 HEARTBEAT`
- `0x11 MOTION_COMMAND`
- `0x12 PERIPHERAL_COMMAND`
- `0x14 DRIVE_PRESET`
- `0x15 PLATFORM_TELEMETRY_REQUEST` (defined, but not implemented in the current runtime)
- `0x30 CONFIG_COMMAND`

Known response-direction types `0x02`, `0x03`, `0x13`, `0x16`, `0x31`, `0x32` and `0x33` are not accepted as requests. `0x20 VISION_EVENT` remains reserved and unsupported. Message-specific decoders continue to own their body lengths and field validation.

### Implemented change

Added HAL-independent `robot_application_router.c/.h`. It validates the common application header schema version, flags/reserved fields, payload bounds and agreement between BODY_LEN and the actual payload length.

`RobotMotionBench_ProcessWithTrace()` now invokes this router before configuration, peripheral, control-dispatcher or IMU processing. Only an explicit IMU_BATCH route can enter the detector pipeline. Invalid common headers map to CZAR STATUS_PAYLOAD_ERROR; unregistered, response-only, reserved and currently unimplemented message types map to CZAR STATUS_UNSUPPORTED_TYPE. No CZAR frame format, application message layout or golden vector was changed.

The dispatcher API comment now correctly includes DRIVE_PRESET as a handled type.

### Verification added

- Dedicated router host tests cover every currently registered incoming route, response-only message types, VISION_EVENT reservation, unknown types, schema/header validation and length boundaries.
- The existing RobotMotionBench host test now exercises wrong-schema control input and verifies it does not refresh heartbeat state; it also checks response-only, reserved and not-yet-implemented telemetry request handling.
- The STM32 workflow runs both host suites and still performs the full STM32F405 cross-build.

### Deliberate non-goals

Historical non-goals for the 2026-12-16 application-router slice, before the next
`2026-12-16 firmware Motion Controller runtime binding` section. The controller binding was
added immediately afterward. Current state: controller initialized/stepped cooperatively;
adapter not initialized; dispatcher readiness false; no motor outputs enabled. This router
change still did not implement PLATFORM_TELEMETRY codecs/snapshot production or VISION_EVENT.


## 2026-12-16 firmware Motion Controller runtime binding

### Implemented

`robot_firmware_app.c` owns static storage for `RobotMotionController` and `RobotStm32VacuumPlatformAdapter`. During `RobotFirmwareApp_Init()`, the controller is initialized against the existing `motion_bench.control_dispatcher` instance and the adapter's `RobotMotionPlatformOps`. `RobotMotionController_Step()` is called from `RobotFirmwareApp_Service()`. The adapter-owned traction cycle is implemented in `robot_stm32_vacuum_traction_service.c` and has a host test, but the firmware application does not call `RobotStm32VacuumPlatformAdapter_Init()` or `RobotStm32VacuumPlatformAdapter_Service()`.

```text
ROBOT CONTROL LINK request
  -> RobotApplicationRouter
  -> RobotMotionBench
  -> RobotControlDispatcher
  -> RobotMotionController
  -> RobotMotionPlatformOps
  -> RobotStm32VacuumPlatformAdapter callbacks
```

### Deliberately fail-closed

- The platform adapter object is zero-initialized but `RobotStm32VacuumPlatformAdapter_Init()` is not called. Production wheel geometry, estimator thresholds, startup duty, stop qualifier and reversal timing are not commissioned.
- The L298N driver is not initialized, attached or started. PWM channels are not started by this integration.
- `RobotMotionControllerConfig` is all-zero. This is intentionally not an operational configuration; `RobotMotionController_Arm()` rejects it because watchdog, stop timeout, lease maximum, motion limits and preset rates are not supplied.
- The adapter callbacks cannot report platform readiness, interlocks or physically stopped state. The dispatcher is explicitly held not-ready.
- No PC13 sampling/debounce/ARM path or fault-clear path is added.
- No automatic reset/re-arm behavior is added.

The controller step currently runs once per call to the existing cooperative `RobotFirmwareApp_Service()`. That loop is not a fixed-rate motion scheduler and no production service period/WCET has been selected or measured. This call is only a fail-closed runtime integration point; do not treat it as permission to initialize the adapter or enable motors.

### Host verification

The existing vacuum-platform adapter host suite now also links the dispatcher and Motion Controller. A new test verifies that the exact adapter ops table with an uninitialized adapter returns unavailable feedback, ARM is rejected, a controller service pass remains SAFE_STANDBY, dispatcher readiness remains false, and no drive is started.

### Next prerequisites before any output path is enabled

1. Select and document a deterministic control period and overrun policy, then measure it on target.
2. Commission adapter geometry, wheel estimator age/scale, startup acquisition, stop qualifier, PI and reversal values from measurements.
3. Implement and verify physical interlock and E-STOP relay/contact feedback predicates; requested PC1 state is not contact feedback.
4. Implement PC13 release qualification, debounce and fresh press-edge handling. Keep fault reset separate and fault-class-aware.
5. Add runtime tests for STOP, command lease, link watchdog, stale feedback and stop timeout with a simulated platform before hardware enable.
6. Only after these prerequisites, consider adapter Init/AttachDrive/StartDrive. Do not use test fixture values as production settings.


## 2026-12-16 Motion Controller runtime binding verification follow-up

### Fresh repository state

Branch: `work/repository-contract-audit-2026-12-15`  
Base HEAD: `c4ce738e1a44ec8fcedbed79683663248cf91868`

The firmware ownership chain was already bound in commit `00deaaefa8a5d39ca364818e7aa12bd883fb5527`; this follow-up does not duplicate or alter that binding.

### Current runtime binding

- `RobotFirmwareApp_Init()` initializes the firmware-owned `RobotMotionController` with the exact `motion_bench.control_dispatcher` instance and `RobotStm32VacuumPlatformAdapter_GetMotionPlatformOps()`.
- `RobotFirmwareApp_Service()` calls `RobotMotionController_Step()`.
- `RobotMotionBench_ProcessWithTrace()` routes the decoded HEARTBEAT / MOTION_COMMAND / DRIVE_PRESET into that dispatcher.
- Controller configuration remains all-zero; adapter remains uninitialized; readiness is explicitly false; L298N/PWM are not initialized, attached or started.
- No local ARM, fault-clear or physical interlock feedback path is implemented.

This closes the source-level software ownership binding only. It does not create an operational or motor-enabled path.

### Verification gap identified and addressed

The standalone `docs/STM32_INTEGRATIONS/test_robot_motion_controller.c` already exercises a simulated platform through the real dispatcher/controller modules, including command application, command lease stop, link-watchdog stop, fault latch, preset mapping, uncommissioned ARM rejection and platform apply failure. It was not independently invoked by the STM32 workflow; the adapter workflow only exercised a fail-closed binding smoke test.

Added a dedicated `Robot Motion Controller host tests` workflow step compiling:
- `robot_control_link_v1.c`
- `robot_control_dispatcher.c`
- `robot_motion_controller.c`
- `test_robot_motion_controller.c`

No protocol, transport, CubeMX, GPIO, PWM or production configuration changes are made by this follow-up.

### Remaining boundary

The standalone controller test exercises dispatcher-to-controller behavior with a simulated `RobotMotionPlatformOps`; it does not execute the complete firmware `RobotMotionBench` / CZAR callback / `RobotFirmwareApp_Service()` path. The exact firmware binding is covered separately by the adapter host smoke test and STM32 compile/link. A later host application harness can cover that complete call path without enabling hardware outputs.

The STM32 service still uses cooperative main-loop cadence, not a measured deterministic control tick. Adapter commissioning, local ARM qualification, physical interlock/E-STOP feedback and target timing verification remain open. No motor enable is authorized.


## 2026-12-16 CZAR-to-motion-controller host integration test

A dedicated host integration fixture was added at
`docs/STM32_INTEGRATIONS/test_robot_firmware_motion_path.c`. It sends a byte-built
CZAR V1 request through the real incremental `CzarParser_Feed()`, then uses the
same `RobotMotionBench_Accept()` payload-copy boundary used by the firmware
`CZAR_OnFrame()` callback. It processes the application message through the real
`RobotMotionBench_ProcessWithTrace()`, which classifies the application header
and dispatches the control message into the same dispatcher instance owned by
`RobotMotionController`. The test then calls the controller service step with a
fake `RobotMotionPlatformOps`.

The test deliberately uses the all-zero, uncommissioned controller configuration
that is active in firmware. It proves that a syntactically valid SET_MOTION
arriving over CZAR is decoded and reaches dispatcher policy, but is not accepted
for execution while readiness/ARM are unavailable; the fake platform must never
receive `apply_body_velocity()`. A second case corrupts the CZAR CRC and verifies
that the request never reaches bench acceptance.

The STM32 workflow now compiles and runs this integration fixture and includes
the test source in both push and pull-request path filters.

**Scope boundary:** the test exercises the real parser, bench, router, dispatcher,
controller and platform-ops interface. The callback wrapper is a host fixture
that calls the same bench acceptance API as the production static
`CZAR_OnFrame()`; it does not compile the HAL-bound `robot_firmware_app.c`
or invoke the literal static callback/`RobotFirmwareApp_Service()` function.
The firmware runtime binding itself remains covered by cross-compile/link and
source integration. This is intentionally not claimed as a literal host execution
of the entire HAL-bound main loop.

No CZAR/control-link wire contract, ACK/retry behavior, USB transport, hardware
initialization, readiness, ARM, adapter commissioning or motor-output permission
was changed. CI must pass before this fixture is labelled `HOST_TESTED`.


## 17. Deterministic control scheduler primitive (2026-12-16)

### Implemented source slice

- Added `robot_control_scheduler.h/.c` under the STM32F405 firmware Core Inc/Src tree.
- Added host test `docs/STM32_INTEGRATIONS/test_robot_control_scheduler.c` and a dedicated step in `.github/workflows/stm32-firmware-build.yml`.
- Scheduler uses the existing 32-bit monotonic microsecond clock domain, accepts an explicit nonzero period and start-lateness tolerance, maintains a fixed phase, and never replays missed cycles in a catch-up burst.
- It records maximum cycle execution time and counts start-deadline and execution overruns. Either overrun latches the scheduler until reinitialization.
- Intervals are constrained to less than 2^31 microseconds so signed-difference deadline comparisons remain wrap-safe.
- Invalid configuration, overlapping Poll calls, and Complete without an active cycle are rejected.

### Deliberately not integrated or enabled

- No control period or lateness tolerance has been selected. Do not invent 50/100/200 Hz or any other value.
- The scheduler is currently a HAL-independent primitive, not yet called from `RobotFirmwareApp_Service()`.
- No firmware service cadence has been changed. No timer allocation, CubeMX `.ioc`, GPIO, PWM, L298N, relay, ARM, or dispatcher-readiness behavior has been changed.
- The next integration requires measured target execution-time and loop-latency evidence, then a reviewed period/tolerance selection and an explicit overrun response policy. An overrun must not be silently treated as a normal skipped tick.

### Verification status

- Source and host test are committed. In STM32 workflow run `49898648643`, all host-test steps completed successfully, including `Deterministic control scheduler host tests`; the static observer contract job also passed. ARM toolchain installation and final firmware compile/link were still in progress at the last status check.
- No local compiler execution, physical-board timing measurement, firmware flash, or actuator test is claimed by this handoff.
- Motion remains fail-closed: zero controller limits, uninitialized platform adapter, dispatcher readiness false, and no L298N/PWM attachment.


## 18. Firmware service timing probe (2026-12-16)

### Implemented

- Added HAL-independent `robot_service_timing_probe.h/.c`.
- Integrated `Begin(TIM2->CNT)` at entry and `End(TIM2->CNT)` at exit of
  `RobotFirmwareApp_Service()`.
- Exposed read/reset functions through `robot_firmware_app.h`.
- Metrics: completed sample count, last/max service execution time, last/max
  entry-to-entry interval and invalid API call count.
- Uses unsigned 32-bit subtraction, matching the existing TIM2 microsecond
  clock domain and remaining correct across one counter wrap for each measured
  interval.
- Snapshot reads return statistics for completed service calls. During an
  active service call, the current entry interval may already be updated while
  the current execution sample is not yet complete.
- Added deterministic host tests for normal samples, invalid call order,
  snapshot/reset rules and TIM2 wraparound; added a dedicated STM32 CI step.
- The STM32 CubeIDE project includes the complete `Core` source tree, so the
  new Core/Src module is in its normal source discovery scope. The CubeMX
  `.ioc` and generated peripheral configuration were not changed.

### Measurement semantics and limits

- The measured execution interval includes the timing-probe Begin/End function
  overhead and all work in `RobotFirmwareApp_Service()`; it is not a
  zero-overhead measurement.
- Entry interval is measured from the first TIM2 read in one service invocation
  to the first TIM2 read in the next invocation.
- The probe is passive: it does not schedule, delay, skip or change service work.
- No periodic output or USB traffic is generated by the probe.
- This was the status before the 2026-12-16 readout implementation below. It is
  superseded by SERVICE_TIMING V1 types 0x17/0x18, the C codec/vectors, bench route
  and `tools/robot_service_timing.py`. Do not use this historical bullet as current status.
- This was the pre-target-measurement state. A physical-board snapshot was later
  captured on 2026-12-17 and is recorded in the current evidence update below.

### Safety boundary

No control scheduler integration, frequency selection, timeout selection,
CubeMX change, GPIO/PWM/L298N activation, ARM/readiness change or production
motion parameter change was made. Motion remains fail-closed.


## 2026-12-16 service timing readout implementation

The passive `RobotServiceTimingProbe` now has an additive application readout path.

- `ROBOT_SERVICE_TIMING_V1.md` allocates application types 0x17/0x18. CZAR V1 remains unchanged.
- The C codec is transport-independent and has literal request/response golden vectors.
- The STM32 application router accepts only the 0x17 request direction; 0x18 is response-only.
- `RobotMotionBench` returns the six probe counters through the existing CZAR response owner.
- RESET returns the pre-reset snapshot and sets a pending flag. The next
  `RobotFirmwareApp_Service()` applies the reset before the next probe Begin, after the previous
  call's End. This excludes the RESET-request service call from the subsequent measurement window.
- SNAPSHOT reads completed calls only. It does not reset or pause the probe.
- The Linux one-shot client is `tools/robot_service_timing.py`. It performs one request, validates
  CZAR CRC and both correlation layers, sends the existing ACK, and writes CSV. RESET is followed
  by one SNAPSHOT request to verify that counters are zero.
- No periodic polling, unsolicited telemetry, printf path, new USB endpoint or direct transport
  write was added.

Verification at handoff:
- Service timing codec C golden-vector host test: PASS.
- Bench routing / snapshot / deferred-reset host test: PASS.
- Existing timing probe host test: PASS.
- Existing CZAR-to-motion-controller fail-closed host test: PASS with the new module linked.
- STM32F405 full compile/link CI run 49908011508 for commit `70fffe98bee5a44ef26f8af336f73b4f0fda7bb3`: PASS; ELF/HEX/BIN/MAP artifacts uploaded. The latest-HEAD CI run is also checking the Python syntax step and expanded message-direction tests.
- The 2026-12-17 capture confirms the timing request/response path was exercised on the
  physical board and returned a CSV snapshot. The measured result is recorded below. This
  does not replace a separately fingerprinted firmware image or a controlled Android-load
  test campaign.

Safety boundary unchanged: this feature does not initialize PWM/L298N, enable ARM, set dispatcher
readiness, change motion scheduling or energize an actuator. The scheduler remains disconnected
from `RobotFirmwareApp_Service()`.


### USB-C connector data and board power-domain correction (2026-12-17)

The WeAct STM32F4 64-pin CoreBoard V1.1 schematic maps Type-C DP1/DP2 to PA12 / USB_DP and
DN1/DN2 to PA11 / USB_DN. CC1 and CC2 have 5.1 kOhm pull-downs. CubeMX configures PA11/PA12
as USB_OTG_FS Device_Only and `usb_device.c` registers USB CDC.

Physical board inspection reported by the project owner closes the previous SB3/VBUS
uncertainty for this board revision:
- SB3 is not populated; only the unpopulated solder pads are present.
- Board VCC and USB-C connector VBUS are separated.
- The PCB includes reverse-current protection; the external VCC supply does not feed the
  Android host's USB VBUS.
- The intended operating arrangement is STM32 board VCC from the robot pack through its
  logic regulator, with USB CDC data connected to the Android Exynos host.
- This is specific to the inspected WeAct board. Do not generalize it to other carrier
  boards or revisions.

This correction concerns the STM32 board's USB-C power pins. It does not qualify the
separate INA226 VBUS measurement wiring or prove relay contact position/load suitability.


## 2026-12-17 physical service-timing evidence

The following CSV row was captured from the physical STM32F405 during the first target
measurement session:

| Field | Value |
|---|---:|
| captured_utc | 2026-12-17T21:33:49.164645+00:00 |
| session_id | 0x56A1AD19 |
| sequence / request_message_id / response_message_id | 1 / 1 / 1 |
| operation | snapshot |
| STM32_RX_US / STM32_TX_US | 23,744,465 / 23,744,486 |
| sample_count | 712,558 |
| last_execution_us / max_execution_us | 79 / 121 |
| last_entry_interval_us / max_entry_interval_us | 81 / 123 |
| invalid_call_count | 0 |

Interpretation boundary:
- `RobotFirmwareApp_Service()` timing includes probe Begin/End overhead and all services
  in that function: controller Step, peripheral manager, LED, CZAR TX/RX/parser, LCD
  observer/renderer/driver and related bookkeeping.
- This baseline did not include an active Android IMU workload or an intentionally
  saturated USB workload. It is not a "zero CPU load" measurement.
- The last execution and last entry interval are separate measurements (79 and 81 µs).
  The maxima (121 and 123 µs) may belong to different samples. Do not divide one maximum
  by the other or infer CPU utilization/slack from them.
- The snapshot is aggregate-only. It contains no sample history, percentile or histogram.
- This is evidence for the service timing probe/readout on target, not evidence that a
  deterministic control period has been selected or that the scheduler is integrated.

The timing contract, source code and this handoff must keep the distinction between a
measured cooperative service function and a future fixed-rate motion-control tick.

## 2026-12-18 P0 STOP runtime correction

On `work/traction-bringup-contract-2026-12-18`, P0 STOP acceptance is no longer
conditional on `motion_controller_ready`. The dispatcher clears pending SET_MOTION
and command lease state when queuing STOP. The firmware Motion Controller consumes
the STOP slot before feedback/readiness checks, revokes motion readiness, and invokes
the platform's local stop callback. SET_MOTION remains rejected unless controller
readiness is true.

The vacuum adapter's RequestStop callback returns OK without touching outputs while
the adapter is uninitialized. This is safe only because drive attachment and start
are impossible before adapter initialization; it is not evidence of physical stopping.
Once initialized, the existing target-zero/coast path remains responsible for stopping.
If stop feedback is invalid while STOPPING, a nonzero configured stop timeout still
expires into a latched FAULT; missing feedback is not accepted as STOPPED.

Regression tests were added for STOP while disarmed/not ready, STOP preemption of
active motion, and stop-feedback loss. The workflow was updated to include this branch.
The exact workflow result and target evidence remain pending; do not mark this change
HOST_TESTED or VERIFIED_ON_TARGET until those results are available.


## 2026-12-18 fixed-phase motion scheduler integration

`RobotControlScheduler` is now part of the firmware runtime. `RobotFirmwareApp_Service()`
polls it on every cooperative service entry. The initial bench profile is 1,000 µs period
and 250 µs maximum start lateness. On each due tick, the firmware steps the Motion Controller
and, only when the vacuum adapter is initialized and its drive is started, advances the
adapter's two-wheel traction service. USB/CZAR parsing, response pumping, peripheral service,
LED and LCD observation continue in the outer service loop between motion ticks.

The scheduler is fixed-phase and does not replay missed ticks. A start-lateness or execution
overrun latches the scheduler; the first observed overrun causes a local controller DISARM
and immediate STOP-path step, followed by one adapter service attempt when the drive is
active. DISARM preserves an already-running STOPPING sequence and changes only its terminal
state to SAFE_STANDBY, so a scheduler fault cannot bypass stop qualification. No automatic
scheduler recovery or motion re-arm occurs.

The 1 ms / 250 µs values are an initial bench integration profile informed by the
2026-12-17 physical timing snapshot (max service execution 121 µs, max entry interval
123 µs). That snapshot did not include concurrent Android IMU/USB stress. These values
are therefore not yet qualified for loaded operation and must be re-evaluated with the
existing Android USB/IMU suite and SERVICE_TIMING readout before energizing traction.
The adapter remains uninitialized, controller configuration remains zero, dispatcher
readiness remains false, and L298N/PWM remain unattached/unstarted. This integration
does not claim physical motor motion or target verification.


## Supervised first-motion ARM profile (2026-12-19)

Current implementation is on `work/traction-bringup-contract-2026-12-18`.

- `RobotMotionControllerConfig` is no longer zeroed. Bench limits: 1.5 s link watchdog, 1.0 s stop timeout, 500 ms maximum command lease, 120 mm/s linear limit, 600 mrad/s angular limit, forward/reverse presets 100 mm/s, turn preset 400 mrad/s.
- Added explicit `bench_allow_initial_arm_without_stop_proof`. It is enabled only in the supervised bench profile because a stationary single-channel encoder has no edge history at boot. It permits initial ARM only; it does not fabricate wheel speed.
- Adapter motion feedback now distinguishes coherent capture-snapshot validity from valid per-wheel speed estimates. Readiness requires adapter init + L298N attach/start. Software interlock status is false on adapter/output faults.
- Before any wheel output has been applied, stopped is true for the no-motion-since-boot state. After a wheel has been driven, stopped requires the existing encoder-derived coast/quiet qualifier for each previously driven wheel. Missing pulse history after actual motion cannot be treated as stopped.
- Accepted BENCH_CONTROL ARM requests PC1 relay permit. DISARM and latched controller/scheduler fault revoke it. PC1 is only a request, never relay contact feedback; the physical NC E-STOP coil-power loop remains independent.
- Added controller host regression for initial bench ARM with no encoder stop proof. Zero/uncommissioned profile and ordinary profiles still reject ARM without stopped feedback.
- README and traction bring-up contract updated.

CI for commit `1fad2c794e42c0ac088188baf75510c67e793488` was queued at last inspection:
- STM32F405 firmware build: run 169.
- Android build/unit tests: run 610.

Do not treat this as physical qualification. Before first motion, verify the actual relay NC loop and L298N wiring, keep the chassis mechanically constrained/wheels lifted, use a current-limited 14.4 V motor supply, and verify STOP/E-STOP reachability. First command should use the minimum supported speed/short lease; capture both encoder pulse streams and confirm the controller reaches encoder-qualified stopped after release. No automatic rearm/restart is permitted.


## Current audit branch snapshot (2026-12-19)

- Branch: `audit/traction-as-built-2026-12-19`; HEAD at this snapshot: `f5ffd6b67f405b076ad130f5d4b662d7c489eb25` (latest documentation reconciliation commit).
- The source branch `work/traction-bringup-contract-2026-12-18` is the comparison base and is not modified by the audit work.
- Android build/unit tests PASS on prior code HEAD `385277d77f1b46c30103e17826a823274206d075`, run `50519531050`.
- STM32 host/integration tests and full STM32F405 firmware build PASS on last STM32-code commit `df8c1462`, run `50519384515`. No STM32 source changes followed that commit; later changes were Android/docs, so the STM32 workflow did not rerun on the later HEAD.
- Current firmware has an integrated software motion path: adapter init, L298N attach, PWM carrier start at zero duty, nonzero bench controller configuration and fixed-phase motion scheduler. This is not physical motor commissioning or proof of stop performance.
- Session rollover now invalidates old dispatcher readiness and schedules local stop through the motion scheduler. Host integration coverage uses production dispatcher/controller with fake platform; full app-service/USB ingress integration remains unverified.
- Android USB transport generation blocks stale callbacks/TX from crossing into a new transport object and resets the stream decoder on transport change. JVM tests pass; Android USB detach/reconnect behavior on physical hardware remains unverified.
- Read `docs/audit/AS_BUILT_CODE_AUDIT_2026-12-19.md` sections 33-34 for exact evidence and remaining boundaries. Historical snapshots above this section are retained as history and must not be treated as current HEAD state.
