package io.github.wiewior289.robotmotion.imu;

/**
 * Count-based rolling mean for the first three components of a vector sample.
 * Timestamps are retained so the real time span of the window can be measured.
 */
public final class MovingAverageFilter {
    public static final class Result {
        private final int sampleCount;
        private final long windowStartTimestampNs;
        private final long windowEndTimestampNs;
        private final float x;
        private final float y;
        private final float z;

        private Result(int sampleCount, long startNs, long endNs,
                       float x, float y, float z) {
            this.sampleCount = sampleCount;
            this.windowStartTimestampNs = startNs;
            this.windowEndTimestampNs = endNs;
            this.x = x;
            this.y = y;
            this.z = z;
        }

        public int getSampleCount() { return sampleCount; }
        public long getWindowStartTimestampNs() { return windowStartTimestampNs; }
        public long getWindowEndTimestampNs() { return windowEndTimestampNs; }
        public long getWindowSpanNs() {
            return windowEndTimestampNs >= windowStartTimestampNs
                    ? windowEndTimestampNs - windowStartTimestampNs : -1L;
        }
        public float getX() { return x; }
        public float getY() { return y; }
        public float getZ() { return z; }
    }

    private final float[][] vectors;
    private final long[] timestamps;
    private final float[] sums = new float[3];
    private int nextWriteIndex;
    private int size;

    public MovingAverageFilter(int windowSize) {
        if (windowSize <= 0) {
            throw new IllegalArgumentException("windowSize must be > 0");
        }
        vectors = new float[windowSize][3];
        timestamps = new long[windowSize];
    }

    public synchronized Result add(long timestampNs, float x, float y, float z) {
        if (size == vectors.length) {
            sums[0] -= vectors[nextWriteIndex][0];
            sums[1] -= vectors[nextWriteIndex][1];
            sums[2] -= vectors[nextWriteIndex][2];
        } else {
            size++;
        }

        vectors[nextWriteIndex][0] = x;
        vectors[nextWriteIndex][1] = y;
        vectors[nextWriteIndex][2] = z;
        timestamps[nextWriteIndex] = timestampNs;

        sums[0] += x;
        sums[1] += y;
        sums[2] += z;

        nextWriteIndex = (nextWriteIndex + 1) % vectors.length;

        int firstIndex = (nextWriteIndex - size + vectors.length) % vectors.length;
        int lastIndex = (nextWriteIndex - 1 + vectors.length) % vectors.length;
        float divisor = size;
        return new Result(size, timestamps[firstIndex], timestamps[lastIndex],
                sums[0] / divisor, sums[1] / divisor, sums[2] / divisor);
    }

    public synchronized Result snapshot() {
        if (size == 0) {
            return null;
        }
        int firstIndex = (nextWriteIndex - size + vectors.length) % vectors.length;
        int lastIndex = (nextWriteIndex - 1 + vectors.length) % vectors.length;
        float divisor = size;
        return new Result(size, timestamps[firstIndex], timestamps[lastIndex],
                sums[0] / divisor, sums[1] / divisor, sums[2] / divisor);
    }

    public synchronized void reset() {
        for (int i = 0; i < vectors.length; i++) {
            vectors[i][0] = 0.0f;
            vectors[i][1] = 0.0f;
            vectors[i][2] = 0.0f;
            timestamps[i] = 0L;
        }
        sums[0] = sums[1] = sums[2] = 0.0f;
        nextWriteIndex = 0;
        size = 0;
    }

    public int getWindowSize() {
        return vectors.length;
    }
}
