# robot_motion_stack

Modular Android + STM32 motion-control workspace for an indoor vacuum test platform and a later mower product profile.

## Start here

1. Read [Current repository state](docs/CURRENT_STATE_2026-12-20.md).
2. Read the [canonical contract index](contracts/README.md).
3. Read [owner decisions](docs/decisions/README.md).
4. Read [test and measurement evidence](docs/TEST_EVIDENCE.md).
5. Read the [repository audit](docs/REPOSITORY_AUDIT_2026-12-20.md).
6. Read the [motion operation and event glue design](docs/architecture/MOTION_OPERATION_AND_EVENT_GLUE_DESIGN.md) for the staged runtime architecture.
7. Check [cleanup plan](docs/CLEANUP_PLAN.md) and [work log](docs/WORK_LOG.md) before changing files.

The previous handoff, repository audits and superseded architecture descriptions are retained under Old/ after documentation reconciliation. A backup branch preserves the pre-cleanup repository state.

## Repository boundaries

- `modules/`: reusable Android IMU acquisition and platform-independent payload codecs.
- `integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe`: Android USB Host/CZAR diagnostic and bench operator application.
- `integrations/STM32_firmware/STM32F405_USB_CDC`: STM32F405 firmware and target-specific adapters.
- `protocol/`: canonical versioned wire contracts and literal golden vectors. These paths are stable and must not be changed casually.
- `contracts/`: current system, control, transport and hardware requirements.
- `docs/`: current repository state, audits, test evidence, decisions and work history.
- `tests/`: test strategy and host-test procedures.
- `Old/`: superseded documents preserved for history, not current runtime authority.

## Current engineering boundary

The current STM32 source has a fixed-phase motion scheduler, initialized vacuum-platform adapter, L298N driver and session-change stop integration. Android contains the USB transport-generation guard and a bench control UI that uses the single application TX owner.

This is supervised software bring-up, not physical commissioning. Motor response, loaded scheduler timing, mechanical stop behavior, physical interlocks, E-STOP contact interruption and mower safety remain separate evidence gates. See the dated current-state and evidence documents rather than inferring readiness from a successful build or an enum.

## Android build

Use JDK 17 and the Gradle wrapper/configuration under `android/`:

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

## STM32 build

Open `integrations/STM32_firmware/STM32F405_USB_CDC/STM32F405_USB_CDC.ioc` or the Eclipse project in STM32CubeIDE. Android Gradle and STM32CubeIDE are separate build systems. The full STM32 build must pass before flashing.

## Change rules

- Do not change protocol bytes or reserved fields without a versioned contract update and independent literal vectors.
- Keep Android and STM32 transport ownership separate from application codecs.
- Keep STOP, DISARM and E-STOP semantically distinct.
- Treat a single-channel encoder as pulse/period feedback with direction inferred from the applied H-bridge epoch, not quadrature direction sensing.
- Keep the vacuum DC/L298N platform separate from the mower BLDC platform.
- INA226 on the test platform is current observation, not the fast primary overcurrent protection path.
- Separate source implementation, host tests, CI, on-target measurements and commissioning.
- During documentation cleanup, do not modify executable firmware, Android source, protocol codecs or hardware configuration.

## Protocols

Start with [Protocol contract index](protocol/README.md). CZAR V1 remains the frozen transport envelope; application message families and golden vectors are defined by their versioned files under `protocol/`.
