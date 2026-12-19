package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import org.junit.Test;

public class UsbTransportGenerationTest {
    @Test public void beginCreatesNewConnectedGeneration() {
        UsbTransportGeneration gate = new UsbTransportGeneration();
        long first = gate.begin();
        long second = gate.begin();
        assertTrue(second > first);
        assertFalse(gate.isCurrent(first));
        assertTrue(gate.isCurrent(second));
    }

    @Test public void invalidationRejectsLateCallbacks() {
        UsbTransportGeneration gate = new UsbTransportGeneration();
        long old = gate.begin();
        long disconnected = gate.invalidate();
        assertTrue(disconnected > old);
        assertFalse(gate.isCurrent(old));
        long fresh = gate.begin();
        assertTrue(fresh > disconnected);
        assertFalse(gate.isCurrent(old));
        assertTrue(gate.isCurrent(fresh));
    }

    @Test public void decoderMustNotCarryPartialFrameAcrossGeneration() {
        UsbTransportGeneration gate = new UsbTransportGeneration();
        CzarProtocol.StreamDecoder decoder = new CzarProtocol.StreamDecoder();
        long old = gate.begin();
        byte[] frame = response(0x1234, 7);
        assertTrue(decoder.feed(frame, 0, 3).isEmpty());
        gate.invalidate();
        decoder.reset();
        long fresh = gate.begin();
        assertFalse(gate.isCurrent(old));
        assertTrue(gate.isCurrent(fresh));
        assertTrue(decoder.feed(frame, 3, frame.length - 3).isEmpty());
    }

    private static byte[] response(int session, int sequence) {
        byte[] payload = new byte[] {1};
        int crcOffset = 26;
        byte[] frame = new byte[30];
        System.arraycopy(CzarProtocol.MAGIC, 0, frame, 0, 4);
        frame[4] = 1; frame[5] = 2;
        put32(frame, 6, session); put32(frame, 10, sequence);
        frame[14] = 1; frame[15] = 0;
        put32(frame, 16, 1); put32(frame, 20, 2);
        frame[24] = 0; frame[25] = payload[0];
        put32(frame, crcOffset, (int) CzarProtocol.crc32(frame, 4, 22));
        return frame;
    }

    private static void put32(byte[] out, int offset, int value) {
        for (int i = 0; i < 4; i++) out[offset + i] = (byte)(value >>> (8 * i));
    }
}
