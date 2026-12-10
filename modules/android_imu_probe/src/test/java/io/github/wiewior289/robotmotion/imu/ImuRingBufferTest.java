package io.github.wiewior289.robotmotion.imu;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertSame;

import org.junit.Test;

public class ImuRingBufferTest {
    private ImuSample sample(long timestamp) {
        return new ImuSample(1, "accel", "vendor", 3,
                timestamp, timestamp, new float[]{1.0f, 2.0f, 3.0f});
    }

    @Test
    public void snapshotIsOldestToNewestAfterWraparound() {
        ImuRingBuffer ring = new ImuRingBuffer(3);
        ImuSample one = sample(1);
        ImuSample two = sample(2);
        ImuSample three = sample(3);
        ImuSample four = sample(4);

        ring.add(one);
        ring.add(two);
        ring.add(three);
        ring.add(four);

        assertEquals(3, ring.size());
        assertEquals(1L, ring.getOverwrittenCount());
        assertSame(two, ring.snapshot().get(0));
        assertSame(three, ring.snapshot().get(1));
        assertSame(four, ring.latest());
    }

    @Test
    public void sampleValuesAreDefensivelyCopied() {
        float[] source = new float[]{1.0f, 2.0f, 3.0f};
        ImuSample sample = new ImuSample(1, "accel", "vendor", 3,
                10L, 11L, source);
        source[0] = 99.0f;
        float[] copy = sample.getValues();
        copy[1] = 99.0f;

        assertEquals(1.0f, sample.getValue(0), 0.0f);
        assertEquals(2.0f, sample.getValue(1), 0.0f);
        assertEquals(1L, sample.getDeliveryDelayNs());
    }
}
