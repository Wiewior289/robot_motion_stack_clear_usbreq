package com.example.stm32usbprobe;

/**
 * Monotonic local identity for one Android USB transport lifetime.
 * It is deliberately separate from the on-wire CZAR SESSION_ID.
 */
final class UsbTransportGeneration {
    private long current;
    private boolean connected;

    synchronized long begin() {
        current++;
        connected = true;
        return current;
    }

    synchronized long invalidate() {
        current++;
        connected = false;
        return current;
    }

    synchronized boolean isCurrent(long candidate) {
        return connected && candidate == current;
    }

    synchronized long current() {
        return current;
    }
}
