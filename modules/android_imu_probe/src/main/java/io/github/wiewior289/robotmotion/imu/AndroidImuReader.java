package io.github.wiewior289.robotmotion.imu;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentMap;

/** Android SensorManager adapter with a dedicated callback thread and per-sensor buffers. */
public final class AndroidImuReader implements SensorEventListener, AutoCloseable {
    public interface Listener {
        void onSample(ImuSample sample, MovingAverageFilter.Result filtered);
        void onSensorUnavailable(int sensorType);
        void onRegistrationFailed(int sensorType);
    }

    private final Object lifecycleLock = new Object();
    private final SensorManager sensorManager;
    private final Listener listener;
    private final int ringCapacity;
    private final int filterWindowSize;

    private final ConcurrentMap<Integer, ImuRingBuffer> buffers =
            new ConcurrentHashMap<>();
    private final ConcurrentMap<Integer, MovingAverageFilter> filters =
            new ConcurrentHashMap<>();
    private final Set<Integer> activeTypes = ConcurrentHashMap.newKeySet();
    private final List<Sensor> activeSensors = new ArrayList<>();

    private HandlerThread callbackThread;
    private Handler callbackHandler;
    private boolean closed;

    public AndroidImuReader(Context context, Listener listener,
                            int ringCapacity, int filterWindowSize) {
        if (context == null || listener == null) {
            throw new IllegalArgumentException("context and listener are required");
        }
        if (ringCapacity <= 0 || filterWindowSize <= 0) {
            throw new IllegalArgumentException("buffer and filter sizes must be > 0");
        }
        sensorManager = (SensorManager) context.getApplicationContext()
                .getSystemService(Context.SENSOR_SERVICE);
        if (sensorManager == null) {
            throw new IllegalStateException("SensorManager unavailable");
        }
        this.listener = listener;
        this.ringCapacity = ringCapacity;
        this.filterWindowSize = filterWindowSize;
    }

    public List<Sensor> getAvailableSensors() {
        return Collections.unmodifiableList(
                new ArrayList<>(sensorManager.getSensorList(Sensor.TYPE_ALL)));
    }

    /**
     * Registers each requested sensor on a dedicated HandlerThread.
     * Returns the number successfully registered.
     */
    public int start(List<SensorRequest> requests) {
        if (requests == null || requests.isEmpty()) {
            throw new IllegalArgumentException("at least one SensorRequest is required");
        }

        synchronized (lifecycleLock) {
            if (closed) {
                throw new IllegalStateException("reader is closed");
            }
            stopLocked();

            Set<Integer> requestedTypes = new HashSet<>();
            for (SensorRequest request : requests) {
                if (request == null || !requestedTypes.add(request.getSensorType())) {
                    throw new IllegalArgumentException("null or duplicate sensor request");
                }
            }

            callbackThread = new HandlerThread("RobotMotion-IMU");
            callbackThread.start();
            callbackHandler = new Handler(callbackThread.getLooper());

            for (SensorRequest request : requests) {
                Sensor sensor = sensorManager.getDefaultSensor(request.getSensorType());
                if (sensor == null) {
                    listener.onSensorUnavailable(request.getSensorType());
                    continue;
                }

                buffers.computeIfAbsent(request.getSensorType(),
                        key -> new ImuRingBuffer(ringCapacity));
                MovingAverageFilter filter = filters.computeIfAbsent(
                        request.getSensorType(),
                        key -> new MovingAverageFilter(filterWindowSize));
                filter.reset();

                boolean registered = sensorManager.registerListener(
                        this,
                        sensor,
                        request.getSamplingPeriodUs(),
                        request.getMaxReportLatencyUs(),
                        callbackHandler);

                if (registered) {
                    activeSensors.add(sensor);
                    activeTypes.add(request.getSensorType());
                } else {
                    listener.onRegistrationFailed(request.getSensorType());
                }
            }
            return activeSensors.size();
        }
    }

    public void stop() {
        synchronized (lifecycleLock) {
            stopLocked();
        }
    }

    private void stopLocked() {
        sensorManager.unregisterListener(this);
        activeTypes.clear();
        activeSensors.clear();

        if (callbackThread != null) {
            callbackThread.quitSafely();
            callbackThread = null;
            callbackHandler = null;
        }
    }

    public List<ImuSample> snapshot(int sensorType) {
        ImuRingBuffer buffer = buffers.get(sensorType);
        return buffer == null ? Collections.emptyList() : buffer.snapshot();
    }

    public ImuSample latest(int sensorType) {
        ImuRingBuffer buffer = buffers.get(sensorType);
        return buffer == null ? null : buffer.latest();
    }

    public long getOverwrittenCount(int sensorType) {
        ImuRingBuffer buffer = buffers.get(sensorType);
        return buffer == null ? 0L : buffer.getOverwrittenCount();
    }

    public Set<Integer> getActiveSensorTypes() {
        return Collections.unmodifiableSet(new HashSet<>(activeTypes));
    }

    private static boolean isThreeAxisPhysicalVectorSensor(int sensorType) {
        return sensorType == Sensor.TYPE_ACCELEROMETER
                || sensorType == Sensor.TYPE_ACCELEROMETER_UNCALIBRATED
                || sensorType == Sensor.TYPE_GYROSCOPE
                || sensorType == Sensor.TYPE_GYROSCOPE_UNCALIBRATED
                || sensorType == Sensor.TYPE_MAGNETIC_FIELD
                || sensorType == Sensor.TYPE_MAGNETIC_FIELD_UNCALIBRATED
                || sensorType == Sensor.TYPE_LINEAR_ACCELERATION
                || sensorType == Sensor.TYPE_GRAVITY;
    }

    @Override
    public void onSensorChanged(SensorEvent event) {
        if (event == null || event.sensor == null ||
                !activeTypes.contains(event.sensor.getType())) {
            return;
        }

        int sensorType = event.sensor.getType();
        long callbackTimestampNs = SystemClock.elapsedRealtimeNanos();
        ImuSample sample = new ImuSample(
                sensorType,
                event.sensor.getName(),
                event.sensor.getVendor(),
                event.accuracy,
                event.timestamp,
                callbackTimestampNs,
                event.values);

        ImuRingBuffer buffer = buffers.get(sensorType);
        if (buffer != null) {
            buffer.add(sample);
        }

        MovingAverageFilter.Result filtered = null;
        // Rotation-vector components encode orientation, not independent XYZ axes.
        // Keep those samples raw; averaging their first three components is not valid
        // quaternion/attitude filtering.
        if (event.values != null && event.values.length >= 3
                && isThreeAxisPhysicalVectorSensor(sensorType)) {
            MovingAverageFilter filter = filters.get(sensorType);
            if (filter != null) {
                filtered = filter.add(event.timestamp,
                        event.values[0], event.values[1], event.values[2]);
            }
        }
        listener.onSample(sample, filtered);
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
        // Accuracy is copied into each ImuSample from SensorEvent.
    }

    @Override
    public void close() {
        synchronized (lifecycleLock) {
            if (closed) {
                return;
            }
            stopLocked();
            closed = true;
        }
    }
}
