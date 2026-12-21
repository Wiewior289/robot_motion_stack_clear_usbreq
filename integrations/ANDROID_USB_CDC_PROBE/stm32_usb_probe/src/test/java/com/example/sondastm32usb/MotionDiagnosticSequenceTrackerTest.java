package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import org.junit.Test;

public class MotionDiagnosticSequenceTrackerTest {
    @Test public void countsMissingRecordsAndIgnoresDuplicateOrStaleRecords() {
        MotionDiagnosticSequenceTracker tracker = new MotionDiagnosticSequenceTracker();
        assertEquals(0L, tracker.accept(10L));
        assertEquals(0L, tracker.accept(11L));
        assertEquals(2L, tracker.accept(14L));
        assertEquals(0L, tracker.accept(14L));
        assertEquals(0L, tracker.accept(13L));
        assertEquals(0L, tracker.accept(15L));
    }

    @Test public void wrapsFromMaximumU32ToOneWithoutFalseGap() {
        MotionDiagnosticSequenceTracker tracker = new MotionDiagnosticSequenceTracker();
        assertEquals(0L, tracker.accept(0xfffffffeL));
        assertEquals(0L, tracker.accept(0xffffffffL));
        assertEquals(0L, tracker.accept(1L));
        assertEquals(2L, tracker.accept(4L));
    }

    @Test public void resetStartsANewCaptureWindow() {
        MotionDiagnosticSequenceTracker tracker = new MotionDiagnosticSequenceTracker();
        assertEquals(0L, tracker.accept(100L));
        tracker.reset();
        assertEquals(0L, tracker.accept(900L));
    }
}
