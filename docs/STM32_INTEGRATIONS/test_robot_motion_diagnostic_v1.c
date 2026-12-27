#include "robot_motion_diagnostic_v1.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static void make_request(uint8_t p[16],uint8_t n,uint32_t id){
    memset(p,0,16);p[0]=ROBOT_MOTION_SCHEMA_VERSION;p[1]=ROBOT_MOTION_DIAG_TYPE_REQUEST;
    p[4]=4U;put32(p+8,id);p[12]=n;
}
static void test_ring_reserves_one_critical_record(void){
    RobotMotionDiagnosticRing ring;RobotMotionDiagnosticRequest req;
    uint8_t payload[16],out[ROBOT_MOTION_DIAG_RESPONSE_MAX_SIZE];
    size_t len=0U;uint32_t i;uint16_t last_index;
    RobotMotionDiagnosticRing_Init(&ring);
    make_request(payload,8U,0x11223344U);
    assert(RobotMotionDiagnosticV1_DecodeRequest(payload,sizeof(payload),&req)==1U);
    assert(req.max_records==8U && req.message_id==0x11223344U);
    payload[14]=1U;assert(RobotMotionDiagnosticV1_DecodeRequest(payload,sizeof(payload),&req)==0U);
    make_request(payload,8U,0x11223344U);
    payload[12]=9U;assert(RobotMotionDiagnosticV1_DecodeRequest(payload,sizeof(payload),&req)==0U);
    make_request(payload,8U,0x11223344U);

    for(i=0U;i<ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY;i++)
        assert(RobotMotionDiagnosticRing_Push(&ring,100U+i,0x10U,9U,0U,77U,
            (int32_t)i,-(int32_t)i,i+1U,i+2U)==1U);

    /* A normal event cannot consume the reserved slot. Its sequence is visible as a gap. */
    assert(RobotMotionDiagnosticRing_Push(&ring,999U,0x11U,9U,0U,77U,0,0,0,0)==0U);
    assert(ring.count==ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY);
    assert(ring.total_drops==1U && ring.overflow_seen==1U);

    /* The fault snapshot can occupy the final physical slot without overwriting older records. */
    assert(RobotMotionDiagnosticRing_PushCritical(&ring,1000U,0x001FU,6U,0U,
        0xFFFFFFFFUL,1,2,3U,4U)==1U);
    assert(ring.count==ROBOT_MOTION_DIAG_RING_CAPACITY);
    last_index=(uint16_t)((ring.head+ROBOT_MOTION_DIAG_RING_CAPACITY-1U)%
                          ROBOT_MOTION_DIAG_RING_CAPACITY);
    assert(ring.records[last_index].record_sequence==129U);
    assert(ring.records[last_index].event_code==0x001FU);

    /* Once the reserve is consumed, further records still drop newest. */
    assert(RobotMotionDiagnosticRing_Push(&ring,1001U,0x12U,9U,0U,77U,0,0,0,0)==0U);
    assert(ring.total_drops==2U);

    assert(RobotMotionDiagnosticV1_DecodeRequest(payload,sizeof(payload),&req)==1U);
    assert(RobotMotionDiagnosticV1_EncodeResponse(&ring,&req,0x55667788U,
        out,sizeof(out),&len)==1U);
    assert(len==ROBOT_MOTION_HEADER_SIZE+20U+8U*32U);
    assert(out[1]==ROBOT_MOTION_DIAG_TYPE_RESPONSE);
    assert(out[12]==0x44U && out[15]==0x11U); /* in_reply_to */
    assert(out[16]==1U && out[20]==8U); /* first/last record sequence */
    assert(out[24]==2U && out[28]==8U && out[29]==1U);
    assert(out[32]==1U && out[36]==100U); /* first record sequence/timestamp */
    assert(ring.count==120U);
    assert(RobotMotionDiagnosticV1_EncodeResponse(&ring,&req,9U,out,8U,&len)==0U);
    assert(ring.count==120U); /* encode failure never drains ring */

    /* Drain FIFO in bounded chunks; the last response must contain the fault snapshot last. */
    for(i=0U;i<15U;i++) {
        assert(RobotMotionDiagnosticV1_EncodeResponse(&ring,&req,10U+i,
            out,sizeof(out),&len)==1U);
        if(i==14U) {
            uint32_t last_record_offset =
                ROBOT_MOTION_HEADER_SIZE + ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE +
                (7U * ROBOT_MOTION_DIAG_RECORD_SIZE);
            assert(out[28]==8U);
            assert(out[last_record_offset+8U]==0x1FU);
            assert(out[last_record_offset+9U]==0x00U);
        }
    }
    assert(ring.count==0U);
    assert(RobotMotionDiagnosticV1_EncodeResponse(&ring,&req,99U,
        out,sizeof(out),&len)==1U);
    assert(out[28]==0U);
}
int main(void){test_ring_reserves_one_critical_record();puts("MOTION DIAGNOSTIC V1 tests: PASS");return 0;}
