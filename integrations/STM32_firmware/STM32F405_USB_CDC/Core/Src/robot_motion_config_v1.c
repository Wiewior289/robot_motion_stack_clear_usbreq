#include "robot_motion_config_v1.h"

#include <float.h>
#include <string.h>

#if (FLT_RADIX != 2) || (FLT_MANT_DIG != 24) || (FLT_MAX_EXP != 128)
#error "ROBOT MOTION CONFIG V1 requires IEEE-754 binary32 float"
#endif

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static float rd_f32(const uint8_t *p)
{
    uint32_t bits = rd32(p);
    float v;
    (void)memcpy(&v, &bits, sizeof(v));
    return v;
}
static void wr_f32(uint8_t *p, float v)
{
    uint32_t bits;
    (void)memcpy(&bits, &v, sizeof(bits));
    wr32(p, bits);
}
static uint8_t finite_float(float v)
{
    uint32_t bits;
    (void)memcpy(&bits, &v, sizeof(bits));
    return ((bits & 0x7F800000UL) != 0x7F800000UL) ? 1U : 0U;
}

static uint8_t finite_positive(float v)
{
    return ((finite_float(v) != 0U) && (v > 0.0f) && (v <= 1000.0f)) ? 1U : 0U;
}
void RobotMotionConfig_Defaults(RobotMotionConfig *c)
{
    if (c == NULL) return;
    (void)memset(c, 0, sizeof(*c));
    c->config_id = 1U;
    c->axis_threshold_mps2[0] = 3.0f;
    c->axis_threshold_mps2[1] = 3.0f;
    c->axis_threshold_mps2[2] = 4.0f;
    c->axis_rearm_mps2[0] = 1.5f;
    c->axis_rearm_mps2[1] = 1.5f;
    c->axis_rearm_mps2[2] = 2.0f;
    c->impact_threshold_mps2 = 12.0f;
    c->impact_rearm_mps2 = 6.0f;
    c->tilt_threshold_deg = 25.0f;
    c->baseline_window_samples = 10U;
    c->trigger_samples = 2U;
    c->rearm_samples = 10U;
    c->cooldown_ms = 250U;
}
uint8_t RobotMotionConfig_Validate(const RobotMotionConfig *c)
{
    uint8_t i;
    if (c == NULL) return 0U;
    for (i = 0U; i < 3U; i++)
    {
        if ((finite_positive(c->axis_threshold_mps2[i]) == 0U) ||
            (c->axis_threshold_mps2[i] > 100.0f) ||
            (finite_float(c->axis_rearm_mps2[i]) == 0U) ||
            (finite_float(c->axis_rearm_mps2[i]) == 0U) ||
            (c->axis_rearm_mps2[i] < 0.0f) ||
            (c->axis_rearm_mps2[i] >= c->axis_threshold_mps2[i]))
            return 0U;
    }
    if ((finite_positive(c->impact_threshold_mps2) == 0U) ||
        (c->impact_threshold_mps2 > 150.0f) ||
        (finite_float(c->impact_rearm_mps2) == 0U) ||
        (c->impact_rearm_mps2 < 0.0f) ||
        (c->impact_rearm_mps2 >= c->impact_threshold_mps2) ||
        (finite_float(c->tilt_threshold_deg) == 0U) ||
        (c->tilt_threshold_deg < 1.0f) || (c->tilt_threshold_deg > 180.0f) ||
        (c->baseline_window_samples < 3U) || (c->baseline_window_samples > 64U) ||
        (c->trigger_samples == 0U) || (c->trigger_samples > 20U) ||
        (c->rearm_samples == 0U) || (c->rearm_samples > 100U) ||
        (c->cooldown_ms > 10000U))
        return 0U;
    return 1U;
}
RobotMotionStatus RobotMotionConfig_DecodeCommand(const uint8_t *d,
                                                   size_t n,
                                                   RobotMotionConfigMessage *out)
{
    uint16_t body;
    uint8_t i;
    RobotMotionConfig c;
    if ((d == NULL) || (out == NULL)) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(out, 0, sizeof(*out));
    if (n < ROBOT_MOTION_HEADER_SIZE) return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if (d[0] != ROBOT_MOTION_SCHEMA_VERSION) return ROBOT_MOTION_STATUS_UNSUPPORTED_VERSION;
    if (d[1] != ROBOT_MOTION_TYPE_CONFIG_COMMAND) return ROBOT_MOTION_STATUS_UNSUPPORTED_TYPE;
    if (d[2] != 0U || d[3] != 0U || d[6] != 0U || d[7] != 0U)
        return ROBOT_MOTION_STATUS_BAD_HEADER;
    body = rd16(d + 4U);
    if ((body != ROBOT_MOTION_CONFIG_BODY_SIZE) || (n != ROBOT_MOTION_CONFIG_WIRE_SIZE))
        return ROBOT_MOTION_STATUS_BAD_LENGTH;
    out->command = d[12U];
    out->status = ROBOT_MOTION_CONFIG_STATUS_OK;
    if (out->command == ROBOT_MOTION_CONFIG_CMD_GET)
    {
        if (d[13U] != 0U) return ROBOT_MOTION_STATUS_BAD_HEADER;
        return ROBOT_MOTION_STATUS_OK;
    }
    if (out->command != ROBOT_MOTION_CONFIG_CMD_SET)
    {
        out->status = ROBOT_MOTION_CONFIG_STATUS_BAD_COMMAND;
        return ROBOT_MOTION_STATUS_OK;
    }
    if (d[13U] != 0U) return ROBOT_MOTION_STATUS_BAD_HEADER;
    (void)memset(&c, 0, sizeof(c));
    c.config_id = rd32(d + 14U);
    {
        size_t o = 18U;
        for (i=0U;i<3U;i++,o+=4U) c.axis_threshold_mps2[i]=rd_f32(d+o);
        for (i=0U;i<3U;i++,o+=4U) c.axis_rearm_mps2[i]=rd_f32(d+o);
        c.impact_threshold_mps2=rd_f32(d+o); o+=4U;
        c.impact_rearm_mps2=rd_f32(d+o); o+=4U;
        c.tilt_threshold_deg=rd_f32(d+o); o+=4U;
        c.baseline_window_samples=rd16(d+o); o+=2U;
        c.trigger_samples=rd16(d+o); o+=2U;
        c.rearm_samples=rd16(d+o); o+=2U;
        c.cooldown_ms=rd16(d+o);
    }
    if (RobotMotionConfig_Validate(&c) == 0U)
    {
        out->status = ROBOT_MOTION_CONFIG_STATUS_BAD_VALUE;
        return ROBOT_MOTION_STATUS_OK;
    }
    out->config = c;
    return ROBOT_MOTION_STATUS_OK;
}
RobotMotionStatus RobotMotionConfig_EncodeResponse(uint32_t message_id,
                                                    uint8_t command,
                                                    uint8_t status,
                                                    const RobotMotionConfig *c,
                                                    uint8_t *d,
                                                    size_t cap,
                                                    size_t *out_n)
{
    size_t o=18U;
    uint8_t i;
    if ((d==NULL)||(out_n==NULL)) return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    *out_n=0U;
    if (cap<ROBOT_MOTION_CONFIG_WIRE_SIZE) return ROBOT_MOTION_STATUS_BAD_LENGTH;
    if ((status==ROBOT_MOTION_CONFIG_STATUS_OK) && (c==NULL))
        return ROBOT_MOTION_STATUS_BAD_ARGUMENT;
    (void)memset(d,0,ROBOT_MOTION_CONFIG_WIRE_SIZE);
    d[0]=ROBOT_MOTION_SCHEMA_VERSION; d[1]=ROBOT_MOTION_TYPE_CONFIG_RESPONSE;
    wr16(d+4U,ROBOT_MOTION_CONFIG_BODY_SIZE); wr32(d+8U,message_id);
    d[12U]=command; d[13U]=status;
    if ((status==ROBOT_MOTION_CONFIG_STATUS_OK) && (c!=NULL))
    {
        wr32(d+14U,c->config_id);
        for(i=0U;i<3U;i++,o+=4U) wr_f32(d+o,c->axis_threshold_mps2[i]);
        for(i=0U;i<3U;i++,o+=4U) wr_f32(d+o,c->axis_rearm_mps2[i]);
        wr_f32(d+o,c->impact_threshold_mps2); o+=4U;
        wr_f32(d+o,c->impact_rearm_mps2); o+=4U;
        wr_f32(d+o,c->tilt_threshold_deg); o+=4U;
        wr16(d+o,c->baseline_window_samples); o+=2U;
        wr16(d+o,c->trigger_samples); o+=2U;
        wr16(d+o,c->rearm_samples); o+=2U;
        wr16(d+o,c->cooldown_ms);
    }
    *out_n=ROBOT_MOTION_CONFIG_WIRE_SIZE;
    return ROBOT_MOTION_STATUS_OK;
}
