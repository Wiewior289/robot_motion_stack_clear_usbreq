# Repository layout

The repository is one source-control unit, not one executable or one build system.

```text
robot_motion_stack/
├── android/
│   ├── settings.gradle.kts
│   ├── build.gradle.kts
│   └── gradle.properties
├── modules/
│   ├── android_imu_probe/
│   │   ├── src/main/java/...
│   │   ├── src/test/java/...
│   │   └── MODULE_CONTRACT.md
│   └── robot_motion_payload/
│       ├── src/main/java/...
│       ├── src/test/java/...
│       └── MODULE_CONTRACT.md
├── integrations/
│   ├── ANDROID_USB_CDC_PROBE/stm32_usb_probe/
│   ├── ANDROID_MOTION_PROBE/app/
│   └── STM32_firmware/STM32F405_USB_CDC/
├── protocol/
│   ├── CZAR_V1.md
│   ├── ROBOT_MOTION_PAYLOAD_V1.md
│   └── ROBOT_MOTION_PAYLOAD_V1_GOLDEN_VECTORS.md
├── tests/
│   └── README.md
├── docs/
│   ├── architecture/
│   ├── decisions/
│   └── measurements/
└── info/
    └── raw sensor and hardware logs
```

## Boundaries

- `modules/android_imu_probe` is a reusable Android library. It owns SensorManager registration, immutable sample copies, timestamped ring buffers and a rolling average.
- `modules/robot_motion_payload` is a platform-independent Java codec library. It encodes/decodes the common application header, IMU/result payloads and control-link messages; it has no SensorManager, USB or CZAR dependency.
- `integrations/ANDROID_MOTION_PROBE/app` is the first concrete APK using the IMU module. It owns UI and CSV file output.
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe` is the existing USB Host application and diagnostic/IMU streaming surface. The manual motion console will be added as a separate tab in this app, reusing its USB service and single TX owner; it is not a second USB application or writer.
- `integrations/STM32_firmware/STM32F405_USB_CDC` remains a CubeIDE project. The firmware sources are not moved until an extraction can preserve the CubeIDE project configuration.
- `protocol/` holds canonical transport and application contracts plus separate golden
  vectors. CZAR V1 frames an opaque payload; Robot Motion payload V1 defines the messages
  inside it without depending on USB or CZAR.
- `info/` contains original observations. New interpretations belong in `docs/measurements/`, leaving evidence unchanged.

## Why the Gradle root is under android/

This lets the Android projects share plugin/dependency configuration while keeping the STM32 toolchain independent. Gradle includes the existing USB app, IMU library, Robot Motion payload codec library and Motion Probe app through explicit project directories. The physical source folders remain where their integration/module role is visible.

## Not done yet

- Robot Motion application payload V1 is frozen. Independent Java and C codecs and literal
  cross-language payload golden vectors exist. The Android USB Probe -> CZAR V1 -> STM32
  IMU_BATCH/MOTION_RESULT diagnostic path is integrated; the separate motion-execution path
  reaches a firmware-owned controller binding but remains fail-closed.
- HEARTBEAT and MOTION_COMMAND codecs, Android producers, STM32 dispatcher routing and
  controller-boundary integration exist. Physical motion execution is not commissioned:
  adapter Init, local ARM, interlocks, fixed-rate scheduler integration and actuator outputs
  remain disabled. VISION_EVENT remains reserved without a complete body contract/runtime.
- STM32 protocol source extraction into a portable module is deferred until CubeIDE linkage is verified.
- No NDK/JNI module is created before there is native code to compile.
