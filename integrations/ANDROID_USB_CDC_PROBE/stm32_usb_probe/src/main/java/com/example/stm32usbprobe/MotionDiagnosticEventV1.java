package com.example.stm32usbprobe;

import java.util.ArrayList;
import java.util.List;

/** Strict Java codec for MOTION_DIAGNOSTIC_EVENT_CHANNEL_V1. */
final class MotionDiagnosticEventV1 {
    static final int TYPE_REQUEST = 0x1B;
    static final int TYPE_RESPONSE = 0x1C;
    static final int MAX_RECORDS = 8;
    private static final int HEADER = 12;
    private static final int RESPONSE_HEADER = 20;
    private static final int RECORD_SIZE = 32;

    private MotionDiagnosticEventV1() { }

    static byte[] encodeRequest(long messageId, int maxRecords) {
        if (maxRecords < 1 || maxRecords > MAX_RECORDS) {
            throw new IllegalArgumentException("MAX_RECORDS must be 1..8");
        }
        byte[] out = new byte[HEADER + 4];
        out[0] = 1;
        out[1] = (byte) TYPE_REQUEST;
        put16(out, 4, 4);
        put32(out, 8, messageId);
        out[12] = (byte) maxRecords;
        return out;
    }

    static Response decodeResponse(byte[] payload, long expectedMessageId, int requestedMax) {
        if (payload == null || requestedMax < 1 || requestedMax > MAX_RECORDS
                || payload.length < HEADER + RESPONSE_HEADER) {
            throw new IllegalArgumentException("Invalid diagnostic response length/request");
        }
        if ((payload[0] & 0xff) != 1 || (payload[1] & 0xff) != TYPE_RESPONSE
                || u16(payload, 2) != 0 || u16(payload, 6) != 0) {
            throw new IllegalArgumentException("Invalid diagnostic response header");
        }
        int bodyLength = u16(payload, 4);
        if (bodyLength != payload.length - HEADER || bodyLength < RESPONSE_HEADER) {
            throw new IllegalArgumentException("Diagnostic body length mismatch");
        }
        long responseId = u32(payload, 8);
        long replyTo = u32(payload, 12);
        long first = u32(payload, 16);
        long last = u32(payload, 20);
        long drops = u32(payload, 24);
        int count = payload[28] & 0xff;
        int flags = payload[29] & 0xff;
        if (replyTo != (expectedMessageId & 0xffffffffL)) {
            throw new IllegalArgumentException("Diagnostic reply MESSAGE_ID mismatch");
        }
        if (count > requestedMax || count > MAX_RECORDS
                || bodyLength != RESPONSE_HEADER + count * RECORD_SIZE
                || (flags & ~1) != 0 || u16(payload, 30) != 0) {
            throw new IllegalArgumentException("Invalid diagnostic count/flags/reserved/length");
        }
        List<Record> records = new ArrayList<>(count);
        int offset = HEADER + RESPONSE_HEADER;
        for (int i = 0; i < count; i++, offset += RECORD_SIZE) {
            int eventFlags = payload[offset + 11] & 0xff;
            if ((eventFlags & ~3) != 0) throw new IllegalArgumentException("Reserved event flags are nonzero");
            records.add(new Record(u32(payload, offset), u32(payload, offset + 4),
                    u16(payload, offset + 8), payload[offset + 10] & 0xff,
                    eventFlags, u32(payload, offset + 12),
                    (int) u32(payload, offset + 16), (int) u32(payload, offset + 20),
                    u32(payload, offset + 24), u32(payload, offset + 28)));
        }
        if (count == 0) {
            if (first != 0 || last != 0) throw new IllegalArgumentException("Empty response has sequence bounds");
        } else if (records.get(0).sequence != first
                || records.get(count - 1).sequence != last) {
            throw new IllegalArgumentException("Diagnostic sequence bounds mismatch");
        }
        return new Response(responseId, replyTo, first, last, drops, flags, records);
    }

    static final class Record {
        final long sequence, timestampUs, commandId, arg2, arg3;
        final int eventCode, sourceId, eventFlags, arg0, arg1;
        Record(long sequence, long timestampUs, int eventCode, int sourceId, int eventFlags,
               long commandId, int arg0, int arg1, long arg2, long arg3) {
            this.sequence=sequence; this.timestampUs=timestampUs; this.eventCode=eventCode;
            this.sourceId=sourceId; this.eventFlags=eventFlags; this.commandId=commandId;
            this.arg0=arg0; this.arg1=arg1; this.arg2=arg2; this.arg3=arg3;
        }
    }

    static final class Response {
        final long responseMessageId, inReplyToMessageId, firstSequence, lastSequence, ringDrops;
        final int flags;
        final List<Record> records;
        Response(long responseMessageId, long inReplyToMessageId, long firstSequence,
                 long lastSequence, long ringDrops, int flags, List<Record> records) {
            this.responseMessageId=responseMessageId; this.inReplyToMessageId=inReplyToMessageId;
            this.firstSequence=firstSequence; this.lastSequence=lastSequence;
            this.ringDrops=ringDrops; this.flags=flags;
            this.records=java.util.Collections.unmodifiableList(new ArrayList<>(records));
        }
    }

    private static int u16(byte[] p, int o) {
        return (p[o]&0xff)|((p[o+1]&0xff)<<8);
    }
    private static long u32(byte[] p, int o) {
        return (p[o]&0xffL)|((p[o+1]&0xffL)<<8)|((p[o+2]&0xffL)<<16)|((p[o+3]&0xffL)<<24);
    }
    private static void put16(byte[] p,int o,int v){p[o]=(byte)v;p[o+1]=(byte)(v>>>8);}
    private static void put32(byte[] p,int o,long v){for(int i=0;i<4;i++)p[o+i]=(byte)(v>>>(8*i));}
}
