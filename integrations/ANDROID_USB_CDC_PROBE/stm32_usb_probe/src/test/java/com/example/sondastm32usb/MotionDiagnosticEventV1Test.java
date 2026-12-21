package com.example.stm32usbprobe;

import static org.junit.Assert.*;
import org.junit.Test;

public class MotionDiagnosticEventV1Test {
    @Test public void requestMatchesLiteralVector() {
        assertArrayEquals(hex("01 1B 00 00 04 00 00 00 44 33 22 11 08 00 00 00"),
                MotionDiagnosticEventV1.encodeRequest(0x11223344L, 8));
    }

    @Test public void decodesOneRecordAndPreservesUnsignedFields() {
        byte[] p = hex("01 1C 00 00 34 00 00 00 88 77 66 55 "
                + "44 33 22 11 01 00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 "
                + "01 00 00 00 78 56 34 12 05 00 02 00 07 00 00 00 "
                + "FF FF FF FF 02 00 00 00 03 00 00 00 04 00 00 00");
        MotionDiagnosticEventV1.Response r =
                MotionDiagnosticEventV1.decodeResponse(p, 0x11223344L, 8);
        assertEquals(0x55667788L, r.responseMessageId);
        assertEquals(1, r.records.size());
        MotionDiagnosticEventV1.Record e = r.records.get(0);
        assertEquals(1L, e.sequence);
        assertEquals(0x12345678L, e.timestampUs);
        assertEquals(5, e.eventCode);
        assertEquals(2, e.sourceId);
        assertEquals(7L, e.commandId);
        assertEquals(-1, e.arg0);
        assertEquals(2L, e.arg2);
    }

    @Test public void rejectsWrongReplyLengthCountAndReserved() {
        byte[] p = hex("01 1C 00 00 34 00 00 00 88 77 66 55 "
                + "44 33 22 11 01 00 00 00 01 00 00 00 00 00 00 00 01 00 00 00 "
                + "01 00 00 00 78 56 34 12 05 00 02 00 07 00 00 00 "
                + "FF FF FF FF 02 00 00 00 03 00 00 00 04 00 00 00");
        assertThrows(IllegalArgumentException.class,
                () -> MotionDiagnosticEventV1.decodeResponse(p, 2, 8));
        p[30] = 1;
        assertThrows(IllegalArgumentException.class,
                () -> MotionDiagnosticEventV1.decodeResponse(p, 0x11223344L, 8));
    }

    private static byte[] hex(String value) {
        String[] parts=value.trim().split("\\s+"); byte[] out=new byte[parts.length];
        for(int i=0;i<parts.length;i++) out[i]=(byte)Integer.parseInt(parts[i],16);
        return out;
    }
}
