package com.example.stm32usbprobe;

/** Wrap-aware tracker for the nonzero u32 STM32 diagnostic record sequence. */
final class MotionDiagnosticSequenceTracker {
    private static final long MASK = 0xffffffffL;
    private boolean initialized;
    private long lastSequence;

    void reset() {
        initialized = false;
        lastSequence = 0L;
    }

    long accept(long sequence) {
        if (sequence < 1L || sequence > MASK) {
            throw new IllegalArgumentException("record sequence must be nonzero u32");
        }
        if (!initialized) {
            initialized = true;
            lastSequence = sequence;
            return 0L;
        }
        long expected = (lastSequence + 1L) & MASK;
        if (expected == 0L) expected = 1L;
        long gap = (sequence - expected) & MASK;
        if (gap > 0x7fffffffL) return 0L; // duplicate or stale/out-of-order record
        lastSequence = sequence;
        return gap;
    }
}
