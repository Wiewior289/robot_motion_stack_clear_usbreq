# Robot Motion data path and module boundaries

Status: CZAR V1 transport and core Robot Motion payload V1 are integrated in the Android USB Probe / STM32 diagnostic path. The ROBOT CONTROL LINK dispatcher-to-controller boundary is also bound in firmware, but motion execution remains fail-closed. PLATFORM TELEMETRY runtime is not implemented.

## Module ownership

- `modules/android_imu_probe`: Android SensorManager acquisition, immutable sample copies, original event timestamps, callback timestamps, per-sensor history and optional filtering.
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe`: current integrated Android USB Host application. It captures IMU samples, batches them, applies bounded TX priority scheduling, owns the USB service and single TX writer, encodes CZAR V1 requests and validates responses.
- `integrations/ANDROID_MOTION_PROBE/app`: separate standalone sensor-capture/CSV application. It is not the USB CDC control application.
- `modules/robot_motion_payload`: transport-independent Java application payload codecs for core IMU/MOTION_RESULT and ROBOT CONTROL LINK messages.
- `integrations/STM32_firmware/STM32F405_USB_CDC`: CZAR V1 device transport, C application codecs, router, bench diagnostic processing, dispatcher, controller binding and target-specific hardware adapter.
- `protocol/`: normative transport and application contracts plus literal vectors.

## Implemented diagnostic path

```text
Android SensorManager
  -> modules/android_imu_probe
  -> ANDROID_USB_CDC_PROBE MainActivity
  -> IMU sample queues / batch builder
  -> Robot Motion payload V1 Java codec
  -> Android priority scheduler / single USB TX owner
  -> UsbRequest bulk OUT
  -> STM32 USB CDC RX ring
  -> CZAR V1 parser (opaque application payload)
  -> RobotApplicationRouter / RobotMotionBench
  -> IMU_BATCH decoder / detector
  -> MOTION_RESULT or MOTION_RESULT_V2
  -> existing CZAR response owner / USB CDC IN
  -> Android response dispatcher / diagnostic log and CSV
```

This path is exercised on the physical STM32F405 board. It is diagnostic/perception processing only: an IMU detector result does not directly set a motor target or write PWM/GPIO.

## Control request path and current runtime boundary

```text
Android HEARTBEAT / MOTION_COMMAND / DRIVE_PRESET
  -> USB TX scheduler / single TX owner
  -> CZAR V1 / USB CDC
  -> STM32 CZAR parser / RobotMotionBench
  -> RobotApplicationRouter
  -> RobotControlDispatcher
       - heartbeat/session freshness
       - P0 STOP slot
       - P1 SET_MOTION slot
       - command replay/freshness and lease
  -> firmware-owned RobotMotionController
  -> RobotMotionPlatformOps callbacks
  -> vacuum-platform adapter callbacks [BOUND, NOT INITIALIZED]
  -> adapter-owned traction service
     [robot_stm32_vacuum_traction_service.c; HOST-TESTED, NO FIRMWARE CALL]
  -> encoder estimator / differential targets / PI / L298N sequencers
     [SOURCE IMPLEMENTED; OUTPUT DRIVER NOT STARTED]
```

The controller is initialized with zero configuration and stepped from
`RobotFirmwareApp_Service()` at cooperative main-loop cadence. The platform adapter is not
initialized, and the adapter-owned single-cycle Service function is not called by the firmware
application. Dispatcher readiness remains false, no production caller of
`RobotMotionController_Arm()` exists, and PC13 is not sampled/debounced by application code.
The deterministic scheduler primitive exists with host tests but is not integrated into the
firmware service. Therefore the command path reaches the controller boundary but cannot
execute physical movement.

The Android USB Probe has HEARTBEAT and STOP/SET_MOTION request producers and response
correlation. It does not yet provide the manual movement-control tab/UI. Android does not
own PWM, wheel PI, physical stop or final safety decisions.

## Service timing diagnostics

The passive TIM2 service timing probe is active around the full
`RobotFirmwareApp_Service()`. SERVICE_TIMING V1 request/response (0x17/0x18), C codec,
literal vectors, bench routing and the Linux one-shot client
`tools/robot_service_timing.py` are implemented. The current Android app does not yet decode
SERVICE_TIMING_RESPONSE; timing capture is performed with the Linux client.

The 2026-12-17 physical baseline measured 712,558 service calls, last/max execution of
79/121 µs, last/max entry interval of 81/123 µs and zero invalid calls. The snapshot is
aggregate-only and was captured without an active Android IMU workload or intentionally
saturated USB traffic. It is not a fixed-rate control timing qualification and must not be
used to infer CPU utilization from ratios of independently observed maxima.

## Planned traction telemetry path

Android USB Probe manual-control tab -> P2 PLATFORM_TELEMETRY_REQUEST (0x15) -> CZAR V1 ->
STM32 telemetry snapshot -> PLATFORM_TELEMETRY (0x16) -> CZAR V1 -> Android telemetry view.
The wire contract and literal vectors exist; C/Java codecs, snapshot producer, runtime routing
and UI remain unimplemented. Polling must share the existing single TX owner and cannot
bypass P0/P1 scheduling.

## Timing domains

Android SensorEvent timestamps, Android callback timestamps and Android send timestamps use
the Android elapsed-realtime time base. STM32 TIM2 is an independent 1 MHz local clock.
Retain both domains. Never subtract Android timestamps from STM32 timer readings without an
explicit synchronization/offset model.

## Protocol references

- Transport: `protocol/CZAR_V1.md`
- Common header and core application bytes: `protocol/ROBOT_MOTION_PAYLOAD_V1.md`
- Control plane: `protocol/ROBOT_CONTROL_LINK_V1.md`
- Platform telemetry: `protocol/PLATFORM_TELEMETRY_V1.md`
- Service timing diagnostics: `protocol/ROBOT_SERVICE_TIMING_V1.md`
- Application vectors: `protocol/ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md`,
  `protocol/ROBOT_CONTROL_LINK_V1_GOLDEN_VECTORS.md` and
  `protocol/ROBOT_SERVICE_TIMING_V1_GOLDEN_VECTORS.md`

## Related implementation notes

- [Android USB CDC queueing and latency](ANDROID_USB_CDC_QUEUE_LATENCY.md)
- [Android IMU pipeline](../../../docs/architecture/ANDROID_IMU_PIPELINE.md)
- [STM32 control stack architecture and integration order](STM32_CONTROL_STACK_ARCHITECTURE_AND_INTEGRATION_ORDER.md)
