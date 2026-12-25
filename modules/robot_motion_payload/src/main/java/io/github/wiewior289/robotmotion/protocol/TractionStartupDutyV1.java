package io.github.wiewior289.robotmotion.protocol;
/** Pure-Java codec for temporary independent left/right traction startup duty. */
public final class TractionStartupDutyV1 {
 public static final int TYPE_COMMAND=0x1D,TYPE_RESPONSE=0x1E,MAX_DUTY_PERMILLE=1000,DEFAULT_DUTY_PERMILLE=200;
 public static final int STATE_SAFE_STANDBY=0,STATE_READY=1,STATE_MOVING=2,STATE_STOPPING=3,STATE_STOPPED=4,STATE_FAULT=5;
 public static final int RESULT_REJECTED=0,RESULT_ACCEPTED=1;
 public static final int REASON_NONE=0,REASON_NOT_INITIALIZED=1,REASON_NOT_SAFE_STATE=2,REASON_ARMED=3,REASON_STOP_IN_PROGRESS=4,REASON_FAULT_LATCHED=5,REASON_NOT_STOPPED=6,REASON_BAD_DUTY=7,REASON_PLATFORM_FAULT=8,REASON_HANDLER_UNAVAILABLE=255;
 private static final int HEADER=12;
 private TractionStartupDutyV1(){}
 public static final class Command {public final int messageId,requestId,leftPermille,rightPermille;public Command(int m,int r,int l,int rr){messageId=m;requestId=r;leftPermille=l;rightPermille=rr;}}
 public static final class Response {
  public final int messageId,inReplyToMessageId,requestId,result,reason,controllerState,armed,requestedLeftPermille,requestedRightPermille,appliedLeftPermille,appliedRightPermille,faultFlags;
  public Response(int m,int reply,int req,int result,int reason,int state,int armed,int reqL,int reqR,int appL,int appR,int faults){
   messageId=m;inReplyToMessageId=reply;requestId=req;this.result=result;this.reason=reason;controllerState=state;this.armed=armed;requestedLeftPermille=reqL;requestedRightPermille=reqR;appliedLeftPermille=appL;appliedRightPermille=appR;faultFlags=faults;
  }
 }
 public static byte[] encodeCommand(Command c){
  if(c==null)throw new IllegalArgumentException("command == null");checkDuty(c.leftPermille);checkDuty(c.rightPermille);
  byte[] o=new byte[20];header(o,TYPE_COMMAND,8,c.messageId);put32(o,12,c.requestId);put16(o,16,c.leftPermille);put16(o,18,c.rightPermille);return o;
 }
 public static Command decodeCommand(byte[] in){require(in,TYPE_COMMAND,8);int l=u16(in,16),r=u16(in,18);checkDuty(l);checkDuty(r);return new Command(get32(in,8),get32(in,12),l,r);}
 public static Response decodeResponse(byte[] in){
  require(in,TYPE_RESPONSE,24);Response r=new Response(get32(in,8),get32(in,12),get32(in,16),u8(in,20),u8(in,21),u8(in,22),u8(in,23),u16(in,24),u16(in,26),u16(in,28),u16(in,30),get32(in,32));validate(r);return r;
 }
 public static Response decodeResponse(byte[] in,int expectedMessageId,int expectedRequestId){Response r=decodeResponse(in);if(r.inReplyToMessageId!=expectedMessageId||r.requestId!=expectedRequestId)throw new IllegalArgumentException("startup duty response correlation mismatch");return r;}
 private static void validate(Response r){
  if((r.result!=0&&r.result!=1)||!((r.reason>=0&&r.reason<=8)||r.reason==255)||r.controllerState>5||r.armed>1)throw new IllegalArgumentException("invalid startup duty response enum");
  checkDuty(r.requestedLeftPermille);checkDuty(r.requestedRightPermille);checkDuty(r.appliedLeftPermille);checkDuty(r.appliedRightPermille);
  if((r.result==1&&r.reason!=0)||(r.result==0&&r.reason==0))throw new IllegalArgumentException("startup duty result/reason mismatch");
 }
 private static void checkDuty(int v){if(v<0||v>1000)throw new IllegalArgumentException("duty outside 0..1000 permille");}
 private static void header(byte[] o,int type,int body,int msg){o[0]=1;o[1]=(byte)type;put16(o,4,body);put32(o,8,msg);}
 private static void require(byte[] b,int type,int body){if(b==null||b.length!=HEADER+body||u8(b,0)!=1||u8(b,1)!=type||b[2]!=0||b[3]!=0||u16(b,4)!=body||b[6]!=0||b[7]!=0)throw new IllegalArgumentException("invalid TRACTION_STARTUP_DUTY header/length");}
 private static int u8(byte[] b,int p){return b[p]&255;}private static int u16(byte[] b,int p){return u8(b,p)|(u8(b,p+1)<<8);}
 private static int get32(byte[] b,int p){return u8(b,p)|(u8(b,p+1)<<8)|(u8(b,p+2)<<16)|(b[p+3]<<24);}
 private static void put16(byte[] b,int p,int v){b[p]=(byte)v;b[p+1]=(byte)(v>>>8);}
 private static void put32(byte[] b,int p,int v){b[p]=(byte)v;b[p+1]=(byte)(v>>>8);b[p+2]=(byte)(v>>>16);b[p+3]=(byte)(v>>>24);}
}
