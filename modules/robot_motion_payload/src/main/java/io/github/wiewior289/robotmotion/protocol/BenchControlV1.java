package io.github.wiewior289.robotmotion.protocol;

/** Pure-Java codec for the bench-only ARM/DISARM extension. */
public final class BenchControlV1 {
    public static final int TYPE_COMMAND = 0x19;
    public static final int TYPE_RESPONSE = 0x1A;
    public static final int OP_ARM = 1;
    public static final int OP_DISARM = 2;
    public static final int RESULT_REJECTED = 0;
    public static final int RESULT_ACCEPTED = 1;
    public static final int STATE_SAFE_STANDBY = 0;
    public static final int STATE_READY = 1;
    public static final int STATE_MOVING = 2;
    public static final int STATE_STOPPING = 3;
    public static final int STATE_STOPPED = 4;
    public static final int STATE_FAULT = 5;
    public static final int REASON_NONE = 0;
    public static final int REASON_NOT_INITIALIZED = 1;
    public static final int REASON_FAULT_LATCHED = 2;
    public static final int REASON_STOP_IN_PROGRESS = 3;
    public static final int REASON_BAD_CONFIGURATION = 4;
    public static final int REASON_FEEDBACK_INVALID = 5;
    public static final int REASON_PLATFORM_NOT_READY = 6;
    public static final int REASON_INTERLOCK_OPEN = 7;
    public static final int REASON_PLATFORM_FAULT = 8;
    public static final int REASON_NOT_STOPPED = 9;
    public static final int REASON_LINK_WATCHDOG = 10;
    public static final int REASON_UNSUPPORTED_OPERATION = 0xFE;
    public static final int REASON_HANDLER_UNAVAILABLE = 0xFF;
    private static final int HEADER = 12;

    private BenchControlV1() { }

    public static final class Command {
        public final int messageId;
        public final int requestId;
        public final int operation;
        public Command(int messageId, int requestId, int operation) {
            this.messageId = messageId; this.requestId = requestId; this.operation = operation;
        }
    }

    public static final class Response {
        public final int messageId, inReplyToMessageId, requestId, operation;
        public final int result, controllerState, reasonCode, armed, faultFlags;
        public Response(int messageId, int inReplyToMessageId, int requestId,
                        int operation, int result, int controllerState,
                        int reasonCode, int armed, int faultFlags) {
            this.messageId=messageId; this.inReplyToMessageId=inReplyToMessageId;
            this.requestId=requestId; this.operation=operation; this.result=result;
            this.controllerState=controllerState; this.reasonCode=reasonCode;
            this.armed=armed; this.faultFlags=faultFlags;
        }
    }

    public static byte[] encodeCommand(Command command) {
        if (command == null) throw new IllegalArgumentException("command == null");
        if (command.operation != OP_ARM && command.operation != OP_DISARM)
            throw new IllegalArgumentException("unsupported bench operation");
        byte[] out = new byte[24];
        header(out, TYPE_COMMAND, 12, command.messageId);
        put32(out, 12, command.requestId);
        out[16] = (byte) command.operation;
        return out;
    }

    public static Command decodeCommand(byte[] in) {
        require(in, TYPE_COMMAND, 12);
        if (in[17] != 0 || in[18] != 0 || in[19] != 0)
            throw new IllegalArgumentException("BENCH_CONTROL_COMMAND reserved bytes");
        int op = u8(in, 16);
        if (op != OP_ARM && op != OP_DISARM)
            throw new IllegalArgumentException("unsupported bench operation");
        return new Command(get32(in, 8), get32(in, 12), op);
    }

    public static byte[] encodeResponse(Response response) {
        if (response == null) throw new IllegalArgumentException("response == null");
        if ((response.operation != OP_ARM && response.operation != OP_DISARM) ||
                response.result < 0 || response.result > 1 ||
                response.controllerState < STATE_SAFE_STANDBY ||
                response.controllerState > STATE_FAULT ||
                !validReason(response.reasonCode) ||
                (response.result == RESULT_ACCEPTED && response.reasonCode != REASON_NONE) ||
                (response.result == RESULT_REJECTED && response.reasonCode == REASON_NONE) ||
                (response.armed != 0 && response.armed != 1))
            throw new IllegalArgumentException("invalid bench response fields");
        byte[] out = new byte[32];
        header(out, TYPE_RESPONSE, 20, response.messageId);
        put32(out, 12, response.inReplyToMessageId);
        put32(out, 16, response.requestId);
        out[20]=(byte)response.operation; out[21]=(byte)response.result;
        out[22]=(byte)response.controllerState; out[23]=(byte)response.reasonCode;
        out[24]=(byte)response.armed;
        put32(out, 28, response.faultFlags);
        return out;
    }

    public static Response decodeResponse(byte[] in) {
        require(in, TYPE_RESPONSE, 20);
        if (in[25] != 0 || in[26] != 0 || in[27] != 0)
            throw new IllegalArgumentException("BENCH_CONTROL_RESPONSE reserved bytes");
        Response r = new Response(get32(in,8), get32(in,12), get32(in,16),
                u8(in,20), u8(in,21), u8(in,22), u8(in,23), u8(in,24), get32(in,28));
        if ((r.operation != OP_ARM && r.operation != OP_DISARM) ||
                r.result > RESULT_ACCEPTED || r.controllerState > STATE_FAULT || r.armed > 1 ||
                !validReason(r.reasonCode) ||
                (r.result == RESULT_ACCEPTED && r.reasonCode != REASON_NONE) ||
                (r.result == RESULT_REJECTED && r.reasonCode == REASON_NONE))
            throw new IllegalArgumentException("invalid bench response enum/reason");
        return r;
    }

    public static Response decodeResponse(byte[] in, int expectedMessageId, int expectedRequestId) {
        Response r = decodeResponse(in);
        if (r.inReplyToMessageId != expectedMessageId || r.requestId != expectedRequestId)
            throw new IllegalArgumentException("bench response correlation mismatch");
        return r;
    }

    private static boolean validReason(int reason) {
        return (reason >= REASON_NONE && reason <= REASON_LINK_WATCHDOG)
                || reason == REASON_UNSUPPORTED_OPERATION
                || reason == REASON_HANDLER_UNAVAILABLE;
    }

    private static void header(byte[] out, int type, int body, int messageId) {
        out[0]=1; out[1]=(byte)type; put16(out,4,body); put32(out,8,messageId);
    }
    private static void require(byte[] in, int type, int body) {
        if (in == null || in.length != HEADER + body || u8(in,0) != 1 ||
                u8(in,1) != type || in[2] != 0 || in[3] != 0 ||
                u16(in,4) != body || in[6] != 0 || in[7] != 0)
            throw new IllegalArgumentException("invalid BENCH_CONTROL header/length");
    }
    private static int u8(byte[] b,int p){return b[p]&0xFF;}
    private static int u16(byte[] b,int p){return u8(b,p)|(u8(b,p+1)<<8);}
    private static int get32(byte[] b,int p){return u8(b,p)|(u8(b,p+1)<<8)|(u8(b,p+2)<<16)|(b[p+3]<<24);}
    private static void put16(byte[] b,int p,int v){b[p]=(byte)v;b[p+1]=(byte)(v>>>8);}
    private static void put32(byte[] b,int p,int v){b[p]=(byte)v;b[p+1]=(byte)(v>>>8);b[p+2]=(byte)(v>>>16);b[p+3]=(byte)(v>>>24);}
}
