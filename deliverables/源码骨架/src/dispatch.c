/**
 * @file    dispatch.c
 * @brief   数据管理层实现 —— 表驱动消息分发
 *
 * 表结构 MsgHandlerEntry{msg_id, name, wire_len, handler} 为 static const，
 * 新增消息类型只需加一行。分发成功的帧按 §3.3 数据流依次写入：
 *   设备注册表 → 遥测历史 → 滑动窗口统计 → 告警引擎 → 二进制日志。
 *
 * @note 本模块是“数据管理层”入口，只消费 parser 交付的完整帧，
 *       不直接访问环形缓冲区，保持分层约束。
 */
#include "app.h"

#include <string.h>

#include "common.h"

/** @brief 单条消息处理函数类型 */
typedef bool (*MsgHandler)(AppCtx *app, const uint8_t *payload, uint16_t len);

/** @brief 表驱动分发表项 */
typedef struct {
    uint16_t msg_id;      /**< 消息 ID */
    const char *name;     /**< 可读名称（调试用） */
    uint16_t wire_len;    /**< 该方向线格式载荷长度 */
    MsgHandler handler;   /**< 处理函数 */
} MsgHandlerEntry;

/** @brief 分发器绑定的默认应用上下文（dispatch_register_hooks 注入） */
static AppCtx *s_bound_app;

/**
 * @brief 统一的入库处理：注册表 + 历史 + 统计 + 告警 + 日志
 * @param app     应用上下文
 * @param msg_id  消息 ID
 * @param value   该消息的主指标数值
 * @param payload 原始载荷
 * @param len     载荷长度
 * @return true 表示已写入（各子模块的失败不阻断主流程）
 */
static bool dispatch_store(AppCtx *app, uint16_t msg_id, float value,
                           const uint8_t *payload, uint16_t len)
{
    TelemetryRecord rec;

    rec.ts_ms = app->now_ms;
    rec.msg_id = msg_id;
    rec.value = value;

    (void)reg_update(&app->reg, msg_id, value, app->now_ms);
    (void)hist_push(&app->hist, &rec);
    stats_push(&app->stats, value);
    alarm_feed(&app->alarm, msg_id, value, app->now_ms);

    if (app->log.fp != NULL) {
        LogRecord logrec;
        (void)memset(&logrec, 0, sizeof(logrec));
        logrec.ts_ms = app->now_ms;
        logrec.msg_id = msg_id;
        logrec.payload_len = (len > (uint16_t)sizeof(logrec.payload))
                                 ? (uint16_t)sizeof(logrec.payload)
                                 : len;
        if (logrec.payload_len > 0U) {
            (void)memcpy(logrec.payload, payload, (size_t)logrec.payload_len);
        }
        (void)log_append(&app->log, &logrec);
    }

    return true;
}

/* ============================ 各消息处理函数 ============================ */

/** @brief 处理心跳（MCU→上位机，5B）：主指标 = 时间戳 */
static bool handle_heartbeat(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    HeartbeatMcuToHost hb;
    if (!seasky_unpack_heartbeat_mcu(&hb, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_HEARTBEAT, (float)hb.timestamp, payload, len);
}

/** @brief 处理云台回传（MCU→上位机，8B）：主指标 = yaw */
static bool handle_gimbal(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    GimbalRecv gr;
    if (!seasky_unpack_gimbal_recv(&gr, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_GIMBAL, gr.yaw, payload, len);
}

/** @brief 处理视觉控制（上位机→MCU，5B）：主指标 = 摩擦轮速度上限 */
static bool handle_control(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ControlData cd;
    if (!seasky_unpack_control(&cd, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_CONTROL, cd.velocity_top, payload, len);
}

/** @brief 处理附加状态（MCU→上位机，5B）：主指标 = 我方基地血量 */
static bool handle_additional(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    AdditionalData ad;
    if (!seasky_unpack_additional(&ad, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_ADDITIONAL, (float)ad.base_hp_our, payload, len);
}

/** @brief 处理 fix_control（上位机→MCU，25B）：主指标 = yaw */
static bool handle_fix_control(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    FixControlData fc;
    if (!seasky_unpack_fix_control(&fc, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_FIX_CONTROL, fc.yaw, payload, len);
}

/** @brief 处理 IMU 数据（MCU→上位机，24B）：主指标 = vx */
static bool handle_imu2(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ImuData imu;
    if (!seasky_unpack_imu(&imu, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_IMU2, imu.vx, payload, len);
}

/** @brief 处理 Yaw 角度（MCU→上位机，4B）：主指标 = yaw */
static bool handle_yaw(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    YawData yd;
    if (!seasky_unpack_yaw(&yd, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_YAW, yd.yaw, payload, len);
}

/** @brief 处理比赛状态（MCU→上位机，3B）：主指标 = 阶段剩余时间 */
static bool handle_game_status(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    GameStatus gs;
    if (!seasky_unpack_game_status(&gs, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_GAME_STATUS, (float)gs.stage_remain_time, payload, len);
}

/** @brief 处理底盘速度（双向，12B）：主指标 = vx */
static bool handle_chassis(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ChassisSpeed cs;
    if (!seasky_unpack_chassis(&cs, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_CHASSIS, cs.vx, payload, len);
}

/** @brief 处理哨兵状态（MCU→上位机，20B）：主指标 = 电池电量 */
static bool handle_sentry_state(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    SentryState ss;
    if (!seasky_unpack_sentry_state(&ss, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_SENTRY_STATE, ss.battery, payload, len);
}

/* ============================ 分发表 ============================ */

/** @brief 表驱动分发表（MsgID → 处理函数，10 类消息） */
static const MsgHandlerEntry s_handlers[] = {
    {MSG_HEARTBEAT, "heartbeat", WIRE_LEN_HEARTBEAT_MCU, handle_heartbeat},
    {MSG_GIMBAL, "gimbal", WIRE_LEN_GIMBAL_RECV, handle_gimbal},
    {MSG_CONTROL, "control", WIRE_LEN_CONTROL, handle_control},
    {MSG_ADDITIONAL, "additional", WIRE_LEN_ADDITIONAL, handle_additional},
    {MSG_FIX_CONTROL, "fix_control", WIRE_LEN_FIX_CONTROL, handle_fix_control},
    {MSG_IMU2, "imu2", WIRE_LEN_IMU, handle_imu2},
    {MSG_YAW, "yaw", WIRE_LEN_YAW, handle_yaw},
    {MSG_GAME_STATUS, "game_status", WIRE_LEN_GAME_STATUS, handle_game_status},
    {MSG_CHASSIS, "chassis", WIRE_LEN_CHASSIS, handle_chassis},
    {MSG_SENTRY_STATE, "sentry_state", WIRE_LEN_SENTRY_STATE, handle_sentry_state},
};

/** @brief 分发表条目数 */
#define DISPATCH_HANDLER_COUNT (sizeof(s_handlers) / sizeof(s_handlers[0]))

void dispatch_register_hooks(AppCtx *app)
{
    s_bound_app = app;
}

bool dispatch_frame(AppCtx *app, uint16_t msg_id, uint16_t flags,
                    const uint8_t *payload, uint16_t len)
{
    size_t i;

    (void)flags; /* 帧标志当前固定 0，预留扩展 */

    if (app == NULL) {
        app = s_bound_app;
    }
    if (app == NULL || (payload == NULL && len > 0U)) {
        return false;
    }

    for (i = 0U; i < DISPATCH_HANDLER_COUNT; i++) {
        if (s_handlers[i].msg_id != msg_id) {
            continue;
        }
        /* 长度必须与协议线格式精确一致，防止误解析 */
        if (len != s_handlers[i].wire_len) {
            return false;
        }
        return s_handlers[i].handler(app, payload, len);
    }

    /* 未知消息 ID：忽略但不算错误（便于协议扩展） */
    return false;
}
