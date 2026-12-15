# Robot Motion data path and module boundaries

Status: application payload contract V1 frozen; Java and transport-independent C codecs
implemented; end-to-end transport/application integration pending.

## Module ownership

```
Android SensorManager
    |
    v
modules/android_imu_probe
    |  immutable raw ImuSample + event/callback timestamps
    v
ANDROID_MOTION_PROBE application
    |  bounded sample queue / batch builder
    v
ROBOT MOTION payload V1 codec
    |  complete app-message bytes
    v
Transport adapter (currently CZAR V1 over USB CDC-ACM)
    |
    v
STM32 transport adapter
    |  complete opaque application payload
    v
ROBOT MOTION payload V1 codec (C)
    |
    v
STM32 bench analyzer / result producer
    |  MOTION_RESULT application message
    v
Transport adapter -> Android payload codec -> result log/UI
```

## Boundaries

- android_imu_probe owns SensorManager registration, immutable raw sample copies,
  timestamped per-sensor history and optional diagnostic filtering. It does not own USB,
  CZAR or robot motion policy.
- ANDROID_MOTION_PROBE owns capture lifecycle, CSV diagnostics, batch timing and bounded
  queues. It converts ImuSample objects to application records but must preserve raw values.
- ROBOT MOTION payload V1 defines application message bytes, field units, sensor IDs,
  sequence semantics and request/result meaning. The pure-Java codec now lives in
  modules/robot_motion_payload; the independent C codec is implemented at
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/{Inc,Src}. Neither codec has USB or
  CZAR dependencies.
  Neither codec has USB or CZAR dependencies.
- CZAR V1 owns only transport framing, CRC, SESSION_ID, frame SEQUENCE and local transport
  timestamps. Its PAYLOAD is opaque.
- STM32 application logic decodes the application payload, measures detector execution,
  produces MOTION_RESULT and schedules the non-blocking bench LED action.

## Timing domains

Android SensorEvent timestamps, Android callback timestamps and Android send timestamps use
the Android elapsed-realtime time base. STM32 TIM2 is an independent 1 MHz local clock.
Retain both domains. Never subtract Android timestamps from STM32 timer readings.

## Existing verified diagnostic integration profile

- Three Android streams: uncalibrated accelerometer, uncalibrated gyroscope and game rotation
  vector.
- Initial batch window target: 20 ms; the current Android USB probe implementation uses 25 ms (`BATCH_WINDOW_NS`). This is a runtime tuning parameter, not a payload field. See [ANDROID_USB_CDC_QUEUE_LATENCY.md](ANDROID_USB_CDC_QUEUE_LATENCY.md).
- One outstanding CZAR request at a time for the first USB bench.
- STM32 synthetic detector: IMPACT -> one LED pulse; LIFT_Z -> two LED pulses; NONE -> no LED.
- This diagnostic path does not execute motor outputs, physical safety functions, vision or YOLO. A separate, unfinished control path uses ROBOT CONTROL LINK messages.\n\n## Planned traction telemetry path\n\nAndroid USB Probe manual-control tab -> P2 PLATFORM_TELEMETRY_REQUEST (0x15) -> CZAR V1 -> STM32 telemetry snapshot -> PLATFORM_TELEMETRY (0x16) -> CZAR V1 -> Android telemetry view. The wire contract exists in `protocol/PLATFORM_TELEMETRY_V1.md`; codecs, snapshot producer, runtime routing and UI remain unimplemented. The poll shares the existing single TX Owner and cannot bypass P0/P1 scheduling.

## Contract references

- Transport: protocol/CZAR_V1.md
- Common header and core application bytes: protocol/ROBOT_MOTION_PAYLOAD_V1.md\n- Control plane: protocol/ROBOT_CONTROL_LINK_V1.md\n- Platform telemetry: protocol/PLATFORM_TELEMETRY_V1.md
- Application fixtures: protocol/ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md
- STM32 implementation brief: docs/STM32_INTEGRATIONS/ROBOT_MOTION_PAYLOAD_V1_HANDOFF.md

## Related implementation notes

- [Android USB CDC queueing and latency](ANDROID_USB_CDC_QUEUE_LATENCY.md)
- [IMU axis convention and eight-direction XY classification](IMU_AXIS_CONVENTION_AND_8_DIRECTION_CLASSIFICATION.md)
