package io.github.wiewior289.robotmotion.protocol;

import org.junit.Test;
import static org.junit.Assert.*;

public class BenchControlV1Test {
    @Test public void commandUsesAdditiveBenchTypeAndExactLayout() {
        byte[] wire = BenchControlV1.encodeCommand(
                new BenchControlV1.Command(0x11223344, 0x55667788,
                        BenchControlV1.OP_ARM));
        assertEquals(24, wire.length);
        assertEquals(0x19, wire[1] & 0xFF);
        assertEquals(12, wire[4] & 0xFF);
        assertEquals(0x88, wire[12] & 0xFF);
        assertArrayEquals(new byte[] {
                0x01,0x19,0,0,0x0C,0,0,0,0x44,0x33,0x22,0x11,
                (byte)0x88,0x77,0x66,0x55,0x01,0,0,0
        }, wire);
        BenchControlV1.Command decoded = BenchControlV1.decodeCommand(wire);
        assertEquals(0x11223344, decoded.messageId);
        assertEquals(0x55667788, decoded.requestId);
        assertEquals(BenchControlV1.OP_ARM, decoded.operation);
    }

    @Test public void responseCorrelationAndFaultFlagsRoundTrip() {
        byte[] wire = BenchControlV1.encodeResponse(new BenchControlV1.Response(
                9, 0x11223344, 0x55667788, BenchControlV1.OP_ARM,
                BenchControlV1.RESULT_REJECTED, BenchControlV1.STATE_SAFE_STANDBY,
                BenchControlV1.REASON_BAD_CONFIGURATION, 0, 0x80000000));
        BenchControlV1.Response decoded = BenchControlV1.decodeResponse(
                wire, 0x11223344, 0x55667788);
        assertEquals(BenchControlV1.REASON_BAD_CONFIGURATION, decoded.reasonCode);
        assertEquals(0x80000000, decoded.faultFlags);
        assertEquals(0x1A, wire[1] & 0xFF);
        assertArrayEquals(new byte[] {
                0x01,0x1A,0,0,0x14,0,0,0,9,0,0,0,
                0x44,0x33,0x22,0x11,(byte)0x88,0x77,0x66,0x55,
                0x01,0,0,0x04,0,0,0,0,0,0,0,(byte)0x80
        }, wire);
    }

    @Test(expected = IllegalArgumentException.class)
    public void requestRejectsNonzeroReservedBytes() {
        byte[] wire = BenchControlV1.encodeCommand(
                new BenchControlV1.Command(1, 2, BenchControlV1.OP_DISARM));
        wire[19] = 1;
        BenchControlV1.decodeCommand(wire);
    }

    @Test(expected = IllegalArgumentException.class)
    public void requestRejectsRearmRatherThanAliasingArm() {
        BenchControlV1.encodeCommand(new BenchControlV1.Command(1, 2, 3));
    }

    @Test(expected = IllegalArgumentException.class)
    public void responseRejectsWrongCorrelation() {
        byte[] wire = BenchControlV1.encodeResponse(new BenchControlV1.Response(
                9, 10, 11, BenchControlV1.OP_DISARM, BenchControlV1.RESULT_ACCEPTED,
                BenchControlV1.STATE_SAFE_STANDBY, BenchControlV1.REASON_NONE, 0, 0));
        BenchControlV1.decodeResponse(wire, 12, 11);
    }
}
