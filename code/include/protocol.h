/**
 * @file    protocol.h
 * @brief   协议层 —— Seasky 帧格式常量、消息 ID、语义结构体与 pack/unpack
 *
 * 复用来源：本地真实项目 docs/mcu_reference/seasky_protocol.h / .c。
 * 与上位机 serial_def_sdk/uart/SeaskyProtocol.hpp 完全兼容。
 *
 * 帧格式（小端序）：
 * @code
 *   +------+--------+--------+-------+--------+--------+---------+--------+
 *   | 0xA5 | Len_L  | Len_H  | CRC8  | MsgID  | Flags  | Payload | CRC16  |
 *   +------+--------+--------+-------+--------+--------+---------+--------+
 *      1       2        3       4       2        2        Len        2
 *   总帧长 = 10 + Len（SEASKY_FRAME_OVERHEAD + payload_len）
 *   CRC8  = crc_8(字节 0..2)
 *   CRC16 = crc_16(整帧除最后 2 字节)
 * @endcode
 *
 * 关键约束（与本地项目一致）：
 *   - 语义结构体内存布局 ≠ 线格式（ARM 上混合 float/uint8 有 padding），
 *     发送必须调用 pack，接收必须调用 unpack，禁止 (uint8_t*)&struct + sizeof。
 *   - 长度为协议规定的精确字节数（WIRE_LEN_*），不能使用 sizeof(struct)。
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 帧头字节 */
#define SEASKY_HEADER 0xA5U

/** @brief payload 安全上限（超过判为超长帧，触发重同步） */
#define SEASKY_MAX_PAYLOAD 200U

/** @brief 帧固定开销：Header(1)+Len(2)+CRC8(1)+MsgID(2)+Flags(2)+CRC16(2) */
#define SEASKY_FRAME_OVERHEAD 10U

/** @brief 组帧缓冲区大小（payload 上限 + 固定开销） */
#define SEASKY_TX_BUF_SIZE (SEASKY_MAX_PAYLOAD + SEASKY_FRAME_OVERHEAD)

/** @brief 半帧接收超时（ms）：非 IDLE 状态停滞超过该值则复位状态机 */
#define SEASKY_RX_TIMEOUT_MS 100U

/**
 * @brief 消息 ID 枚举（与上位机 DataType.h:msg_id 一致）
 */
typedef enum {
    MSG_HEARTBEAT = 0x01,    /**< 心跳（双向） */
    MSG_GIMBAL = 0x02,       /**< 云台控制/回传（双向） */
    MSG_CONTROL = 0x03,      /**< 视觉控制（上位机→MCU） */
    MSG_ADDITIONAL = 0x04,   /**< 附加状态（MCU→上位机） */
    MSG_FIX_CONTROL = 0x05,  /**< 导航+云台合并包（上位机→MCU） */
    MSG_IMU2 = 0x06,         /**< IMU 数据（MCU→上位机） */
    MSG_YAW = 0x07,          /**< Yaw 角度（MCU→上位机） */
    MSG_GAME_STATUS = 0x08,  /**< 比赛状态（MCU→上位机） */
    MSG_CHASSIS = 0x10,      /**< 底盘速度（双向） */
    MSG_SENTRY_STATE = 0x20  /**< 哨兵状态（MCU→上位机） */
} SeaskyMsgId;

/* 宿舍/实验室安全监测业务别名：线格式保持兼容，业务层不再暴露机器人语义。 */
#define MSG_NODE_STATUS       MSG_HEARTBEAT
#define MSG_ENVIRONMENT       MSG_GIMBAL
#define MSG_RELAY_CONTROL     MSG_CONTROL
#define MSG_SAFETY_FLAGS      MSG_ADDITIONAL
#define MSG_ENV_AGGREGATE     MSG_FIX_CONTROL
#define MSG_AIR_QUALITY       MSG_IMU2
#define MSG_SMOKE_DENSITY     MSG_YAW
#define MSG_DOOR_STATUS       MSG_GAME_STATUS
#define MSG_POWER_METER       MSG_CHASSIS
#define MSG_DEVICE_STATUS     MSG_SENTRY_STATE

/* ======================== 线格式长度常量（精确字节数） ======================== */

#define WIRE_LEN_HEARTBEAT_HOST 7U  /**< HeartbeatHostToMcu */
#define WIRE_LEN_HEARTBEAT_MCU 5U   /**< HeartbeatMcuToHost */
#define WIRE_LEN_GIMBAL_SEND 9U     /**< GimbalSend */
#define WIRE_LEN_GIMBAL_RECV 8U     /**< GimbalRecv */
#define WIRE_LEN_FIX_CONTROL 25U    /**< FixControlData */
#define WIRE_LEN_CONTROL 5U         /**< ControlData */
#define WIRE_LEN_CHASSIS 12U        /**< ChassisSpeed */
#define WIRE_LEN_ADDITIONAL 5U      /**< AdditionalData */
#define WIRE_LEN_GAME_STATUS 3U     /**< GameStatus */
#define WIRE_LEN_SENTRY_STATE 20U   /**< SentryState */
#define WIRE_LEN_IMU 24U            /**< ImuData */
#define WIRE_LEN_YAW 4U             /**< YawData */

/* ============================ 载荷语义结构体 ============================ */

/** @brief 心跳 —— 上位机→MCU：7 字节线格式 */
typedef struct {
    uint16_t timestamp; /**< 时间戳（秒） */
    uint8_t battery;    /**< 电池电量 */
    uint8_t life;       /**< 剩余生命值 */
    uint8_t color;      /**< 队伍颜色（0=未知,1=蓝,2=紫,3=红） */
    uint8_t bullet;     /**< 剩余弹量 */
    uint8_t fault_flag; /**< 故障标志 */
} HeartbeatHostToMcu;

/** @brief 心跳 —— MCU→上位机：5 字节线格式 */
typedef struct {
    uint16_t timestamp;  /**< 时间戳（秒） */
    uint8_t set_launch;  /**< 发射机构已启用 */
    uint8_t set_arm;     /**< 摩擦轮已启动 */
    uint8_t fault_flag;  /**< 故障标志 */
} HeartbeatMcuToHost;

/** @brief 云台 —— 上位机→MCU：9 字节线格式 */
typedef struct {
    float yaw;   /**< 目标偏航角（rad） */
    float pitch; /**< 目标俯仰角（rad） */
    uint8_t fire;/**< 开火（0/1） */
} GimbalSend;

/** @brief 云台 —— MCU→上位机：8 字节线格式 */
typedef struct {
    float yaw;   /**< 当前偏航角（rad） */
    float pitch; /**< 当前俯仰角（rad） */
} GimbalRecv;

/**
 * @brief fix_control —— 上位机→MCU：25 字节线格式
 *
 * 线序：[yaw:4][pitch:4][fire:1][vx:4][vy:4][vz:4][spin:4]
 */
typedef struct {
    float yaw;    /**< 目标偏航角（rad） */
    float pitch;  /**< 目标俯仰角（rad） */
    uint8_t fire; /**< 开火标志 */
    float vx;     /**< X 轴线速度（m/s，前向+） */
    float vy;     /**< Y 轴线速度（m/s，左向+） */
    float vz;     /**< Z 轴线速度（导航填 0，MCU 忽略） */
    float spin;   /**< 小陀螺角速度（rad/s） */
} FixControlData;

/** @brief 视觉控制 —— 上位机→MCU：5 字节线格式 */
typedef struct {
    float velocity_top; /**< 摩擦轮线速度上限 */
    uint8_t shoot;      /**< 射击指令 */
} ControlData;

/** @brief 底盘速度 —— 双向：12 字节线格式（全 float） */
typedef struct {
    float vx, vy, vz; /**< 三轴线速度（m/s） */
} ChassisSpeed;

/** @brief 附加状态 —— MCU→上位机：5 字节线格式（全 uint8） */
typedef struct {
    uint8_t launch;        /**< 发射机构就绪 */
    uint8_t arm;           /**< 摩擦轮启动 */
    uint8_t base_hp_our;   /**< 我方基地血量（%） */
    uint8_t base_hp_enemy; /**< 敌方基地血量（%） */
    uint8_t judge_warning; /**< 裁判系统警告等级 */
} AdditionalData;

/** @brief 比赛状态 —— MCU→上位机：3 字节线格式 */
typedef struct {
    uint16_t stage_remain_time; /**< 阶段剩余时间（s） */
    uint8_t game_progress;      /**< 比赛进度 */
} GameStatus;

/** @brief 哨兵状态 —— MCU→上位机：20 字节线格式（全 float） */
typedef struct {
    float battery;    /**< 电池百分比 */
    float life;       /**< 当前血量 */
    float color;      /**< 队伍颜色 */
    float bullet;     /**< 剩余弹量 */
    float fault_flag; /**< 故障标志 */
} SentryState;

/** @brief IMU 数据 —— MCU→上位机：24 字节线格式（全 float） */
typedef struct {
    float vx, vy, vz; /**< 角速度（rad/s） */
    float ax, ay, az; /**< 线加速度（m/s²） */
} ImuData;

/** @brief Yaw 角度 —— MCU→上位机：4 字节线格式 */
typedef struct {
    float yaw; /**< 当前偏航角（rad） */
} YawData;

/* ============================ 编译期布局检查 ============================
 * 设计依据（文档第二章难点二）：
 *   1. 用 _Static_assert 在编译期锁定协议规定的精确线格式长度，
 *      防止后续维护误改常量导致与 MCU 固件不兼容；
 *   2. 对“全 float / 全 uint8 自然对齐”的结构体断言 sizeof == WIRE_LEN_*，
 *      说明这些结构体在 x86_64/ARM 上可直接作为语义容器；
 *   3. 对 float/uint8 混排结构体只断言 sizeof >= 线格式长度，
 *      因为编译器可能插入 padding —— 这正是“禁止 memcpy 结构体发送、
 *      必须走 pack/unpack”的原因（本实现发送恒用 WIRE_LEN_* 常量）。
 * ======================================================================== */

/* —— 线格式长度常量必须是协议规定值 —— */
_Static_assert(WIRE_LEN_HEARTBEAT_HOST == 7U, "HeartbeatHostToMcu 线格式必须为 7 字节");
_Static_assert(WIRE_LEN_HEARTBEAT_MCU == 5U, "HeartbeatMcuToHost 线格式必须为 5 字节");
_Static_assert(WIRE_LEN_GIMBAL_SEND == 9U, "GimbalSend 线格式必须为 9 字节");
_Static_assert(WIRE_LEN_GIMBAL_RECV == 8U, "GimbalRecv 线格式必须为 8 字节");
_Static_assert(WIRE_LEN_FIX_CONTROL == 25U, "FixControlData 线格式必须为 25 字节（★关键包）");
_Static_assert(WIRE_LEN_CONTROL == 5U, "ControlData 线格式必须为 5 字节");
_Static_assert(WIRE_LEN_ADDITIONAL == 5U, "AdditionalData 线格式必须为 5 字节");
_Static_assert(WIRE_LEN_GAME_STATUS == 3U, "GameStatus 线格式必须为 3 字节");
_Static_assert(WIRE_LEN_CHASSIS == 12U, "ChassisSpeed 线格式必须为 12 字节");
_Static_assert(WIRE_LEN_SENTRY_STATE == 20U, "SentryState 线格式必须为 20 字节");
_Static_assert(WIRE_LEN_IMU == 24U, "ImuData 线格式必须为 24 字节");
_Static_assert(WIRE_LEN_YAW == 4U, "YawData 线格式必须为 4 字节");
_Static_assert(SEASKY_TX_BUF_SIZE == 210U, "组帧缓冲区必须为 210 字节（200 payload + 10 开销）");
_Static_assert(SEASKY_FRAME_OVERHEAD == 10U, "帧固定开销必须为 10 字节");

/* —— 全 float / 全 uint8 结构体：自然对齐，sizeof 恰等于线格式 —— */
_Static_assert(sizeof(ChassisSpeed) == WIRE_LEN_CHASSIS, "ChassisSpeed 应自然对齐为 12 字节");
_Static_assert(sizeof(SentryState) == WIRE_LEN_SENTRY_STATE, "SentryState 应自然对齐为 20 字节");
_Static_assert(sizeof(ImuData) == WIRE_LEN_IMU, "ImuData 应自然对齐为 24 字节");
_Static_assert(sizeof(YawData) == WIRE_LEN_YAW, "YawData 应自然对齐为 4 字节");
_Static_assert(sizeof(GimbalRecv) == WIRE_LEN_GIMBAL_RECV, "GimbalRecv 应自然对齐为 8 字节");
_Static_assert(sizeof(AdditionalData) == WIRE_LEN_ADDITIONAL, "AdditionalData 应自然对齐为 5 字节");

/* —— float/uint8 混排结构体：sizeof ≥ 线格式（padding 说明见上）—— */
_Static_assert(sizeof(FixControlData) >= WIRE_LEN_FIX_CONTROL, "FixControlData 内存布局不得小于 25B");
_Static_assert(sizeof(HeartbeatHostToMcu) >= WIRE_LEN_HEARTBEAT_HOST, "HeartbeatHostToMcu 内存布局不得小于 7B");
_Static_assert(sizeof(HeartbeatMcuToHost) >= WIRE_LEN_HEARTBEAT_MCU, "HeartbeatMcuToHost 内存布局不得小于 5B");
_Static_assert(sizeof(GimbalSend) >= WIRE_LEN_GIMBAL_SEND, "GimbalSend 内存布局不得小于 9B");
_Static_assert(sizeof(ControlData) >= WIRE_LEN_CONTROL, "ControlData 内存布局不得小于 5B");
_Static_assert(sizeof(GameStatus) >= WIRE_LEN_GAME_STATUS, "GameStatus 内存布局不得小于 3B");

/* ============================ pack：结构体 → 线格式 ============================ */

/**
 * @brief 序列化 HeartbeatHostToMcu（7 字节）
 * @param out 输出缓冲区（至少 7 字节，不可为 NULL）
 * @param hb  源结构体（不可为 NULL）
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_heartbeat_host(uint8_t *out, const HeartbeatHostToMcu *hb);

/**
 * @brief 序列化 HeartbeatMcuToHost（5 字节）
 * @param out 输出缓冲区（至少 5 字节）
 * @param hb  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_heartbeat_mcu(uint8_t *out, const HeartbeatMcuToHost *hb);

/**
 * @brief 序列化 GimbalSend（9 字节）
 * @param out 输出缓冲区（至少 9 字节）
 * @param gs  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_gimbal_send(uint8_t *out, const GimbalSend *gs);

/**
 * @brief 序列化 GimbalRecv（8 字节）
 * @param out 输出缓冲区（至少 8 字节）
 * @param gr  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_gimbal_recv(uint8_t *out, const GimbalRecv *gr);

/**
 * @brief 序列化 FixControlData（25 字节）
 * @param out 输出缓冲区（至少 25 字节）
 * @param fc  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_fix_control(uint8_t *out, const FixControlData *fc);

/**
 * @brief 序列化 ControlData（5 字节）
 * @param out 输出缓冲区（至少 5 字节）
 * @param cd  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_control(uint8_t *out, const ControlData *cd);

/**
 * @brief 序列化 AdditionalData（5 字节）
 * @param out 输出缓冲区（至少 5 字节）
 * @param ad  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_additional(uint8_t *out, const AdditionalData *ad);

/**
 * @brief 序列化 GameStatus（3 字节）
 * @param out 输出缓冲区（至少 3 字节）
 * @param gs  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_game_status(uint8_t *out, const GameStatus *gs);

/**
 * @brief 序列化 ChassisSpeed（12 字节）
 * @param out 输出缓冲区（至少 12 字节）
 * @param cs  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_chassis(uint8_t *out, const ChassisSpeed *cs);

/**
 * @brief 序列化 SentryState（20 字节）
 * @param out 输出缓冲区（至少 20 字节）
 * @param ss  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_sentry_state(uint8_t *out, const SentryState *ss);

/**
 * @brief 序列化 ImuData（24 字节）
 * @param out 输出缓冲区（至少 24 字节）
 * @param imu 源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_imu(uint8_t *out, const ImuData *imu);

/**
 * @brief 序列化 YawData（4 字节）
 * @param out 输出缓冲区（至少 4 字节）
 * @param yd  源结构体
 * @return 写入字节数；参数非法返回 0
 */
uint16_t seasky_pack_yaw(uint8_t *out, const YawData *yd);

/* ============================ unpack：线格式 → 结构体 ============================ */

/**
 * @brief 反序列化 HeartbeatHostToMcu
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 7）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_heartbeat_host(HeartbeatHostToMcu *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 HeartbeatMcuToHost
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 5）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_heartbeat_mcu(HeartbeatMcuToHost *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 GimbalSend
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 9）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_gimbal_send(GimbalSend *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 GimbalRecv
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 8）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_gimbal_recv(GimbalRecv *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 FixControlData
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 25）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_fix_control(FixControlData *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 ControlData
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 5）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_control(ControlData *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 AdditionalData
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 5）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_additional(AdditionalData *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 GameStatus
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 3）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_game_status(GameStatus *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 ChassisSpeed
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 12）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_chassis(ChassisSpeed *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 SentryState
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 20）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_sentry_state(SentryState *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 ImuData
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 24）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_imu(ImuData *out, const uint8_t *payload, uint16_t len);

/**
 * @brief 反序列化 YawData
 * @param out     输出结构体（不可为 NULL）
 * @param payload 线格式载荷（不可为 NULL）
 * @param len     载荷字节数（必须 ≥ 4）
 * @return true 成功；参数非法或长度不足返回 false
 */
bool seasky_unpack_yaw(YawData *out, const uint8_t *payload, uint16_t len);

/* ============================ 组帧 ============================ */

/**
 * @brief 按 Seasky 帧格式组一帧（含 CRC8/CRC16，Flags 固定 0x0000）
 * @param out     输出缓冲区（至少 len + SEASKY_FRAME_OVERHEAD 字节）
 * @param msg_id  消息 ID
 * @param payload 载荷数据（len==0 时允许为 NULL）
 * @param len     载荷长度（必须 ≤ SEASKY_MAX_PAYLOAD）
 * @return 总帧字节数（10 + len）；参数非法返回 0
 */
uint16_t seasky_build_frame(uint8_t *out, uint16_t msg_id, const uint8_t *payload, uint16_t len);

/**
 * @brief 消息 ID 转可读名称（表驱动查找）
 * @param msg_id 消息 ID
 * @return 常量字符串；未知消息返回 "unknown"
 */
const char *msg_id_name(uint16_t msg_id);

#ifdef __cplusplus
}
#endif

#endif /* PROTOCOL_H */
