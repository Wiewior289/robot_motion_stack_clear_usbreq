package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import org.junit.Test;

public class ServiceTimingV1Test {
    @Test public void requestMatchesLiteralSnapshotVector() {
        assertArrayEquals(hex("01 17 00 00 04 00 00 00 44 33 22 11 01 00 00 00"),
                ServiceTimingV1.encodeRequest(0x11223344L, ServiceTimingV1.OP_SNAPSHOT));
    }

    @Test public void responseDecodesLiteralGoldenVector() {
        byte[] payload = hex("01 18 00 00 20 00 00 00 88 77 66 55 "
                + "44 33 22 11 01 00 00 00 "
                + "04 03 02 01 44 33 22 11 88 77 66 55 "
                + "CC BB AA 99 00 FF EE DD 0D 0C 0B 0A");
        ServiceTimingV1.Snapshot s = ServiceTimingV1.decodeResponse(
                payload, 0x11223344L, ServiceTimingV1.OP_SNAPSHOT);
        assertEquals(0x55667788L, s.responseMessageId);
        assertEquals(0x01020304L, s.sampleCount);
        assertEquals(0x11223344L, s.lastExecutionUs);
        assertEquals(0x55667788L, s.maxExecutionUs);
        assertEquals(0x99AABBCCL, s.lastEntryIntervalUs);
        assertEquals(0xDDEEFF00L, s.maxEntryIntervalUs);
        assertEquals(0x0A0B0C0DL, s.invalidCallCount);
    }

    @Test public void resetRequiresResetScheduledResult() {
        byte[] payload = hex("01 18 00 00 20 00 00 00 01 00 00 00 "
                + "22 00 00 00 02 01 00 00 "
                + "00 00 00 00 00 00 00 00 00 00 00 00 "
                + "00 00 00 00 00 00 00 00 00 00 00 00");
        ServiceTimingV1.Snapshot s = ServiceTimingV1.decodeResponse(
                payload, 0x22, ServiceTimingV1.OP_RESET);
        assertEquals(ServiceTimingV1.RESULT_RESET_SCHEDULED, s.result);
    }

    @Test public void rejectsWrongReplyIdAndReservedBytes() {
        byte[] payload = hex("01 18 00 00 20 00 00 00 88 77 66 55 "
                + "44 33 22 11 01 00 00 00 "
                + "04 03 02 01 44 33 22 11 88 77 66 55 "
                + "CC BB AA 99 00 FF EE DD 0D 0C 0B 0A");
        assertThrows(IllegalArgumentException.class,
                () -> ServiceTimingV1.decodeResponse(payload, 0, ServiceTimingV1.OP_SNAPSHOT));
        payload[18] = 1;
        assertThrows(IllegalArgumentException.class,
                () -> ServiceTimingV1.decodeResponse(payload, 0x11223344L, ServiceTimingV1.OP_SNAPSHOT));
    }

    private static byte[] hex(String value) {
        String[] parts = value.trim().split("\\s+");
        byte[] out = new byte[parts.length];
        for (int i = 0; i < parts.length; i++) out[i] = (byte) Integer.parseInt(parts[i], 16);
        return out;
    }
}
