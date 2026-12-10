package io.github.wiewior289.robotmotion.imu;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

public class MovingAverageFilterTest {
    @Test
    public void averageUsesOnlyLatestWindowAndPreservesTimeSpan() {
        MovingAverageFilter filter = new MovingAverageFilter(3);
        filter.add(100L, 1.0f, 10.0f, -1.0f);
        filter.add(200L, 2.0f, 20.0f, -2.0f);
        filter.add(300L, 3.0f, 30.0f, -3.0f);
        MovingAverageFilter.Result result =
                filter.add(400L, 4.0f, 40.0f, -4.0f);

        assertEquals(3, result.getSampleCount());
        assertEquals(3.0f, result.getX(), 0.0001f);
        assertEquals(30.0f, result.getY(), 0.0001f);
        assertEquals(-3.0f, result.getZ(), 0.0001f);
        assertEquals(200L, result.getWindowStartTimestampNs());
        assertEquals(400L, result.getWindowEndTimestampNs());
        assertEquals(200L, result.getWindowSpanNs());
    }

    @Test
    public void resetEmptiesFilter() {
        MovingAverageFilter filter = new MovingAverageFilter(8);
        filter.add(100L, 1.0f, 2.0f, 3.0f);
        filter.reset();
        assertEquals(null, filter.snapshot());
    }
}
