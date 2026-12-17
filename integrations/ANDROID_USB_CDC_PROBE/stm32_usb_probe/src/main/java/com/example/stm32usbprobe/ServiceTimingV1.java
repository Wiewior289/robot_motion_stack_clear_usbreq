package com.example.stm32usbprobe;

import java.util.Arrays;

/** Java codec for the additive ROBOT SERVICE TIMING V1 application messages. */
final class ServiceTimingV1 {
    static final int TYPE_REQUEST = 0x17;
    static final int TYPE_RESPONSE = 0x18;
    static final int OP_SNAPSHOT = 0x01;
    static final int OP_RESET = 0x02;
    static final int RESULT_OK = 0x00;
    static final int RESULT_RESET_SCHEDULED = 0x01;
    static final int RESPONSE_BODY_LENGTH = 32;
    static final int RESPONSE_LENGTH = 44;
    private static final int HEADER_LENGTH = 12;

    private ServiceTimingV1() { }

    static byte[] encodeRequest(long messageId, int operation) {
        if (operation != OP_SNAPSHOT && operation != OP_RESET) {
            throw new IllegalArgumentException("Unsupported service timing operation");
        }
        byte[] out = new byte[HEADER_LENGTH + 4];
        out[0] = 1;
        out[1] = (byte) TYPE_REQUEST;
        put16(out, 4, 4);
        put32(out, 8, messageId);
        out[12] = (byte) operation;
        return out;
    }

    static Snapshot decodeResponse(byte[] payload, long expectedMessageId, int expectedOperation) {
        if (payload == null || payload.length != RESPONSE_LENGTH) {
            throw new IllegalArgumentException("SERVICE_TIMING_RESPONSE must be exactly 44 bytes");
        }
        if ((payload[0] & 0xff) != 1 || (payload[1] & 0xff) != TYPE_RESPONSE
                || u16(payload, 2) != 0 || u16(payload, 4) != RESPONSE_BODY_LENGTH
                || u16(payload, 6) != 0) {
            throw new IllegalArgumentException("Invalid SERVICE_TIMING_RESPONSE header");
        }
        long replyTo = u32(payload, 12);
        int operation = payload[16] & 0xff;
        int result = payload[17] & 0xff;
        if (replyTo != (expectedMessageId & 0xffffffffL)) {
            throw new IllegalArgumentException("SERVICE_TIMING reply MESSAGE_ID mismatch");
        }
        if (operation != expectedOperation) {
            throw new IllegalArgumentException("SERVICE_TIMING operation mismatch");
        }
        if (u16(payload, 18) != 0) {
            throw new IllegalArgumentException("SERVICE_TIMING reserved field is nonzero");
        }
        if ((operation == OP_SNAPSHOT && result != RESULT_OK)
                || (operation == OP_RESET && result != RESULT_RESET_SCHEDULED)) {
            throw new IllegalArgumentException("Unexpected SERVICE_TIMING result");
        }
        return new Snapshot(u32(payload, 8), u32(payload, 20), u32(payload, 24),
                u32(payload, 28), u32(payload, 32), u32(payload, 36), u32(payload, 40),
                operation, result, replyTo);
    }

    static final class Snapshot {
        final long responseMessageId;
        final long sampleCount;
        final long lastExecutionUs;
        final long maxExecutionUs;
        final long lastEntryIntervalUs;
        final long maxEntryIntervalUs;
        final long invalidCallCount;
        final int operation;
        final int result;
        final long inReplyToMessageId;

        Snapshot(long responseMessageId, long sampleCount, long lastExecutionUs,
                 long maxExecutionUs, long lastEntryIntervalUs, long maxEntryIntervalUs,
                 long invalidCallCount, int operation, int result, long inReplyToMessageId) {
            this.responseMessageId = responseMessageId;
            this.sampleCount = sampleCount;
            this.lastExecutionUs = lastExecutionUs;
            this.maxExecutionUs = maxExecutionUs;
            this.lastEntryIntervalUs = lastEntryIntervalUs;
            this.maxEntryIntervalUs = maxEntryIntervalUs;
            this.invalidCallCount = invalidCallCount;
            this.operation = operation;
            this.result = result;
            this.inReplyToMessageId = inReplyToMessageId;
        }

        String toCsv() {
            return "reply_to=" + inReplyToMessageId + ";operation=" + operation
                    + ";result=" + result + ";sample_count=" + sampleCount
                    + ";last_execution_us=" + lastExecutionUs
                    + ";max_execution_us=" + maxExecutionUs
                    + ";last_entry_interval_us=" + lastEntryIntervalUs
                    + ";max_entry_interval_us=" + maxEntryIntervalUs
                    + ";invalid_call_count=" + invalidCallCount;
        }
    }

    private static int u16(byte[] data, int offset) {
        return (data[offset] & 0xff) | ((data[offset + 1] & 0xff) << 8);
    }

    private static long u32(byte[] data, int offset) {
        return (data[offset] & 0xffL) | ((data[offset + 1] & 0xffL) << 8)
                | ((data[offset + 2] & 0xffL) << 16)
                | ((data[offset + 3] & 0xffL) << 24);
    }

    private static void put16(byte[] data, int offset, int value) {
        data[offset] = (byte) value;
        data[offset + 1] = (byte) (value >>> 8);
    }

    private static void put32(byte[] data, int offset, long value) {
        for (int i = 0; i < 4; i++) data[offset + i] = (byte) (value >>> (8 * i));
    }
}
