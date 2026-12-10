# Exynos 9810 sensor inventory from repository logs

Source evidence is retained unchanged under `info/`.

## Sensors identified in info/imu.txt

The captured `dumpsys sensorservice` and `termux-sensor -l` output lists, among others:

- LSM6DSL accelerometer and gyroscope;
- uncalibrated accelerometer and gyroscope;
- AK09916C magnetic-field sensor and uncalibrated magnetic sensor;
- LPS22H barometer;
- Samsung rotation-vector and game-rotation-vector sensors;
- gravity and linear-acceleration sensors;
- additional Samsung gesture/activity sensors.

The sensor-service dump reports maximum rates of 500 Hz for the accelerometer and gyroscope, 100 Hz for the magnetic-field sensor and 10 Hz for the pressure sensor. These are reported sensor capabilities, not proof that an application will receive those rates under load.

## Barometer observations

- `info/imu_barometr.txt` contains manually labelled 0 mm, 100 mm and 200 mm bench positions with LPS22H pressure values.
- `info/imu_barometr_2.txt` describes a run that began about 200 mm above the table and was moved to the table shortly after capture started.
- These terminal captures do not provide a reliable per-sample monotonic timestamp alongside each pressure value. They are useful for identifying the sensor and seeing pressure variation, but not sufficient for a calibrated height model or dynamic-response estimate.

The APK therefore records the Android pressure sensor as raw pressure values. It does not claim to output altitude.

## Next measurement

On the target handset, capture all requested streams at once and calculate per-sensor:
- event timestamp delta: min/mean/median/p95/max;
- event-rate distribution;
- callback delivery-delay distribution;
- ring-buffer overwrite count;
- CSV queue drop count.

Repeat with screen state, CPU load and device temperature noted. Do not compare requested sample periods as though they were measured output periods.
