/**
 * @file    protocol.c
 * @brief   协议层实现 —— 10 类消息的 pack/unpack、组帧与消息名表
 *
 * 复用来源：本地真实项目 docs/mcu_reference/seasky_protocol.c 的
 * pack/unpack 布局与 seasky_send_frame() 组帧流程。
 * 本实现补齐了原项目仅提供单向序列化的缺口：10 类消息均提供
 * pack + unpack 双向函数，便于主机端回放/自测时构造与解析帧。
 *
 * 线格式约定（与 MCU 固件一致，不可改动）：
 *   - 所有多字节字段小端序；float 为 IEEE-754 binary32 小端；
 *   - 发送长度恒用 WIRE_LEN_* 常量，禁止 sizeof(struct)。
 */
#include "protocol.h"

#include <stddef.h>
#include <string.h>

#include "common.h"
#include "crc.h"

/* ============================ pack：结构体 → 线格式 ============================ */

uint16_t seasky_pack_heartbeat_host(uint8_t *out, const HeartbeatHostToMcu *hb)
{
    if (out == NULL || hb == NULL) {
        return 0U;
    }
    wr_u16_le(&out[0], hb->timestamp);
    out[2] = hb->battery;
    out[3] = hb->life;
    out[4] = hb->color;
    out[5] = hb->bullet;
    out[6] = hb->fault_flag;
    return WIRE_LEN_HEARTBEAT_HOST;
}

uint16_t seasky_pack_heartbeat_mcu(uint8_t *out, const HeartbeatMcuToHost *hb)
{
    if (out == NULL || hb == NULL) {
        return 0U;
    }
    wr_u16_le(&out[0], hb->timestamp);
    out[2] = hb->set_launch;
    out[3] = hb->set_arm;
    out[4] = hb->fault_flag;
    return WIRE_LEN_HEARTBEAT_MCU;
}

uint16_t seasky_pack_gimbal_send(uint8_t *out, const GimbalSend *gs)
{
    if (out == NULL || gs == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], gs->yaw);
    wr_f32_le(&out[4], gs->pitch);
    out[8] = gs->fire;
    return WIRE_LEN_GIMBAL_SEND;
}

uint16_t seasky_pack_gimbal_recv(uint8_t *out, const GimbalRecv *gr)
{
    if (out == NULL || gr == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], gr->yaw);
    wr_f32_le(&out[4], gr->pitch);
    return WIRE_LEN_GIMBAL_RECV;
}

uint16_t seasky_pack_fix_control(uint8_t *out, const FixControlData *fc)
{
    uint16_t pos = 0U;

    if (out == NULL || fc == NULL) {
        return 0U;
    }
    wr_f32_le(&out[pos], fc->yaw);
    pos = (uint16_t)(pos + 4U);
    wr_f32_le(&out[pos], fc->pitch);
    pos = (uint16_t)(pos + 4U);
    out[pos] = fc->fire;
    pos = (uint16_t)(pos + 1U);
    wr_f32_le(&out[pos], fc->vx);
    pos = (uint16_t)(pos + 4U);
    wr_f32_le(&out[pos], fc->vy);
    pos = (uint16_t)(pos + 4U);
    wr_f32_le(&out[pos], fc->vz);
    pos = (uint16_t)(pos + 4U);
    wr_f32_le(&out[pos], fc->spin);
    return WIRE_LEN_FIX_CONTROL;
}

uint16_t seasky_pack_control(uint8_t *out, const ControlData *cd)
{
    if (out == NULL || cd == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], cd->velocity_top);
    out[4] = cd->shoot;
    return WIRE_LEN_CONTROL;
}

uint16_t seasky_pack_additional(uint8_t *out, const AdditionalData *ad)
{
    if (out == NULL || ad == NULL) {
        return 0U;
    }
    out[0] = ad->launch;
    out[1] = ad->arm;
    out[2] = ad->base_hp_our;
    out[3] = ad->base_hp_enemy;
    out[4] = ad->judge_warning;
    return WIRE_LEN_ADDITIONAL;
}

uint16_t seasky_pack_game_status(uint8_t *out, const GameStatus *gs)
{
    if (out == NULL || gs == NULL) {
        return 0U;
    }
    wr_u16_le(&out[0], gs->stage_remain_time);
    out[2] = gs->game_progress;
    return WIRE_LEN_GAME_STATUS;
}

uint16_t seasky_pack_chassis(uint8_t *out, const ChassisSpeed *cs)
{
    if (out == NULL || cs == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], cs->vx);
    wr_f32_le(&out[4], cs->vy);
    wr_f32_le(&out[8], cs->vz);
    return WIRE_LEN_CHASSIS;
}

uint16_t seasky_pack_sentry_state(uint8_t *out, const SentryState *ss)
{
    if (out == NULL || ss == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], ss->battery);
    wr_f32_le(&out[4], ss->life);
    wr_f32_le(&out[8], ss->color);
    wr_f32_le(&out[12], ss->bullet);
    wr_f32_le(&out[16], ss->fault_flag);
    return WIRE_LEN_SENTRY_STATE;
}

uint16_t seasky_pack_imu(uint8_t *out, const ImuData *imu)
{
    if (out == NULL || imu == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], imu->vx);
    wr_f32_le(&out[4], imu->vy);
    wr_f32_le(&out[8], imu->vz);
    wr_f32_le(&out[12], imu->ax);
    wr_f32_le(&out[16], imu->ay);
    wr_f32_le(&out[20], imu->az);
    return WIRE_LEN_IMU;
}

uint16_t seasky_pack_yaw(uint8_t *out, const YawData *yd)
{
    if (out == NULL || yd == NULL) {
        return 0U;
    }
    wr_f32_le(&out[0], yd->yaw);
    return WIRE_LEN_YAW;
}

/* ============================ unpack：线格式 → 结构体 ============================ */

bool seasky_unpack_heartbeat_host(HeartbeatHostToMcu *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_HEARTBEAT_HOST) {
        return false;
    }
    out->timestamp = rd_u16_le(&payload[0]);
    out->battery = payload[2];
    out->life = payload[3];
    out->color = payload[4];
    out->bullet = payload[5];
    out->fault_flag = payload[6];
    return true;
}

bool seasky_unpack_heartbeat_mcu(HeartbeatMcuToHost *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_HEARTBEAT_MCU) {
        return false;
    }
    out->timestamp = rd_u16_le(&payload[0]);
    out->set_launch = payload[2];
    out->set_arm = payload[3];
    out->fault_flag = payload[4];
    return true;
}

bool seasky_unpack_gimbal_send(GimbalSend *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_GIMBAL_SEND) {
        return false;
    }
    out->yaw = rd_f32_le(&payload[0]);
    out->pitch = rd_f32_le(&payload[4]);
    out->fire = payload[8];
    return true;
}

bool seasky_unpack_gimbal_recv(GimbalRecv *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_GIMBAL_RECV) {
        return false;
    }
    out->yaw = rd_f32_le(&payload[0]);
    out->pitch = rd_f32_le(&payload[4]);
    return true;
}

bool seasky_unpack_fix_control(FixControlData *out, const uint8_t *payload, uint16_t len)
{
    uint16_t pos = 0U;

    if (out == NULL || payload == NULL || len < WIRE_LEN_FIX_CONTROL) {
        return false;
    }
    out->yaw = rd_f32_le(&payload[pos]);
    pos = (uint16_t)(pos + 4U);
    out->pitch = rd_f32_le(&payload[pos]);
    pos = (uint16_t)(pos + 4U);
    out->fire = payload[pos];
    pos = (uint16_t)(pos + 1U);
    out->vx = rd_f32_le(&payload[pos]);
    pos = (uint16_t)(pos + 4U);
    out->vy = rd_f32_le(&payload[pos]);
    pos = (uint16_t)(pos + 4U);
    out->vz = rd_f32_le(&payload[pos]);
    pos = (uint16_t)(pos + 4U);
    out->spin = rd_f32_le(&payload[pos]);
    return true;
}

bool seasky_unpack_control(ControlData *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_CONTROL) {
        return false;
    }
    out->velocity_top = rd_f32_le(&payload[0]);
    out->shoot = payload[4];
    return true;
}

bool seasky_unpack_additional(AdditionalData *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_ADDITIONAL) {
        return false;
    }
    out->launch = payload[0];
    out->arm = payload[1];
    out->base_hp_our = payload[2];
    out->base_hp_enemy = payload[3];
    out->judge_warning = payload[4];
    return true;
}

bool seasky_unpack_game_status(GameStatus *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_GAME_STATUS) {
        return false;
    }
    out->stage_remain_time = rd_u16_le(&payload[0]);
    out->game_progress = payload[2];
    return true;
}

bool seasky_unpack_chassis(ChassisSpeed *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_CHASSIS) {
        return false;
    }
    out->vx = rd_f32_le(&payload[0]);
    out->vy = rd_f32_le(&payload[4]);
    out->vz = rd_f32_le(&payload[8]);
    return true;
}

bool seasky_unpack_sentry_state(SentryState *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_SENTRY_STATE) {
        return false;
    }
    out->battery = rd_f32_le(&payload[0]);
    out->life = rd_f32_le(&payload[4]);
    out->color = rd_f32_le(&payload[8]);
    out->bullet = rd_f32_le(&payload[12]);
    out->fault_flag = rd_f32_le(&payload[16]);
    return true;
}

bool seasky_unpack_imu(ImuData *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_IMU) {
        return false;
    }
    out->vx = rd_f32_le(&payload[0]);
    out->vy = rd_f32_le(&payload[4]);
    out->vz = rd_f32_le(&payload[8]);
    out->ax = rd_f32_le(&payload[12]);
    out->ay = rd_f32_le(&payload[16]);
    out->az = rd_f32_le(&payload[20]);
    return true;
}

bool seasky_unpack_yaw(YawData *out, const uint8_t *payload, uint16_t len)
{
    if (out == NULL || payload == NULL || len < WIRE_LEN_YAW) {
        return false;
    }
    out->yaw = rd_f32_le(&payload[0]);
    return true;
}

/* ============================ 组帧与消息名 ============================ */

uint16_t seasky_build_frame(uint8_t *out, uint16_t msg_id, const uint8_t *payload, uint16_t len)
{
    uint16_t pos = 0U;
    uint16_t crc_val;

    if (out == NULL || len > SEASKY_MAX_PAYLOAD) {
        return 0U;
    }
    if (len > 0U && payload == NULL) {
        return 0U;
    }

    /* Byte 0：帧头 */
    out[pos] = (uint8_t)SEASKY_HEADER;
    pos++;

    /* Byte 1-2：payload 长度（小端） */
    wr_u16_le(&out[pos], len);
    pos = (uint16_t)(pos + 2U);

    /* Byte 3：头部 CRC-8（字节 0..2） */
    out[pos] = crc_8(out, 3U);
    pos++;

    /* Byte 4-5：消息 ID */
    wr_u16_le(&out[pos], msg_id);
    pos = (uint16_t)(pos + 2U);

    /* Byte 6-7：Flags（当前固定 0，预留扩展） */
    wr_u16_le(&out[pos], 0U);
    pos = (uint16_t)(pos + 2U);

    /* Byte 8..：payload */
    if (len > 0U) {
        (void)memcpy(&out[pos], payload, (size_t)len);
        pos = (uint16_t)(pos + len);
    }

    /* 最后 2 字节：整帧 CRC-16（不含本字段） */
    crc_val = crc_16(out, pos);
    wr_u16_le(&out[pos], crc_val);
    pos = (uint16_t)(pos + 2U);
    return pos;
}

const char *msg_id_name(uint16_t msg_id)
{
    switch (msg_id) {
    case MSG_NODE_STATUS: return "node_status";
    case MSG_ENVIRONMENT: return "temperature_humidity";
    case MSG_RELAY_CONTROL: return "relay_control";
    case MSG_SAFETY_FLAGS: return "safety_flags";
    case MSG_ENV_AGGREGATE: return "environment_aggregate";
    case MSG_AIR_QUALITY: return "air_quality";
    case MSG_SMOKE_DENSITY: return "smoke_density";
    case MSG_DOOR_STATUS: return "door_status";
    case MSG_POWER_METER: return "power_meter";
    case MSG_DEVICE_STATUS: return "device_status";
    default:
        return "unknown";
    }
}
