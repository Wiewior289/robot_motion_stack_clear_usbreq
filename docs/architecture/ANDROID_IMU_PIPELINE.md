# Android IMU acquisition pipeline

Status: reusable Android IMU acquisition module and standalone Motion Probe diagnostic profile. The USB CDC application consumes this module through its own IMU batching/transport path; sensor behavior and timing remain workload/device dependent and must be measured on the target phone.

## Data path

```text
Android SensorManager
        |
        v
SensorEvent callback (dedicated HandlerThread)
        |
        +--> ImuSample (raw values + event timestamp + callback timestamp)
        |       |
        |       +--> per-sensor ImuRingBuffer
        |       |
        |       +--> MovingAverageFilter (physical XYZ sensor types only)
        |                    |
        |                    v
        +--------------> Listener
                             |
                             +--> CSV logger (bounded asynchronous queue)
                             +--> diagnostic UI
```

Raw and filtered streams are kept separately. The filter output is diagnostic data; it does not overwrite the raw sample and is not yet a robot control estimate.

## Time handling

Android documents `SensorEvent.timestamp` as event time in nanoseconds, monotonically increasing per sensor and using the same time base as `SystemClock.elapsedRealtimeNanos()`.

The module stores:
- `event_timestamp_ns`: the original SensorEvent timestamp;
- `callback_timestamp_ns`: elapsed-realtime time sampled when the callback is handled;
- `delivery_delay_ns`: callback timestamp minus event timestamp.

Compute sampling period and jitter from successive event timestamps of the same sensor. Callback delay is a separate diagnostic. It includes time after event timestamping and before callback handling, so do not label it pure sensor or USB latency.

Reference: [Android SensorEvent API](https://developer.android.com/reference/android/hardware/SensorEvent).

## Active logger profile (Exynos 9810)

The Motion Probe app uses only three channels confirmed in the Exynos 9810 inventory and capture logs:

| Sensor type | Requested period | Request rate | Role |
|---|---:|---:|---|
| Uncalibrated accelerometer | 10,000 us | 100 Hz | Raw acceleration plus Android-reported bias |
| Uncalibrated gyroscope | 10,000 us | 100 Hz | Raw angular velocity plus Android-reported bias |
| Game rotation vector | 20,000 us | 50 Hz | Orientation estimate without magnetometer heading reference |

Measured event cadence in earlier captures was approximately 10 ms for uncalibrated acceleration, 5 ms for uncalibrated gyroscope and 20 ms for the game rotation vector. These are observations from those runs, not guarantees for every workload or Android scheduling condition. The requested period is not the measured output rate; event timestamps remain authoritative.

The following channels are deliberately not requested by this control-oriented logger profile:

- calibrated accelerometer/gyroscope: duplicate streams when uncalibrated events already retain reported bias components;
- linear acceleration and gravity: derived/virtual channels that overlap with values to be derived or estimated from the raw IMU path;
- magnetic field and uncalibrated magnetic field: not currently required; heading use near motor currents and a steel chassis needs separate validation;
- rotation vector: omitted in favor of game rotation vector for the current profile;
- pressure: previously tested as too slow/noisy to act as a fast event trigger.

This does not remove support for these Android sensor types from the reusable `android_imu_probe` module. It only narrows the Motion Probe application's active capture profile. The on-screen inventory may still list every sensor exposed by `SensorManager`; only the three requests above are registered for capture.

## Buffer and filter

The first APK configuration uses:
- 2,048 raw samples per sensor ring buffer;
- an 8-sample rolling arithmetic mean for the first three values of physical three-axis sensors;
- zero requested batching latency.

The ring buffer stores raw samples in chronological order and counts overwrites. The filter is count-based, so its actual time span changes with event cadence. Each filtered result therefore includes its first and last event timestamps and the represented window span.

The game-rotation-vector values are captured raw and are not passed through the component-wise average. They encode orientation and are not independent Cartesian axes; averaging components is not a valid attitude estimator. Pressure and the separate rotation-vector stream are not requested by this logger profile. The game rotation vector is not an absolute compass heading; yaw drift remains possible.

Uncalibrated accelerometer and gyroscope events retain their full reported value arrays, including the extra bias components. Only the first three physical measurement components feed the diagnostic rolling mean. The game rotation vector remains raw.

This first filter is for noise/latency experiments only. It cannot remove sustained linear acceleration or recover gravity during arbitrary dynamic motion.

## CSV format

The APK writes to its app-specific external files directory under `imu/`. Each row contains raw values, event/callback timestamps, callback delay, accuracy, and the rolling-average result for the physical XYZ channels. Six raw-value columns preserve the uncalibrated accelerometer/gyroscope bias components; the game rotation vector is kept raw.

Retrieve logs with ADB, for example:

```sh
adb shell ls /sdcard/Android/data/io.github.wiewior289.robotmotion.motionprobe/files/imu/
adb pull /sdcard/Android/data/io.github.wiewior289.robotmotion.motionprobe/files/imu/
```

## Deliberately deferred

- Sensor fusion / quaternion estimator.
- Calibration and bias compensation.
- Pressure-to-altitude conversion.
- Resampling and synchronization between sensors with different rates.
- This standalone Motion Probe application remains a sensor capture/CSV tool and does not
  own the USB CDC control path. ROBOT MOTION payload V1 Java/C codecs and the separate
  ANDROID_USB_CDC_PROBE -> STM32 CZAR/IMU diagnostic integration are implemented.
- This module deliberately has no CZAR or USB transport dependency; see
  `../../contracts/ANDROID_STM32_TRANSPORT_AND_SESSION_2026-12-20.md` for the integrated path.
- JNI/NDK. Current acquisition and initial filtering are Java-only.
