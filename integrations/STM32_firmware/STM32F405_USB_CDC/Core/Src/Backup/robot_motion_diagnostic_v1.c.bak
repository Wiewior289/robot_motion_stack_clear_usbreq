#include "robot_motion_diagnostic_v1.h"
#include <string.h>

static uint16_t get_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put_u16(uint8_t *p, uint16_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
}
static void put_u32(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
void RobotMotionDiagnosticV1_EncodeRecord(uint8_t *p, const RobotMotionDiagnosticRecord *r) {
    put_u32(p, r->record_sequence); put_u32(p+4, r->stm32_timestamp_us);
    put_u16(p+8, r->event_code); p[10]=r->source_id; p[11]=r->event_flags;
    put_u32(p+12, r->command_id); put_u32(p+16, (uint32_t)r->arg0);
    put_u32(p+20, (uint32_t)r->arg1); put_u32(p+24, r->arg2); put_u32(p+28, r->arg3);
}
void RobotMotionDiagnosticRing_Init(RobotMotionDiagnosticRing *ring) {
    if (ring != NULL) { (void)memset(ring, 0, sizeof(*ring)); ring->next_sequence=1U; }
}
void RobotMotionDiagnosticRing_SetObserver(RobotMotionDiagnosticRing *ring,
    RobotMotionDiagnosticRecordObserverFn observer, void *context) {
    if (ring != NULL) {
        ring->observer_context=context; ring->observer=observer;
    }
}
static uint8_t diagnostic_ring_push_with_limit(
    RobotMotionDiagnosticRing *ring, uint32_t timestamp_us, uint16_t event_code,
    uint8_t source_id, uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3,
    uint16_t occupancy_limit) {
    RobotMotionDiagnosticRecord record;
    RobotMotionDiagnosticRecord *r;
    uint32_t sequence;
    if (ring == NULL) return 0U;
    sequence=ring->next_sequence++;
    if (ring->next_sequence == 0U) ring->next_sequence=1U;
    if ((ring->count >= occupancy_limit) && (ring->observer == NULL)) {
        ring->total_drops++; ring->overflow_seen=1U; return 0U;
    }
    r=(ring->count >= occupancy_limit) ? &record : &ring->records[ring->head];
    r->record_sequence=sequence; r->stm32_timestamp_us=timestamp_us;
    r->event_code=event_code; r->source_id=source_id; r->event_flags=event_flags;
    r->command_id=command_id; r->arg0=arg0; r->arg1=arg1; r->arg2=arg2; r->arg3=arg3;
    if (ring->observer != NULL)
        ring->observer(ring->observer_context, r);
    if (ring->count >= occupancy_limit) {
        ring->total_drops++; ring->overflow_seen=1U; return 0U;
    }
    ring->head=(uint16_t)((ring->head+1U)%ROBOT_MOTION_DIAG_RING_CAPACITY);
    ring->count++;
    return 1U;
}
uint8_t RobotMotionDiagnosticRing_Push(RobotMotionDiagnosticRing *ring,
                                       uint32_t timestamp_us, uint16_t event_code,
                                       uint8_t source_id, uint8_t event_flags,
                                       uint32_t command_id, int32_t arg0, int32_t arg1,
                                       uint32_t arg2, uint32_t arg3) {
    return diagnostic_ring_push_with_limit(
        ring, timestamp_us, event_code, source_id, event_flags, command_id,
        arg0, arg1, arg2, arg3, ROBOT_MOTION_DIAG_RING_NORMAL_CAPACITY);
}
uint8_t RobotMotionDiagnosticRing_PushCritical(
    RobotMotionDiagnosticRing *ring, uint32_t timestamp_us, uint16_t event_code,
    uint8_t source_id, uint8_t event_flags, uint32_t command_id,
    int32_t arg0, int32_t arg1, uint32_t arg2, uint32_t arg3) {
    return diagnostic_ring_push_with_limit(
        ring, timestamp_us, event_code, source_id, event_flags, command_id,
        arg0, arg1, arg2, arg3, ROBOT_MOTION_DIAG_RING_CAPACITY);
}
uint8_t RobotMotionDiagnosticV1_DecodeRequest(const uint8_t *payload, size_t length,
                                               RobotMotionDiagnosticRequest *out) {
    uint16_t body;
    if ((payload==NULL)||(out==NULL)) return 0U;
    if ((length != ROBOT_MOTION_HEADER_SIZE+ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE) ||
        (payload[0]!=ROBOT_MOTION_SCHEMA_VERSION)||(payload[1]!=ROBOT_MOTION_DIAG_TYPE_REQUEST) ||
        (payload[2]!=0U)||(payload[3]!=0U)) return 0U;
    body=get_u16(payload+4);
    if ((body!=ROBOT_MOTION_DIAG_REQUEST_BODY_SIZE)||(payload[6]!=0U)||(payload[7]!=0U) ||
        (payload[14]!=0U)||(payload[15]!=0U)) return 0U;
    if ((payload[12]<1U)||(payload[12]>ROBOT_MOTION_DIAG_MAX_RECORDS)||(payload[13]!=0U)) return 0U;
    out->message_id=get_u32(payload+8); out->max_records=payload[12];
    return 1U;
}
uint8_t RobotMotionDiagnosticV1_EncodeResponse(
    RobotMotionDiagnosticRing *ring, const RobotMotionDiagnosticRequest *request,
    uint32_t response_message_id, uint8_t *out, size_t capacity, size_t *out_length) {
    uint8_t count, i;
    uint16_t cursor;
    size_t body_len, total_len;
    uint32_t first=0U, last=0U;
    if ((ring==NULL)||(request==NULL)||(out==NULL)||(out_length==NULL)||
        (request->max_records<1U)||(request->max_records>ROBOT_MOTION_DIAG_MAX_RECORDS)) return 0U;
    count=(ring->count<request->max_records)?(uint8_t)ring->count:request->max_records;
    body_len=ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE+(size_t)count*ROBOT_MOTION_DIAG_RECORD_SIZE;
    total_len=ROBOT_MOTION_HEADER_SIZE+body_len;
    if (capacity<total_len) return 0U;
    (void)memset(out,0,total_len);
    out[0]=ROBOT_MOTION_SCHEMA_VERSION; out[1]=ROBOT_MOTION_DIAG_TYPE_RESPONSE;
    put_u16(out+4,(uint16_t)body_len); put_u32(out+8,response_message_id);
    put_u32(out+12,request->message_id);
    put_u32(out+12,request->message_id);
    put_u32(out+16,0U);
    put_u32(out+20,0U);
    put_u32(out+24,ring->total_drops);
    out[28]=count; out[29]=(ring->overflow_seen!=0U)?1U:0U;
    cursor=ring->tail;
    for (i=0U;i<count;i++) {
        const RobotMotionDiagnosticRecord *r=&ring->records[cursor];
        if (i==0U) first=r->record_sequence;
        last=r->record_sequence;
        RobotMotionDiagnosticV1_EncodeRecord(out+ROBOT_MOTION_HEADER_SIZE+ROBOT_MOTION_DIAG_RESPONSE_HEADER_SIZE+
                   ((size_t)i*ROBOT_MOTION_DIAG_RECORD_SIZE),r);
        cursor=(uint16_t)((cursor+1U)%ROBOT_MOTION_DIAG_RING_CAPACITY);
    }
    put_u32(out+16,first);
    put_u32(out+20,last);
    /* drops/count/flags were written above; reserved bytes 30..31 remain zero. */
    ring->tail=cursor;
    ring->count=(uint16_t)(ring->count-count);
    *out_length=total_len;
    return 1U;
}
