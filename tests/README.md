# Test strategy

## Current automated tests

- Android CZAR V1 unit tests remain in the existing USB diagnostic app.
- Android IMU ring-buffer and rolling-average tests are in `modules/android_imu_probe/src/test`.
- STM32 CZAR V1 host tests are in `docs/STM32_INTEGRATIONS/test_czar_protocol.c`.

Run Android tests:

```sh
gradle -p android testDebugUnitTest
```

Run STM32 protocol host tests from the repository root:

```sh
cc -std=c99 -Wall -Wextra -Werror \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/czar_protocol.c \
  docs/STM32_INTEGRATIONS/test_czar_protocol.c \
  -o /tmp/test_czar_protocol
/tmp/test_czar_protocol
```

## Hardware tests still required

- Sensor timestamp cadence and jitter under simultaneous sensor activation.
- Callback delivery-delay distribution.
- Ring-buffer overwrite and CSV queue-drop counters under sustained capture.
- Reconnect and USB stream integrity on the physical Android + STM32 pair.
- STM32 processing-time and failsafe behavior under realistic load.

## STM32 wheel-speed estimator host test

The age-qualified wheel-speed estimator is transport- and HAL-independent. Run it with the
existing encoder conversion primitive:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_encoder_math.c \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_speed_estimator.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_speed_estimator.c \
  -o /tmp/test_robot_wheel_speed_estimator
/tmp/test_robot_wheel_speed_estimator
```

Expected output: `ROBOT WHEEL SPEED ESTIMATOR tests: PASS`.

The tests cover startup without an edge, first-edge/no-period state, signed speed using an
externally inferred H-bridge direction, unknown direction while pulse activity exists, stale
edge rejection, the configured age boundary across TIM2 uint32 wrap, invalid arguments/config,
and inactive capture. The 100 ms age threshold is test data only; no production timeout is
commissioned by this test.


## STM32 wheel direction tracker host test

The direction tracker qualifies the sign inferred from the single-channel encoder. It returns a
nonzero sign only when the latest applied H-bridge direction transition is strictly earlier than
the pulse interval represented by the last captured edge and period. Transitions inside that
interval, transitions after its ending edge, coast/unknown direction, and pulse intervals above
the unambiguous half-range are rejected.

Run:

```sh
cc -std=c99 -Wall -Wextra -Werror -pedantic \
  -Iintegrations/STM32_firmware/STM32F405_USB_CDC/Core/Inc \
  integrations/STM32_firmware/STM32F405_USB_CDC/Core/Src/robot_wheel_direction_tracker.c \
  docs/STM32_INTEGRATIONS/test_robot_wheel_direction_tracker.c \
  -o /tmp/test_robot_wheel_direction_tracker
/tmp/test_robot_wheel_direction_tracker
```

Expected output: `ROBOT WHEEL DIRECTION TRACKER tests: PASS`.

This is a portable primitive for the vacuum-platform adapter. It is not yet called by the
adapter or firmware runtime; no motor output behavior is changed by this module.
