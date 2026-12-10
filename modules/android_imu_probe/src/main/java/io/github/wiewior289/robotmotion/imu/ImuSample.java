package io.github.wiewior289.robotmotion.imu;

import java.util.Arrays;

/** Immutable copy of one Android SensorEvent. */
public final class ImuSample {
    private final int sensorType;
    private final String sensorName;
    private final String vendor;
    private final int accuracy;
    private final long eventTimestampNs;
    private final long callbackTimestampNs;
    private final float[] values;

    public ImuSample(
            int sensorType,
            String sensorName,
            String vendor,
            int accuracy,
            long eventTimestampNs,
            long callbackTimestampNs,
            float[] values) {
        if (values == null) {
            throw new IllegalArgumentException("values must not be null");
        }
        this.sensorType = sensorType;
        this.sensorName = sensorName == null ? "" : sensorName;
        this.vendor = vendor == null ? "" : vendor;
        this.accuracy = accuracy;
        this.eventTimestampNs = eventTimestampNs;
        this.callbackTimestampNs = callbackTimestampNs;
        this.values = Arrays.copyOf(values, values.length);
    }

    public int getSensorType() { return sensorType; }
    public String getSensorName() { return sensorName; }
    public String getVendor() { return vendor; }
    public int getAccuracy() { return accuracy; }
    public long getEventTimestampNs() { return eventTimestampNs; }
    public long getCallbackTimestampNs() { return callbackTimestampNs; }
    public int getValueCount() { return values.length; }

    public float getValue(int index) {
        return values[index];
    }

    public float[] getValues() {
        return Arrays.copyOf(values, values.length);
    }

    /** Returns -1 if the callback timestamp precedes the event timestamp. */
    public long getDeliveryDelayNs() {
        return callbackTimestampNs >= eventTimestampNs
                ? callbackTimestampNs - eventTimestampNs
                : -1L;
    }
}
