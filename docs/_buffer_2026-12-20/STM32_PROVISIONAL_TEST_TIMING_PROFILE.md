# STM32 motion integration — provisional test timing profile

Status: TEST-ONLY PROPOSAL, NOT COMMISSIONED, NOT A PRODUCTION CONFIGURATION.

This profile exists to make the first integrated bench session measurable and repeatable.
It does not authorize adapter initialization, ARM, relay energization, PWM start or motor
movement. All values must be reviewed against target measurements and the physical platform.

## 1. Candidate timing values

| Function | Initial test value | Basis / status |
|---|---:|---|
| Motion controller / traction service period | 10 ms (100 Hz) | Candidate for low-speed brushed-DC traction. A public STM32F103 DC motor project uses a 10 ms / 100 Hz PID task. Not a transferable tuning result. |
| Motion tick deadline | 10 ms | Same as candidate period; measure actual execution and release jitter on STM32F405. |
| Control tick catch-up | Disabled | Never execute back-to-back catch-up iterations. A late release is recorded; elapsed time passed to the controller must remain measured, not assumed equal to 10 ms. |
| Initial overrun response | Record counter + timestamp; keep outputs inhibited during initial integration | Do not define a production fault threshold until the scheduler and target WCET are measured. Before motor enable, define and test the exact fail-stop threshold. |
| Android HEARTBEAT producer period | 100 ms | Test candidate only; independent of YOLO/IMU processing completion. |
| STM32 link watchdog | 500 ms | Test candidate, approximately five missed 100 ms heartbeat opportunities. |
| Motion command lease | 300 ms | Test candidate; heartbeat must not refresh it. Android command refresh must use new COMMAND_ID values. |
| Telemetry poll interval | 200 ms (5 Hz) | Low-priority observation candidate; contract remains polled P2 and may be coalesced. |
| Local ARM debounce | 50 ms | Initial software-filter candidate for PC13; verify actual switch behavior. |
| PC13 released-at-boot qualification | 100 ms stable LOW | Test candidate; held-at-boot must not arm. Require a subsequent debounced HIGH edge. |
| Stop confirmation timeout | 2000 ms | Test envelope only; must be replaced after measuring wheel coast/stop behavior and stop qualifier. |
| INA226 post-relay bus discharge qualification | UNSET | Measure bus capacitance, discharge path, backfeed and conversion/sample age first. Do not equate one 0 V sample with isolation. |

## 2. Scheduling and overrun rules

- The motion service must be released by a deterministic STM32 timebase, not by the
  uncontrolled frequency of the cooperative main loop.
- The scheduler must preserve the actual elapsed time between executions.
- No catch-up burst is permitted after a missed release.
- USB CDC parsing, CZAR framing, application routing, I2C/INA226 acquisition, diagnostics
  and telemetry must not block the motion tick.
- ISRs capture minimal state only. No blocking I2C, USB transmit, printf, heap allocation
  or event-procedure execution in interrupt context.
- During the first integrated phase, motion outputs remain disabled. Collect tick release
  jitter, execution duration, maximum duration, missed releases and main-loop service gaps.
- A production overrun threshold and resulting fault transition remain OPEN until these
  measurements exist. Do not infer WCET from host tests or a public example.

## 3. Target safety requirements (not active in the current firmware)

The following are acceptance semantics for the completed motion controller, not a claim
that the current firmware is already executing them on the physical platform. The portable
controller contains related watchdog/lease/stop logic, but its configuration is zero,
dispatcher readiness is false, and the platform adapter is not initialized. The running
firmware rejects STOP/SET_MOTION as REJECTED_BAD_STATE; no physical stop operation is active.


- Requirement: link watchdog expiry must revoke remote motion authority and request a local stop.
- Requirement: command lease expiry must stop the active command even if HEARTBEAT continues.
- Requirement: Android reconnect or a fresh HEARTBEAT must never resume a previous command.
- Requirement: a valid STOP must be handled locally by STM32 and must not wait for an Android retry.
- Requirement: if STOP cannot be physically confirmed within the commissioned timeout, remain
  latched in FAULT / safe state; do not retry motion.
- Android request/retry is status recovery only, never the stop mechanism.
- Post-relay INA226 VBUS is bus-voltage feedback, not mechanical relay-contact feedback.
  POWER_ISOLATED requires a validated threshold, persistence interval, sample validity/age,
  and exclusion of backfeed/alternate supply paths.

## 4. External comparison references

These are architectural examples, not specifications for this robot:

- `usman-aslam-dev/PID-Motor-Controller-STM32F103-FreeRTOS`: 10 ms (100 Hz) DC-motor
  PID task and 200 ms telemetry task. Different MCU, encoder, driver and motor.
- `yuhkm/BLDC_Motor_Driver`: separates a 1 ms speed/current-control service, 10 ms bus
  voltage/temperature supervision and 100 ms CAN status. This is a BLDC architecture and
  must not be copied as the robot's timing requirement.
- `a1exiuz/stm32_pid_motor_controller`: describes a 100 ms PID loop, demonstrating that
  published hobby projects vary widely and that their periods are not universal defaults.

The 10 ms candidate is selected only as a conservative starting point for instrumented
integration of this brushed-DC platform. It is not a validated control bandwidth or WCET.

## 5. Exit criteria before enabling motion

1. Fixed-rate scheduler is implemented and target-measured.
2. Tick jitter, WCET, missed-release behavior and overrun response are recorded.
3. STOP, lease, watchdog, invalid/stale feedback and stop-timeout tests pass on a simulated
   platform integrated through the real application dispatcher.
4. USB CDC/CZAR/control-message and telemetry paths are integrated without blocking the
   motion service or changing frozen CZAR V1 / ROBOT CONTROL LINK V1 layouts.
5. Android request/retry behavior is proven not to renew lease or restore motion authority.
6. Physical relay bus-voltage behavior is measured and qualified independently of requested
   PC1 state.
7. Adapter commissioning values are based on physical measurements, not this profile.
