package io.github.wiewior289.robotmotion.protocol;
import static org.junit.Assert.*;import org.junit.Test;
public class TractionStartupDutyV1Test {
 private static final byte[] CMD={1,0x1D,0,0,8,0,0,0,0x44,0x33,0x22,0x11,(byte)0x88,0x77,0x66,0x55,(byte)0xFA,0,0x6B,3};
 private static final byte[] RSP={1,0x1E,0,0,0x18,0,0,0,9,0,0,0,0x44,0x33,0x22,0x11,(byte)0x88,0x77,0x66,0x55,1,0,0,0,(byte)0xFA,0,0x6B,3,(byte)0xFA,0,0x6B,3,0,0,0,0};
 @Test public void commandGoldenAndRangeEndpoints(){assertArrayEquals(CMD,TractionStartupDutyV1.encodeCommand(new TractionStartupDutyV1.Command(0x11223344,0x55667788,250,875)));assertEquals(250,TractionStartupDutyV1.decodeCommand(CMD).leftPermille);assertEquals(1000,TractionStartupDutyV1.decodeCommand(TractionStartupDutyV1.encodeCommand(new TractionStartupDutyV1.Command(1,2,0,1000))).rightPermille);}
 @Test public void responseGoldenAndCorrelation(){TractionStartupDutyV1.Response r=TractionStartupDutyV1.decodeResponse(RSP,0x11223344,0x55667788);assertEquals(9,r.messageId);assertEquals(250,r.appliedLeftPermille);assertEquals(875,r.appliedRightPermille);}
 @Test(expected=IllegalArgumentException.class) public void rejectsOverRange(){TractionStartupDutyV1.encodeCommand(new TractionStartupDutyV1.Command(1,2,1001,200));}
 @Test(expected=IllegalArgumentException.class) public void rejectsBadCorrelation(){TractionStartupDutyV1.decodeResponse(RSP,3,0x55667788);}
 @Test(expected=IllegalArgumentException.class) public void rejectsReservedHeader(){byte[] b=RSP.clone();b[6]=1;TractionStartupDutyV1.decodeResponse(b);}
}
