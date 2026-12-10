package io.github.wiewior289.robotmotion.imu;

/** Per-sensor sampling request. Android may clamp or batch the effective rate. */
public final class SensorRequest {
    private final int sensorType;
    private final int samplingPeriodUs;
    private final int maxReportLatencyUs;

    public SensorRequest(int sensorType, int samplingPeriodUs, int maxReportLatencyUs) {
        if (samplingPeriodUs <= 0) {
            throw new IllegalArgumentException("samplingPeriodUs must be > 0");
        }
        if (maxReportLatencyUs < 0) {
            throw new IllegalArgumentException("maxReportLatencyUs must be >= 0");
        }
        this.sensorType = sensorType;
        this.samplingPeriodUs = samplingPeriodUs;
        this.maxReportLatencyUs = maxReportLatencyUs;
    }

    public int getSensorType() { return sensorType; }
    public int getSamplingPeriodUs() { return samplingPeriodUs; }
    public int getMaxReportLatencyUs() { return maxReportLatencyUs; }
}
