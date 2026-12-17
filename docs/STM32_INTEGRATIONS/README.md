# CZAR V1 protocol module and STM32 integration

> Historical staged implementation log. Several early sections below describe the initial
> echo-only CZAR benchmark before the application router and current RobotMotionBench runtime
> were added. Do not treat those early “current main.c” statements as current behavior.
> For present source/runtime state read `docs/PROJECT_STATE_AND_HANDOFF.md` and
> `docs/REPOSITORY_AUDIT_2026-12-17.md`. This file remains useful for protocol test commands,
> transport implementation notes and the historical development sequence.


CZAR V1 is the transport contract in `protocol/CZAR_V1.md`. The application-level
Robot Motion message contract is separate: `protocol/ROBOT_MOTION_PAYLOAD_V1.md`.
They are independently versioned and must not be merged into one parser.

## Firmware integration

- `Core/Inc/czar_protocol.h` and `Core/Src/czar_protocol.c` implement CZAR framing,
  CRC-32/ISO-HDLC, incremental stream parsing and response serialization. PAYLOAD is
  opaque to this layer; application validation belongs in a separate codec/dispatcher.
- `USB_DEVICE/App/usbd_cdc_if.c` uses a 4096-byte RX ring. Because the ring keeps
  one slot empty to distinguish full from empty, usable capacity is 4095 bytes.
- RX overflow latches a discontinuity. Once a byte is lost, subsequent incoming
  bytes are dropped and counted until main context handles the event. Each
  overflow episode increments `rx_overflow_events`; all lost bytes increment
  `rx_lost_bytes`.
- `CDC_TakeRxOverflow()` atomically flushes the ambiguous ring contents and
  acknowledges the event. Main then calls
  `CzarParser_NotifyDiscontinuity()` before feeding post-overflow bytes.
- RX/parser work continues independently of USB IN completion. The TX buffer
  remains immutable while a CDC transfer is in flight.
- The single stop-and-wait response slot follows
  `CZAR_TX_IDLE -> CZAR_TX_PENDING -> CZAR_TX_IN_FLIGHT -> CZAR_TX_IDLE`.
  `USBD_BUSY` leaves the response pending for a later retry.
- The parser callback copies the payload before returning because the parser's
  payload pointer refers to its internal working buffer.
- TIM2 is configured by the CubeMX-generated clock/timer setup as a 32-bit timebase.
  `RobotFirmwareApp_Init()` starts it with `HAL_TIM_Base_Start(&htim2)` before the
  service loop. With the current clock tree (PCLK1=42 MHz, APB1 timer clock=84 MHz),
  PSC=83 gives 1 MHz; wraparound occurs every 2^32 microseconds (about 71.6 minutes).

### Current diagnostic behavior versus transport capability

The echo behavior described in the first sentence was used by the initial CZAR transport
benchmark and is superseded. The current firmware routes application payloads through
`RobotApplicationRouter` and `RobotMotionBench`; IMU_BATCH and control-link messages use
their application codecs/handlers, while SERVICE_TIMING requests use the existing response
owner. CZAR V1 remains opaque to application semantics. The generic response builder accepts
a caller-selected response payload that may differ in content and length from the request;
this is required for MOTION_RESULT and other application responses.

Transport-level non-OK diagnostic status behavior remains separate from application-level
PAYLOAD_ERROR / UNSUPPORTED_TYPE mapping. Do not use the historical echo benchmark text as
a description of the current application router.

## Host-side synthetic tests

The tests use the C standard library and the same protocol module:

```sh
cc -std=c99 -Wall -Wextra -Werror \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c \
  docs/STM32_INTEGRATIONS/test_czar_protocol.c \
  -o /tmp/test_czar_protocol
/tmp/test_czar_protocol
```

Expected output:

```
CZAR V1 protocol tests: PASS
```

The suite covers byte-exact shared request/response vectors, CRC-32/ISO-HDLC,
test-local diagnostic pattern generation, arbitrary opaque payloads, fragmented and
concatenated frames, CRC errors, zero-length requests, unsupported type/version, MAGIC
inside payload, malformed-length resynchronization, MAGIC split across chunks,
discontinuity reset, and response serialization with a payload different from the request.

## Contract notes retained by the implementation

- Request header: 24 bytes; response header: 25 bytes.
- Integer fields are little-endian.
- CRC coverage starts at VERSION and ends at the final payload byte. MAGIC and
  the CRC field itself are excluded.
- Request payload size is 1..2048 bytes; zero is accepted only for the diagnostic
  LENGTH_ERROR case.
- A declared request length above 2048 is rejected without a response.
- A CRC-invalid, structurally plausible candidate emits CRC_ERROR.
- A CRC-valid unsupported version is silently discarded.
- The transport parser never validates application payload contents.
- An OK response carries the application-selected response payload; echo is not required.
- Historical initial-transport note: the echo diagnostic preceded application dispatch. The
  current application router and bench dispatcher are integrated in `robot_firmware_app.c`;
  the transport parser still treats PAYLOAD as opaque.

## ROBOT MOTION payload V1 C codec (Step A)

The transport-independent C application codec is in:

- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc/robot_motion_payload_v1.h`
- `integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c`

Host-side tests are independent of CubeIDE and use only the C standard library:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c \
  docs/STM32_INTEGRATIONS/test_robot_motion_payload_v1.c \
  -o /tmp/test_robot_motion_payload_v1
/tmp/test_robot_motion_payload_v1
```

Expected output:

```
ROBOT MOTION payload V1 codec tests: PASS
```

The codec decodes IMU_BATCH, encodes IMU_BATCH byte-for-byte, decodes MOTION_RESULT,
and encodes MOTION_RESULT. It has no HAL, USB CDC or CZAR dependency. The following
historical Step B section records the later main-loop dispatcher, detector and LED
integration; those components are now part of the current firmware application path.


## Step B: STM32 bench dispatcher and LED integration

The main-loop adapter now owns the CZAR/application boundary. The CZAR callback copies
parser-owned payload bytes into `RobotMotionBench` before returning. Decode, detector,
MOTION_RESULT serialization and LED scheduling run later in main context. The application
codec remains transport-independent; only `robot_motion_bench.c` includes both CZAR and
Robot Motion APIs.

New firmware modules:

- `Core/Inc/robot_motion_bench.h`, `Core/Src/robot_motion_bench.c`: bounded single-request
  dispatcher, synthetic threshold detector, CZAR status mapping and response payload.
- `Core/Inc/robot_motion_led.h`, `Core/Src/robot_motion_led.c`: non-blocking PB2 active-high
  single/double/triple pulse state machine for the WeAct Blackpill V1.1 user LED.

Bench detector starting parameters (not protocol fields): impact vector magnitude >= 25 m/s^2;
impact re-arm <= 15 m/s^2; sustained positive/negative Z >= 14 m/s^2 for 60 ms; Z re-arm
inside +/-10 m/s^2. These values are deliberately exposed in `robot_motion_bench.h` and must
be tuned against measured Exynos traces. They are not validated safety thresholds.

Detector timing is measured only around the detector function using the existing TIM2 1 MHz
counter. Decode, LED scheduling, serialization and USB transfer are excluded. The response
reports LED scheduling acceptance, not completion of the physical pulse pattern.

Host integration test command:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \\
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_bench.c \\
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c \\
  docs/STM32_INTEGRATIONS/test_robot_motion_bench.c \\
  -o /tmp/test_robot_motion_bench
/tmp/test_robot_motion_bench
```

Expected output: `ROBOT MOTION bench dispatcher tests: PASS`.


## Runtime motion configuration payload V1

The temporary STM32 detector configuration is a separate application payload:
- `robot_motion_config_v1.h/.c`: fixed-size CONFIG_COMMAND / CONFIG_RESPONSE codec.
- `RobotMotionBench` owns the active configuration in RAM and initializes it to
  firmware defaults on MCU startup.
- GET returns the active configuration; SET validates all fields and applies the
  complete structure atomically. Invalid SET does not alter the previous config.
- The accepted CONFIG_ID is assigned by STM32 and increments on every successful SET.
- No Flash/EEPROM persistence is used. USB disconnect alone does not reset MCU RAM;
  MCU reset restores defaults.
- CZAR V1 framing, CRC, sequence and response envelope are unchanged.

Host test:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_config_v1.c \
  docs/STM32_INTEGRATIONS/test_robot_motion_config_v1.c \
  -o /tmp/test_robot_motion_config_v1
/tmp/test_robot_motion_config_v1
```

Expected output: `ROBOT MOTION CONFIG V1 tests: PASS`.

Runtime behavior:
- BENCH_THRESHOLD_V1 remains the default after MCU startup and emits the frozen
  MOTION_RESULT application message (type 0x02).
- A valid CONFIG_SET activates BENCH_ADAPTIVE_V2 for the current CZAR SESSION_ID.
  CONFIG_GET only reports the active configuration and does not activate V2.
- A different CZAR SESSION_ID restores DEFAULT parameters, clears detector state
  and returns to BENCH_THRESHOLD_V1. A physical cable disconnect without a new
  session ID cannot be observed by this application layer.
- BENCH_ADAPTIVE_V2 uses a fixed sensor-frame gravity reference captured from
  bias-corrected raw accelerometer samples during stationary startup. The reference
  is averaged over baseline_window_samples and is not refreshed during runtime,
  event handling or latch. The resulting gravity-subtracted signal then uses the
  existing idle-only residual baseline for small offset correction; that baseline
  is frozen while a candidate is active or latched.
- Raw accelerometer mode does not depend on the Android TYPE_GRAVITY stream being
  present or fresh. Direct TYPE_LINEAR_ACCELERATION remains preferred when present
  and is not gravity-subtracted again.
- Detection, event latch and rearm are separate decisions. A positive sensor-frame
  Z AXIS_DEVIATION or IMPACT latch additionally requires a negative-Z sample at or
  beyond the existing Z rearm threshold before the ordinary all-axis quiet-sample
  counter can release the latch. The negative-Z sample only arms the release phase;
  it does not release the latch. Other event classes retain the ordinary stable
  rearm policy.
- Rearm checks the gravity-compensated/direct-linear signal against the existing
  rearm thresholds, not the adaptive detection residual. The adaptive baseline
  therefore cannot cancel a real residual and silently release the latch.
- This negative-Z release gate is an experimental bench policy, not proof of
  physical ground contact or a production safety interlock. Constant gravity
  calibration assumes the phone is stationary and its mounting orientation is
  unchanged during calibration; a mounting rotation changes gravity projection
  in the sensor frame and must be treated as a separate orientation condition.
- V2 emits the separate MOTION_RESULT_V2 application message (type 0x32), with
  generic event type and AXIS_ID. Frozen MOTION_RESULT V1 fields and enum values
  remain unchanged.
- Config commands use CONFIG_COMMAND 0x30 and CONFIG_RESPONSE 0x31. CZAR V1 framing,
  CRC, sequence and response envelope are unchanged.
- This remains a laboratory detector. Defaults and bounds are not calibrated mower
  safety limits; hardware-mounted vibration and impact tests are still required.

Additional modules:
- `robot_motion_config_v1.h/.c`: temporary runtime configuration codec and validation.
- `robot_motion_detector_v2.h/.c`: stateful adaptive baseline and orientation detector.
- `robot_motion_result_v2.h/.c`: additive V2 result encoder; V1 codec stays frozen.
- `robot_motion_led.c`: PB2 active-high LED feedback, one/two/three pulses for impact/X/Y/Z-axis class.


## Adaptive detector: signed XYZ window profile (classifier extraction)

`robot_motion_window_classifier.h/.c` now contains the pure window-feature calculation used by
`robot_motion_detector_v2.c`. It calculates per-axis window energy, threshold-normalized
scores, peak magnitude and the sign of the largest-magnitude sample on each axis.
The V2 axis selector now compares all triggered axes on the same normalized basis;
there is no unconditional Z override. The V2 result wire layout and existing event
enumerations remain unchanged in this step.

Host test (compile the extracted classifier together with the detector):

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_window_classifier.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_detector_v2.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_config_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c \
  docs/STM32_INTEGRATIONS/test_robot_motion_detector_v2.c \
  -o /tmp/test_robot_motion_detector_v2
/tmp/test_robot_motion_detector_v2
```

The synthetic profile test verifies threshold-normalized axis competition and
retention of positive/negative peak polarity.

Raw accelerometer preprocessing is separated into robot_motion_signal_preprocessor.h/.c.
It removes the uncalibrated sensor bias when present and subtracts GRAVITY only when
the gravity sample is no older than 50 ms. A stale/missing gravity sample is
explicitly reported as uncompensated; the detector's legacy idle-baseline fallback
must not be interpreted as true gravity compensation.

Complete detector host test command, including both extracted modules:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_window_classifier.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_signal_preprocessor.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_detector_v2.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_config_v1.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_motion_payload_v1.c \
  docs/STM32_INTEGRATIONS/test_robot_motion_detector_v2.c \
  -o /tmp/test_robot_motion_detector_v2
/tmp/test_robot_motion_detector_v2
```

The added preprocessing test checks bias removal, fresh-gravity subtraction and
the stale-gravity boundary. The existing detector test that
previously encoded a hard Z priority now verifies that the strongest normalized
axis wins. This does not yet assign calibrated physical meaning to the sign:
sensor-to-robot mounting transform and the lift/lower event policy remain separate
implementation steps. The gyro path is now implemented as timestamp-based
integrated angular displacement using the configured TILT angle threshold;
a separate instantaneous angular-rate threshold is not implemented.


### Signed axis results and gyro tilt

MOTION_RESULT_V2 AXIS_ID now carries signed sensor-frame direction without
changing the 44-byte body layout: 1..3 = +X/+Y/+Z and 4..6 = -X/-Y/-Z.
For IMPACT, AXIS_ID reports the strongest normalized XYZ component when a
usable window exists; zero remains valid when no profile can be calculated.
The Java decoder and C encoder validate the same ranges. LED pulse mapping uses
the unsigned axis family, so positive and negative directions keep the same
axis-specific pulse count.

The V2 detector also consumes GYROSCOPE_UNCALIBRATED / GYROSCOPE. Uncalibrated
bias is removed, angular rate is trapezoid-integrated using event timestamps,
and gaps over 50 ms are not integrated. Integrated angular displacement is
compared with the existing configured TILT angle threshold; the 60% exit edge
provides hysteresis. This is a net-angle detector, not a separately configured
instantaneous angular-rate trip. It is intentionally documented as an
engineering implementation, not a calibrated safety limit.

Signed axes are still in the handset sensor frame. No physical LIFT_Z / LOWER_Z
labels are emitted until the phone-to-robot mounting transform and gravity
compensation provenance are established. The current CSV path's raw-accel
baseline fallback is not sufficient to infer physical lift/lower direction.


### Fixed gravity reference and separated latch/rearm policy

The raw accelerometer path now removes uncalibrated sensor bias, captures a fixed
sensor-frame gravity vector from the first `baseline_window_samples` samples, and
subtracts that same vector from subsequent samples. Startup must be stationary.
The Android GRAVITY stream is accepted but is not used as a continuously moving
gravity reference. Direct LINEAR_ACCELERATION remains preferred and bypasses this
raw-sensor gravity subtraction.

The event pipeline has three distinct stages:
1. Candidate detection uses the compensated signal minus the idle-only detection baseline.
2. Classification stores the event type and signed axis when it latches.
3. Rearm uses the compensated/direct-linear signal itself, independent of the detection
   baseline, plus its own quiet-sample/cooldown checks. A positive-Z AXIS_DEVIATION or
   IMPACT latch first requires a negative-Z excursion at the existing Z rearm
   threshold; only subsequent all-axis quiet samples advance the rearm counter.

Diagnostic bit `state_flags=0x80` means the fixed gravity reference is valid.
Diagnostic `rearm_block_mask=0x40` means the positive-Z release-direction condition
has not yet been observed. Neither value changes the MOTION_RESULT_V2 44-byte body.

The negative-Z gate is for bench experimentation only. Negative acceleration
indicates downward acceleration, not verified lowering or ground contact. A robot
can still be moving downward at constant velocity after the negative pulse.
