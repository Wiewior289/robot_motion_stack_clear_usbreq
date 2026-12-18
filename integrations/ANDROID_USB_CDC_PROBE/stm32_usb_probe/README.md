# STM32 USB Probe

Android USB Host diagnostic and IMU streaming application for the STM32 robot-controller link. It captures Exynos IMU samples, sends bounded batches over CZAR V1, negotiates temporary detector configuration, and records STM32 V1/V2 results and timing to CSV.

## Scope

- Enumerates attached USB devices without a VID/PID allowlist and filters for CDC ACM (class 02, subclass 02).
- Logs VID/PID, device class, configuration/interface tuples and endpoint inventory.
- Reads each candidate Configuration descriptor with a standard GET_DESCRIPTOR request.
- Validates the CDC Header, ACM and optional Union functional descriptors. The Union association is preferred; a missing Union is accepted only when one unambiguous CDC Data bulk IN/OUT interface exists.
- Validates the CDC Data interface tuple (0A/00/00), maps the control/data interface pair, and rejects ambiguous functions instead of claiming an arbitrary bulk interface.
- Requests Android USB Host permission, opens the device, claims only the selected CDC ACM control/data interfaces with force enabled, selects the data alternate setting and asserts DTR/RTS.
- Keeps the UsbDeviceConnection, interface claims and endpoint ownership inside a bound/started ImuUsbService with connectedDevice foreground type.
- Runs Bulk IN on a service-owned RX worker. The existing single IMU/CZAR TX worker remains the only writer and submits Bulk OUT through the service-owned transport.
- Uses independent RX/TX locks and drains active endpoint operations before releasing interfaces and closing the USB connection.
- Handles USB attach/detach while the service is alive, retries discovery after attach, and retains the USB session independently of Activity recreation.
- Shows an ongoing high-importance notification while connected and holds a PARTIAL_WAKE_LOCK only for the active USB session.
- Contains no CDC-ECM Ethernet packet-filter request, DHCP, network-interface or Tailscale behavior; those belong to the separate Bridge application.
- Implements CZAR V1 request encoding, incremental response decoding, CRC validation,
  session/sequence matching and RTT measurement.
- Keeps diagnostic payload echo verification outside generic CZAR response validation.
- Provides a stop-and-wait payload-size sweep for 1, 16, 32, 63, 64, 65, 128, 256, 512, 1024 and 2048-byte payloads.

## Integrated bench tabs and recording

The Activity now has two top-level tabs:

- `LINK`: the existing physical IMU -> CZAR V1 -> STM32 capture/configuration/diagnostic path.
- `TESTS / LOCAL`: local capture and deterministic synthetic IMU profiles.

The local controls are deliberately independent of USB:

- `CAPTURE REAL IMU / LOCAL CSV` records Android SensorManager events without requiring or opening a CDC transaction.
- `RUN LOCAL SYNTHETIC` profiles (`STATIONARY`, `SMOOTH_TILT`, `DIRECTIONAL_SWEEP`, `IMPULSE`, `MIXED`) inject deterministic, explicitly synthetic samples into the same bounded sample queue and batch collector used by SensorManager.
- Local-only batches are recorded as `LOCAL_BATCH_READY`; they are not submitted to the USB TX scheduler.

The `RUN USB END-TO-END` variants inject the same synthetic profiles into the existing live capture pipeline. They use the existing bounded batch queue, one TX owner, CZAR stop-and-wait transaction and STM32 response decoder. The normal HEARTBEAT producer remains active. The test tab also exposes the existing P0 MOTION STOP request and a zero-velocity SET_MOTION request (0 mm/s, 0 mrad/s, 500 ms lease). These validate command scheduling/transport/correlation only. The current firmware dispatcher is fail-closed and may return `REJECTED_BAD_STATE`; neither control is evidence of physical motion or a qualified stop.

SERVICE TIMING V1 (`0x17/0x18`) now has an Android codec checked against the literal protocol vectors. SNAPSHOT and RESET are offered as one coalesced P2 diagnostic slot in the existing scheduler, below P0/P1 control and above IMU telemetry. The TX owner performs the CZAR request and response ACK. RESET returns the pre-reset snapshot and `RESET_SCHEDULED`; request SNAPSHOT again after its response ACK to verify the reset.

Session logging is bounded:

- RAM keeps the newest 8,192 CSV rows and exposes them through `VIEW LAST RAM BUFFER`.
- CSV rotates through eight segments of at most 16 MiB each (maximum approximately 128 MiB per session); segment names end in `_01.csv` through `_08.csv`.
- On wrap, the oldest segment is overwritten. This intentionally bounds disk use instead of allowing an accidental multi-gigabyte capture.
- CSV and RAM rows include the scenario/source markers. Synthetic samples are not labelled as physical sensor measurements.

The TESTS/LOCAL tab also provides automatic five-profile suites:

- `RUN FULL LOCAL SUITE (5 x 8 s)` executes STATIONARY, SMOOTH_TILT, DIRECTIONAL_SWEEP, IMPULSE and MIXED as separate local-only sessions.
- `RUN FULL USB SUITE (5 x 8 s)` executes the same synthetic profiles through the USB/CZAR/STM32 path. It requires an attached STM32, takes one SERVICE TIMING SNAPSHOT after each 8-second workload window, allows up to 3.5 seconds for that diagnostic transaction, then drains and closes the session.
- `CANCEL AUTOMATIC SUITE` stops after the active capture is drained. Each profile is recorded as a separate bounded CSV session with a shared suite ID, phase markers, counters and measured session duration. A suite-level `bench_suite_<run_id>.csv` aggregates Android counters and, for USB runs, the latest STM32 SERVICE TIMING snapshot for each profile.
- The USB suite does not request RESET automatically: snapshots are read-only and preserve the firmware timing window. A separate explicit RESET control remains available.

The suite is a deterministic workload sequence, not a physical robot-motion simulation. USB mode tests Android acquisition/generation, batching, scheduler arbitration, CZAR request/response and STM32 service timing. It does not activate motor outputs or make SET_MOTION succeed.

The traction-service DRY_RUN (synthetic encoder feedback + mock output sink) is not part of this Android change. The firmware does not yet call the traction service in its runtime path, and no PWM/L298N output is enabled. The app does not claim that traction dry-run or a production event/action table has been executed.

## CZAR V1

The wire format is frozen. All multi-byte fields are little-endian. CRC is CRC-32/ISO-HDLC over VERSION through the end of PAYLOAD, excluding MAGIC and the CRC field.

See the canonical repository contract at [protocol/CZAR_V1.md](../../../protocol/CZAR_V1.md). The Android implementation remains in `src/main/java/com/example/stm32usbprobe/CzarProtocol.java`; its unit tests remain in `src/test/java/com/example/sondastm32usb/CzarProtocolTest.java`.

The benchmark uses one outstanding request at a time. Generic CZAR response validation
checks frame CRC, VERSION, TYPE, SESSION_ID, SEQUENCE and known STATUS. The benchmark then
separately checks that STATUS=OK carries the synthetic request payload as an exact echo.
That echo requirement is not part of CZAR V1. A timeout aborts the sweep rather than
sending another request into an uncertain stream.

The application-level IMU_BATCH and MOTION_RESULT format is defined separately in
[protocol/ROBOT_MOTION_PAYLOAD_V1.md](../../../protocol/ROBOT_MOTION_PAYLOAD_V1.md).


## IMU capture and adaptive detector tuning

The app captures:
- Accelerometer uncalibrated at 100 Hz request period.
- Gyroscope uncalibrated at 100 Hz request period.
- Game Rotation Vector at 50 Hz request period.

Sensor callbacks only enqueue samples. A single TX worker owns all USB writes and
keeps stop-and-wait ordering; configuration commands are inserted between IMU
batches, never from a second USB writer.

When a capture session starts, Android creates a fresh CZAR SESSION_ID and performs:
1. `CONFIG_GET` (application type `0x30`) to read STM32 defaults/current config.
2. `CONFIG_SET` (application type `0x30`) to apply the selected test values and
   activate `BENCH_ADAPTIVE_V2`.
3. IMU_BATCH streaming begins only after the SET response is validated.

The tuning panel controls axis X/Y/Z residual thresholds, vector impact threshold,
tilt angle, baseline window, trigger confirmation samples, rearm stability samples,
and cooldown. Axis and impact rearm thresholds are currently set to 50% of their
corresponding activation thresholds by the Android UI. The STM32 validates all values
and returns the accepted `config_id`. Values are RAM-only; a new CZAR SESSION_ID
or MCU reset restores firmware defaults. A cable removal alone cannot be detected
as a new application session until Android reconnects and starts a fresh session.

Before a valid SET, firmware uses the frozen `MOTION_RESULT` V1 detector. After SET,
it uses the additive `MOTION_RESULT_V2` payload (`0x32`) with explicit `axis_id` and
STM32-generated `config_id` in every result.
The original CZAR V1 frame and frozen Robot Motion V1 payload remain unchanged.

The CSV contains `MOTION_RESULT` and `MOTION_RESULT_V2` rows, plus CONFIG GET/SET
acknowledgements in `LOG` detail rows. V2 payload and CSV detail include `axis_id`, `detector_id`
and the STM32-returned `config_id`. There is no live graph; the app displays the latest event and
transport counters. The offline `info/motion_analyzer.py` exactly replays V1 batches
and reports V2 event/axis/config metadata separately; V2 replay is intentionally
not claimed until the full configuration history is represented in the CSV.

This is a bench tuning tool, not a calibrated mower safety detector. Thresholds must
be tested against the actual sensor mounting and machine vibration before any safety
action is connected.

## Build and test

From the repository root, using JDK 17 and Gradle 9.6.0:

```sh
gradle -p android :usb_probe:testDebugUnitTest --no-daemon
gradle -p android :usb_probe:assembleDebug --no-daemon
adb install -r integrations/ANDROID_USB_CDC_PROBE/stm32_usb_probe/build/outputs/apk/debug/stm32_usb_probe-debug.apk
adb logcat -s STM32UsbProbe
```

## Hardware test

1. Flash STM32 firmware implementing the frozen CZAR V1 contract over USB Device CDC-ACM.
2. Connect the STM32 to the Android phone through a known-good OTG adapter and data cable.
3. Open the app. Grant notification permission (Android 13+) and USB device permission when prompted.
4. Confirm the persistent USB-session notification appears after the CDC ACM function is opened.
5. Inspect the log for CDC Header/ACM/Union descriptor checks, selected control/data interface numbers, alternate setting and Bulk IN/OUT endpoint addresses.
6. Confirm both interface claims, SET_INTERFACE and DTR/RTS complete successfully.
7. Run one 64-byte CZAR transaction. Confirm matching SESSION_ID/SEQUENCE, STATUS=OK and exact payload echo.
8. Repeat USB detach/attach while the service is alive. Confirm Bulk IN exits, interfaces are released, the notification is removed, and the next attach creates a fresh session.
9. Recreate or leave the Activity while connected. Confirm the USB session remains owned by the service and can be reopened by binding the Activity again.

USB transfer boundaries are not application-frame boundaries. The response decoder handles fragmented and concatenated byte streams and does not treat MAGIC inside a valid payload as a new frame.

The app contains the IMU/CZAR diagnostic path and Android-side HEARTBEAT, STOP and SET_MOTION request producers with bounded scheduling/response correlation. It does not yet contain the manual movement-control tab/UI, does not execute motor control, and does not implement STM32-local watchdog, interlock or physical safety behavior. The future motion UI must be a separate tab in this app and must reuse the existing USB service and single TX Owner.
