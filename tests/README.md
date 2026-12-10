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
