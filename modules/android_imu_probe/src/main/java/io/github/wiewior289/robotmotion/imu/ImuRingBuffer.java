package io.github.wiewior289.robotmotion.imu;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/** Fixed-capacity chronological ring buffer. Each instance is intended for one sensor type. */
public final class ImuRingBuffer {
    private final ImuSample[] samples;
    private int nextWriteIndex;
    private int size;
    private long overwrittenCount;

    public ImuRingBuffer(int capacity) {
        if (capacity <= 0) {
            throw new IllegalArgumentException("capacity must be > 0");
        }
        samples = new ImuSample[capacity];
    }

    public synchronized void add(ImuSample sample) {
        if (sample == null) {
            throw new IllegalArgumentException("sample must not be null");
        }
        if (size == samples.length) {
            overwrittenCount++;
        } else {
            size++;
        }
        samples[nextWriteIndex] = sample;
        nextWriteIndex = (nextWriteIndex + 1) % samples.length;
    }

    /** Returns a detached, oldest-to-newest snapshot. */
    public synchronized List<ImuSample> snapshot() {
        List<ImuSample> result = new ArrayList<>(size);
        int first = (nextWriteIndex - size + samples.length) % samples.length;
        for (int i = 0; i < size; i++) {
            result.add(samples[(first + i) % samples.length]);
        }
        return Collections.unmodifiableList(result);
    }

    public synchronized ImuSample latest() {
        if (size == 0) {
            return null;
        }
        int index = (nextWriteIndex - 1 + samples.length) % samples.length;
        return samples[index];
    }

    public synchronized int size() { return size; }
    public int capacity() { return samples.length; }

    public synchronized long getOverwrittenCount() {
        return overwrittenCount;
    }

    public synchronized void clear() {
        for (int i = 0; i < samples.length; i++) {
            samples[i] = null;
        }
        nextWriteIndex = 0;
        size = 0;
    }
}
