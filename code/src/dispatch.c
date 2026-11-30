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

/** @brief 节点状态：主指标为节点时间/在线计数 */
static bool handle_heartbeat(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    HeartbeatMcuToHost hb;
    if (!seasky_unpack_heartbeat_mcu(&hb, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_HEARTBEAT, (float)hb.timestamp, payload, len);
}

/** @brief 温湿度节点：yaw 字段承载温度（摄氏度） */
static bool handle_gimbal(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    GimbalRecv gr;
    if (!seasky_unpack_gimbal_recv(&gr, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_ENVIRONMENT, gr.yaw, payload, len);
}

/** @brief 继电器控制回执：主指标为设定值 */
static bool handle_control(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ControlData cd;
    if (!seasky_unpack_control(&cd, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_RELAY_CONTROL, cd.velocity_top, payload, len);
}

/** @brief 安全标志：主指标为烟雾/门磁组合标志 */
static bool handle_additional(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    AdditionalData ad;
    if (!seasky_unpack_additional(&ad, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_SAFETY_FLAGS, (float)ad.judge_warning, payload, len);
}

/** @brief 环境聚合包：主指标为温升趋势值 */
static bool handle_fix_control(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    FixControlData fc;
    if (!seasky_unpack_fix_control(&fc, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_ENV_AGGREGATE, fc.yaw, payload, len);
}

/** @brief 空气质量：vx 字段承载 CO2（ppm） */
static bool handle_imu2(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ImuData imu;
    if (!seasky_unpack_imu(&imu, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_AIR_QUALITY, imu.vx, payload, len);
}

/** @brief 烟雾浓度节点：yaw 字段承载浓度 */
static bool handle_yaw(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    YawData yd;
    if (!seasky_unpack_yaw(&yd, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_SMOKE_DENSITY, yd.yaw, payload, len);
}

/** @brief 门磁状态：stage_remain_time 字段承载状态码 */
static bool handle_game_status(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    GameStatus gs;
    if (!seasky_unpack_game_status(&gs, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_DOOR_STATUS, (float)gs.stage_remain_time, payload, len);
}

/** @brief 用电计量：vx 字段承载电流（A） */
static bool handle_chassis(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    ChassisSpeed cs;
    if (!seasky_unpack_chassis(&cs, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_POWER_METER, cs.vx, payload, len);
}

/** @brief 设备状态：battery 字段承载在线率/节点健康度 */
static bool handle_sentry_state(AppCtx *app, const uint8_t *payload, uint16_t len)
{
    SentryState ss;
    if (!seasky_unpack_sentry_state(&ss, payload, len)) {
        return false;
    }
    return dispatch_store(app, MSG_DEVICE_STATUS, ss.battery, payload, len);
}

/* ============================ 分发表 ============================ */

/** @brief 表驱动分发表（MsgID → 处理函数，10 类消息） */
static const MsgHandlerEntry s_handlers[] = {
    {MSG_NODE_STATUS, "node_status", WIRE_LEN_HEARTBEAT_MCU, handle_heartbeat},
    {MSG_ENVIRONMENT, "temperature_humidity", WIRE_LEN_GIMBAL_RECV, handle_gimbal},
    {MSG_RELAY_CONTROL, "relay_control", WIRE_LEN_CONTROL, handle_control},
    {MSG_SAFETY_FLAGS, "safety_flags", WIRE_LEN_ADDITIONAL, handle_additional},
    {MSG_ENV_AGGREGATE, "environment_aggregate", WIRE_LEN_FIX_CONTROL, handle_fix_control},
    {MSG_AIR_QUALITY, "air_quality", WIRE_LEN_IMU, handle_imu2},
    {MSG_SMOKE_DENSITY, "smoke_density", WIRE_LEN_YAW, handle_yaw},
    {MSG_DOOR_STATUS, "door_status", WIRE_LEN_GAME_STATUS, handle_game_status},
    {MSG_POWER_METER, "power_meter", WIRE_LEN_CHASSIS, handle_chassis},
    {MSG_DEVICE_STATUS, "device_status", WIRE_LEN_SENTRY_STATE, handle_sentry_state},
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
