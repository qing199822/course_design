/**
 * @file    test_main.c
 * @brief   轻量单元测试框架 + 各模块测试用例
 *
 * 设计：
 *   - 不使用第三方测试框架，用宏实现 CHECK / CHECK_NEAR 断言；
 *   - 每个用例函数执行失败断言时打印文件行号与表达式；
 *   - 已实现模块用例打印 [PASS]；TODO 模块用例打印 [SKIP (TODO)]；
 *   - 进程退出码 0 当且仅当 FAIL 数为 0（SKIP 不影响退出码）。
 *
 * 覆盖范围：common、crc、ringbuf、mem_pool、protocol（12 组 pack/unpack +
 * 组帧布局）、parser（正常/粘包/半包/CRC 错/超长/噪声/连续 0xA5/超时/
 * 溢出快照）、dispatch、registry、history、stats、cmd、log、sim、hal、
 * app 集成，以及 TODO 函数“参数校验 + 安全返回值”检查。
 *
 * 运行：make test（在 code/ 目录下执行，工作目录即 code/）。
 */
#define _POSIX_C_SOURCE 200809L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "alarm_engine.h"
#include "app.h"
#include "command_queue.h"
#include "common.h"
#include "crc.h"
#include "device_registry.h"
#include "dispatch.h"
#include "hal_host.h"
#include "log_store.h"
#include "mem_pool.h"
#include "parser.h"
#include "protocol.h"
#include "ringbuf.h"
#include "sim_source.h"
#include "stats.h"
#include "telemetry_history.h"

/* ============================ 测试计数与断言宏 ============================ */

static int g_pass;      /**< 通过的用例数 */
static int g_skip;      /**< 跳过（TODO）的用例数 */
static int g_fail;      /**< 失败的用例数 */
static int g_checks;    /**< 断言总数 */
static int g_case_fail; /**< 当前用例失败断言数 */
static int g_case_checks; /**< 当前用例断言数 */

/** @brief 布尔断言：失败时打印行号与表达式 */
#define CHECK(cond)                                                            \
    do {                                                                       \
        g_checks++;                                                            \
        g_case_checks++;                                                       \
        if (!(cond)) {                                                         \
            g_case_fail++;                                                     \
            printf("    [FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
        }                                                                      \
    } while (0)

/** @brief 浮点近似断言 */
#define CHECK_NEAR(a, b, eps)                                                  \
    do {                                                                       \
        double check_a = (double)(a);                                          \
        double check_b = (double)(b);                                          \
        CHECK((check_a - check_b <= (eps)) && (check_b - check_a <= (eps)));   \
    } while (0)

/** @brief 帧回调捕获上下文 */
typedef struct {
    uint16_t count;             /**< 已交付帧数 */
    uint16_t last_id;           /**< 最后一帧 MsgID */
    uint16_t last_flags;        /**< 最后一帧 flags */
    uint16_t last_len;          /**< 最后一帧载荷长度 */
    uint8_t last_payload[64];   /**< 最后一帧载荷副本 */
    uint16_t ids[16];           /**< 依次交付的 MsgID 序列 */
} Capture;

/**
 * @brief 测试用帧回调：记录帧信息
 * @param user    捕获上下文
 * @param msg_id  消息 ID
 * @param flags   帧标志
 * @param payload 载荷
 * @param len     载荷长度
 */
static void capture_on_frame(void *user, uint16_t msg_id, uint16_t flags,
                             const uint8_t *payload, uint16_t len)
{
    Capture *cap = (Capture *)user;

    if (cap == NULL) {
        return;
    }
    if (cap->count < 16U) {
        cap->ids[cap->count] = msg_id;
    }
    cap->count++;
    cap->last_id = msg_id;
    cap->last_flags = flags;
    cap->last_len = len;
    if (len > 0U && len <= (uint16_t)sizeof(cap->last_payload)) {
        (void)memcpy(cap->last_payload, payload, (size_t)len);
    }
}

/**
 * @brief 初始化一个带捕获回调的解帧器
 * @param p   解帧器
 * @param rb  环形缓冲
 * @param cap 捕获上下文
 */
static void parser_setup(Parser *p, RingBuffer *rb, Capture *cap)
{
    (void)memset(cap, 0, sizeof(*cap));
    ring_buf_init(rb);
    parser_init(p, rb, capture_on_frame, cap);
}

/**
 * @brief 按字节喂入一段数据
 * @param p 解帧器
 * @param d 数据
 * @param n 字节数
 * @param t 时间戳
 */
static void feed_bytes(Parser *p, const uint8_t *d, uint16_t n, uint32_t t)
{
    uint16_t i;
    for (i = 0U; i < n; i++) {
        (void)parser_feed_byte(p, d[i], t);
    }
}

/**
 * @brief 把两段字节拼接到 out，返回总长度
 * @param out 输出缓冲（容量需足够）
 * @param a   第一段
 * @param na  第一段长度
 * @param b   第二段
 * @param nb  第二段长度
 * @return 拼接后长度
 */
static uint16_t concat_bytes(uint8_t *out, const uint8_t *a, uint16_t na,
                             const uint8_t *b, uint16_t nb)
{
    if (na > 0U) {
        (void)memcpy(out, a, (size_t)na);
    }
    if (nb > 0U) {
        (void)memcpy(out + na, b, (size_t)nb);
    }
    return (uint16_t)(na + nb);
}

/* ============================ 参考实现（用于交叉验证） ============================ */

/**
 * @brief CRC-8 位运算参考实现（SHT75 多项式 0x31，初值 0）
 * @param d 数据
 * @param n 字节数
 * @return 校验值
 */
static uint8_t crc8_bitwise(const uint8_t *d, uint16_t n)
{
    uint8_t crc = 0U;
    uint16_t i;
    uint8_t bit;

    for (i = 0U; i < n; i++) {
        crc = (uint8_t)(crc ^ d[i]);
        for (bit = 0U; bit < 8U; bit++) {
            crc = (crc & 0x80U) ? (uint8_t)((uint8_t)(crc << 1) ^ 0x31U)
                                : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

/**
 * @brief CRC-16 位运算参考实现（反射多项式 0xA001，初值可指定）
 * @param init 初值
 * @param d    数据
 * @param n    字节数
 * @return 校验值
 */
static uint16_t crc16_bitwise(uint16_t init, const uint8_t *d, uint16_t n)
{
    uint16_t crc = init;
    uint16_t i;
    uint8_t bit;

    for (i = 0U; i < n; i++) {
        crc = (uint16_t)(crc ^ (uint16_t)d[i]);
        for (bit = 0U; bit < 8U; bit++) {
            crc = (crc & 1U) ? (uint16_t)((crc >> 1) ^ 0xA001U)
                             : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

/* ============================ 基础设施层用例 ============================ */

/** @brief 用例：common 小端读写与 NULL 安全 */
static void test_common_endian(void)
{
    uint8_t buf[4] = {0U, 0U, 0U, 0U};

    wr_u16_le(buf, 0x1234U);
    CHECK(buf[0] == 0x34U);
    CHECK(buf[1] == 0x12U);
    CHECK(rd_u16_le(buf) == 0x1234U);

    wr_u32_le(buf, 0x89ABCDEFU);
    CHECK(buf[0] == 0xEFU);
    CHECK(buf[1] == 0xCDU);
    CHECK(buf[2] == 0xABU);
    CHECK(buf[3] == 0x89U);
    CHECK(rd_u32_le(buf) == 0x89ABCDEFU);

    wr_f32_le(buf, 1.5f);
    CHECK(rd_f32_le(buf) == 1.5f);
    wr_f32_le(buf, -3.25f);
    CHECK(rd_f32_le(buf) == -3.25f);

    /* NULL 安全：返回 0，不崩溃 */
    CHECK(rd_u16_le(NULL) == 0U);
    CHECK(rd_u32_le(NULL) == 0U);
    CHECK(rd_f32_le(NULL) == 0.0f);
    wr_u16_le(NULL, 1U);
    wr_u32_le(NULL, 1U);
    wr_f32_le(NULL, 1.0f);
}

/** @brief 用例：CRC-8 查表与位运算参考实现一致 + 真实表值向量 */
static void test_crc8(void)
{
    const uint8_t vec[3] = {0xA5U, 0x19U, 0x00U};
    const uint8_t *nine = (const uint8_t *)"123456789";
    uint8_t seq[256];
    unsigned i;

    /*
     * 真实表值向量（以本地 crc8.c 的 SHT75 表实际计算为准）：
     * 本地 crc16.h 注释曾写 0x95，经独立位运算复算确认为笔误，实际为 0x6E。
     */
    CHECK(crc_8(vec, 3U) == 0x6EU);
    CHECK(crc_8(nine, 9U) == 0xA2U);
    CHECK(crc_8(NULL, 3U) == 0U);
    CHECK(crc_8(vec, 0U) == 0U);

    /* 全字节表交叉验证：查表版 == 位运算参考实现 */
    for (i = 0U; i < 256U; i++) {
        uint8_t one = (uint8_t)i;
        CHECK(crc_8(&one, 1U) == crc8_bitwise(&one, 1U));
    }

    /* 多字节序列交叉验证 */
    for (i = 0U; i < 256U; i++) {
        seq[i] = (uint8_t)((i * 7U) + 3U);
    }
    CHECK(crc_8(seq, 256U) == crc8_bitwise(seq, 256U));
}

/** @brief 用例：CRC-16 查表与位运算一致 + 0x4B37/0xBB3D 两种初值向量 */
static void test_crc16(void)
{
    const uint8_t *nine = (const uint8_t *)"123456789";
    uint16_t crc;
    uint16_t incremental;
    unsigned i;

    /*
     * 本协议族初值 0xFFFF（与本地 crc16.c / MCU 固件一致）：
     * crc_16("123456789") = 0x4B37（标准 CRC-16/MODBUS 校验值）。
     */
    CHECK(crc_16(nine, 9U) == 0x4B37U);
    CHECK(crc_16(nine, 9U) == crc16_bitwise(CRC_START_16, nine, 9U));
    CHECK(crc_16(NULL, 3U) == CRC_START_16);

    /*
     * 规格 §6.2 的标准 CRC-16/IBM(ARC) 向量 0xBB3D 对应初值 0x0000：
     * 用 update_crc_16 从 0 起算独立验证（说明“初值不同，校验值不同”）。
     */
    crc = 0U;
    for (i = 0U; i < 9U; i++) {
        crc = update_crc_16(crc, nine[i]);
    }
    CHECK(crc == 0xBB3DU);

    /* 增量计算与整段计算一致 */
    incremental = (uint16_t)CRC_START_16;
    for (i = 0U; i < 9U; i++) {
        incremental = update_crc_16(incremental, nine[i]);
    }
    CHECK(incremental == crc_16(nine, 9U));

    /* 全字节表交叉验证 */
    for (i = 0U; i < 256U; i++) {
        uint8_t one = (uint8_t)i;
        CHECK(crc_16(&one, 1U) == crc16_bitwise(CRC_START_16, &one, 1U));
    }
}

/** @brief 用例：环形缓冲空/满/回绕/溢出计数/批量读/清空 */
static void test_ringbuf(void)
{
    RingBuffer rb;
    uint8_t byte = 0U;
    uint8_t out[16];
    uint16_t i;
    const uint16_t cap = (uint16_t)(RING_BUF_SIZE - 1U);

    ring_buf_init(&rb);
    CHECK(ring_buf_available(&rb) == 0U);
    CHECK(ring_buf_free(&rb) == cap);

    /* 填满（容量 = SIZE-1），第 SIZE 个字节应失败并计入溢出 */
    for (i = 0U; i < cap; i++) {
        CHECK(ring_buf_put(&rb, (uint8_t)(i & 0xFFU)));
    }
    CHECK(ring_buf_available(&rb) == cap);
    CHECK(ring_buf_free(&rb) == 0U);
    CHECK(!ring_buf_put(&rb, 0xAAU));
    CHECK(rb.overflow_count == 1U);

    /* 回绕后按写入顺序读出 */
    for (i = 0U; i < cap; i++) {
        CHECK(ring_buf_get(&rb, &byte));
        CHECK(byte == (uint8_t)(i & 0xFFU));
    }
    CHECK(!ring_buf_get(&rb, &byte));
    CHECK(!ring_buf_get(NULL, &byte));
    CHECK(!ring_buf_get(&rb, NULL));
    CHECK(!ring_buf_put(NULL, 1U));

    /* 清空后可继续使用 */
    ring_buf_flush(&rb);
    CHECK(ring_buf_available(&rb) == 0U);
    for (i = 0U; i < 10U; i++) {
        CHECK(ring_buf_put(&rb, (uint8_t)i));
    }
    CHECK(ring_buf_get_batch(&rb, out, 5U) == 5U);
    CHECK(out[0] == 0U);
    CHECK(out[4] == 4U);
    CHECK(ring_buf_get_batch(&rb, out, 16U) == 5U);
    CHECK(out[0] == 5U);
    CHECK(ring_buf_get_batch(&rb, out, 16U) == 0U);
    CHECK(ring_buf_available(NULL) == 0U);
    CHECK(ring_buf_free(NULL) == 0U);
    ring_buf_flush(NULL);
}

/** @brief 用例：内存池分配/释放/耗尽/非法参数 */
static void test_mem_pool(void)
{
    static _Alignas(8) uint8_t area[(size_t)POOL_BLOCK_SIZE * 4U];
    MemPool pool;
    MemPool bad;
    void *p[4];
    uint16_t i;
    uint16_t used_before;

    pool_init(&pool, area, (uint16_t)POOL_BLOCK_SIZE, 4U);
    CHECK(pool_used(&pool) == 0U);

    for (i = 0U; i < 4U; i++) {
        p[i] = pool_alloc(&pool);
        CHECK(p[i] != NULL);
        CHECK(((uintptr_t)p[i] % 8U) == 0U);
    }
    CHECK(pool_used(&pool) == 4U);
    CHECK(p[0] != p[1] && p[1] != p[2] && p[2] != p[3] && p[0] != p[3]);
    CHECK(pool_alloc(&pool) == NULL); /* 耗尽 */

    /* 释放后可复用，LIFO 回链 */
    pool_free(&pool, p[2]);
    CHECK(pool_used(&pool) == 3U);
    CHECK(pool_alloc(&pool) == p[2]);
    CHECK(pool_used(&pool) == 4U);

    /* 非法释放（非块首地址）应被拒绝，used 不变 */
    used_before = pool_used(&pool);
    pool_free(&pool, (uint8_t *)p[0] + 1U);
    CHECK(pool_used(&pool) == used_before);

    /* 非法初始化：块小于 next 指针 → 池失效 */
    pool_init(&bad, area, 1U, 4U);
    CHECK(bad.base == NULL);
    CHECK(pool_alloc(&bad) == NULL);
    CHECK(pool_used(NULL) == 0U);
    pool_free(NULL, NULL);
    pool_free(&pool, NULL);
}

/* ============================ 协议层用例 ============================ */

/** @brief 用例：10 类消息 12 组 pack/unpack 往返一致 */
static void test_protocol_roundtrip(void)
{
    uint8_t buf[WIRE_LEN_FIX_CONTROL];

    /* 1) HeartbeatHostToMcu（7B） */
    {
        HeartbeatHostToMcu in = {.timestamp = 0x1234U, .battery = 0x56U,
                                 .life = 0x78U, .color = 1U,
                                 .bullet = 200U, .fault_flag = 0x0AU};
        HeartbeatHostToMcu out;
        CHECK(seasky_pack_heartbeat_host(buf, &in) == WIRE_LEN_HEARTBEAT_HOST);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_heartbeat_host(&out, buf, WIRE_LEN_HEARTBEAT_HOST));
        CHECK(out.timestamp == in.timestamp);
        CHECK(out.battery == in.battery);
        CHECK(out.life == in.life);
        CHECK(out.color == in.color);
        CHECK(out.bullet == in.bullet);
        CHECK(out.fault_flag == in.fault_flag);
    }

    /* 2) HeartbeatMcuToHost（5B） */
    {
        HeartbeatMcuToHost in = {.timestamp = 999U, .set_launch = 1U,
                                 .set_arm = 1U, .fault_flag = 2U};
        HeartbeatMcuToHost out;
        CHECK(seasky_pack_heartbeat_mcu(buf, &in) == WIRE_LEN_HEARTBEAT_MCU);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_heartbeat_mcu(&out, buf, WIRE_LEN_HEARTBEAT_MCU));
        CHECK(out.timestamp == in.timestamp);
        CHECK(out.set_launch == in.set_launch);
        CHECK(out.set_arm == in.set_arm);
        CHECK(out.fault_flag == in.fault_flag);
    }

    /* 3) GimbalSend（9B） */
    {
        GimbalSend in = {.yaw = 1.25f, .pitch = -0.5f, .fire = 1U};
        GimbalSend out;
        CHECK(seasky_pack_gimbal_send(buf, &in) == WIRE_LEN_GIMBAL_SEND);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_gimbal_send(&out, buf, WIRE_LEN_GIMBAL_SEND));
        CHECK(out.yaw == in.yaw);
        CHECK(out.pitch == in.pitch);
        CHECK(out.fire == in.fire);
    }

    /* 4) GimbalRecv（8B） */
    {
        GimbalRecv in = {.yaw = 2.5f, .pitch = 0.125f};
        GimbalRecv out;
        CHECK(seasky_pack_gimbal_recv(buf, &in) == WIRE_LEN_GIMBAL_RECV);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_gimbal_recv(&out, buf, WIRE_LEN_GIMBAL_RECV));
        CHECK(out.yaw == in.yaw);
        CHECK(out.pitch == in.pitch);
    }

    /* 5) FixControlData（25B，★关键包） */
    {
        FixControlData in = {.yaw = 1.0f, .pitch = 2.0f, .fire = 1U,
                             .vx = 3.0f, .vy = 4.0f, .vz = 5.0f, .spin = 6.0f};
        FixControlData out;
        CHECK(seasky_pack_fix_control(buf, &in) == WIRE_LEN_FIX_CONTROL);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_fix_control(&out, buf, WIRE_LEN_FIX_CONTROL));
        CHECK(out.yaw == in.yaw);
        CHECK(out.pitch == in.pitch);
        CHECK(out.fire == in.fire);
        CHECK(out.vx == in.vx);
        CHECK(out.vy == in.vy);
        CHECK(out.vz == in.vz);
        CHECK(out.spin == in.spin);
    }

    /* 6) ControlData（5B） */
    {
        ControlData in = {.velocity_top = 15.5f, .shoot = 1U};
        ControlData out;
        CHECK(seasky_pack_control(buf, &in) == WIRE_LEN_CONTROL);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_control(&out, buf, WIRE_LEN_CONTROL));
        CHECK(out.velocity_top == in.velocity_top);
        CHECK(out.shoot == in.shoot);
    }

    /* 7) AdditionalData（5B） */
    {
        AdditionalData in = {.launch = 1U, .arm = 0U, .base_hp_our = 80U,
                             .base_hp_enemy = 20U, .judge_warning = 2U};
        AdditionalData out;
        CHECK(seasky_pack_additional(buf, &in) == WIRE_LEN_ADDITIONAL);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_additional(&out, buf, WIRE_LEN_ADDITIONAL));
        CHECK(out.launch == in.launch);
        CHECK(out.arm == in.arm);
        CHECK(out.base_hp_our == in.base_hp_our);
        CHECK(out.base_hp_enemy == in.base_hp_enemy);
        CHECK(out.judge_warning == in.judge_warning);
    }

    /* 8) GameStatus（3B） */
    {
        GameStatus in = {.stage_remain_time = 420U, .game_progress = 4U};
        GameStatus out;
        CHECK(seasky_pack_game_status(buf, &in) == WIRE_LEN_GAME_STATUS);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_game_status(&out, buf, WIRE_LEN_GAME_STATUS));
        CHECK(out.stage_remain_time == in.stage_remain_time);
        CHECK(out.game_progress == in.game_progress);
    }

    /* 9) ChassisSpeed（12B） */
    {
        ChassisSpeed in = {.vx = 0.5f, .vy = -0.25f, .vz = 0.0f};
        ChassisSpeed out;
        CHECK(seasky_pack_chassis(buf, &in) == WIRE_LEN_CHASSIS);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_chassis(&out, buf, WIRE_LEN_CHASSIS));
        CHECK(out.vx == in.vx);
        CHECK(out.vy == in.vy);
        CHECK(out.vz == in.vz);
    }

    /* 10) SentryState（20B） */
    {
        SentryState in = {.battery = 88.5f, .life = 200.0f, .color = 1.0f,
                          .bullet = 300.0f, .fault_flag = 0.0f};
        SentryState out;
        CHECK(seasky_pack_sentry_state(buf, &in) == WIRE_LEN_SENTRY_STATE);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_sentry_state(&out, buf, WIRE_LEN_SENTRY_STATE));
        CHECK(out.battery == in.battery);
        CHECK(out.life == in.life);
        CHECK(out.color == in.color);
        CHECK(out.bullet == in.bullet);
        CHECK(out.fault_flag == in.fault_flag);
    }

    /* 11) ImuData（24B） */
    {
        ImuData in = {.vx = 0.1f, .vy = 0.2f, .vz = 0.3f,
                      .ax = 0.0f, .ay = 0.0f, .az = 9.8f};
        ImuData out;
        CHECK(seasky_pack_imu(buf, &in) == WIRE_LEN_IMU);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_imu(&out, buf, WIRE_LEN_IMU));
        CHECK(out.vx == in.vx);
        CHECK(out.vy == in.vy);
        CHECK(out.vz == in.vz);
        CHECK(out.az == in.az);
    }

    /* 12) YawData（4B） */
    {
        YawData in = {.yaw = -0.75f};
        YawData out;
        CHECK(seasky_pack_yaw(buf, &in) == WIRE_LEN_YAW);
        (void)memset(&out, 0, sizeof(out));
        CHECK(seasky_unpack_yaw(&out, buf, WIRE_LEN_YAW));
        CHECK(out.yaw == in.yaw);
    }

    /* 参数校验：NULL / 长度不足 */
    {
        YawData yd;
        CHECK(seasky_pack_yaw(NULL, NULL) == 0U);
        CHECK(!seasky_unpack_yaw(&yd, NULL, 4U));
        CHECK(!seasky_unpack_yaw(&yd, buf, 3U));
        CHECK(!seasky_unpack_yaw(NULL, buf, 4U));
        CHECK(seasky_pack_heartbeat_host(NULL, NULL) == 0U);
    }
}

/** @brief 用例：线格式精确布局（小端、字段顺序）与组帧/消息名 */
static void test_protocol_wire_layout(void)
{
    FixControlData fc = {.yaw = 1.0f, .pitch = 2.0f, .fire = 1U,
                         .vx = 3.0f, .vy = 4.0f, .vz = 5.0f, .spin = 6.0f};
    uint8_t fb[WIRE_LEN_FIX_CONTROL];
    YawData yd = {.yaw = 1.25f};
    uint8_t payload[WIRE_LEN_YAW];
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint8_t big[SEASKY_MAX_PAYLOAD + 1U];
    uint16_t n;
    uint16_t i;

    /* fix_control 线序：[yaw:4][pitch:4][fire:1][vx:4][vy:4][vz:4][spin:4] */
    CHECK(seasky_pack_fix_control(fb, &fc) == WIRE_LEN_FIX_CONTROL);
    CHECK(fb[0] == 0x00U && fb[1] == 0x00U && fb[2] == 0x80U && fb[3] == 0x3FU); /* 1.0f */
    CHECK(fb[4] == 0x00U && fb[5] == 0x00U && fb[6] == 0x00U && fb[7] == 0x40U); /* 2.0f */
    CHECK(fb[8] == 1U);                                                          /* fire */
    CHECK(fb[9] == 0x00U && fb[10] == 0x00U && fb[11] == 0x40U && fb[12] == 0x40U); /* 3.0f */
    CHECK(fb[21] == 0x00U && fb[22] == 0x00U && fb[23] == 0xC0U && fb[24] == 0x40U); /* 6.0f */

    /* 组帧：Header + Len + CRC8 + MsgID + Flags + Payload + CRC16 */
    (void)seasky_pack_yaw(payload, &yd);
    n = seasky_build_frame(frame, (uint16_t)MSG_YAW, payload, (uint16_t)WIRE_LEN_YAW);
    CHECK(n == (uint16_t)(WIRE_LEN_YAW + SEASKY_FRAME_OVERHEAD));
    CHECK(frame[0] == (uint8_t)SEASKY_HEADER);
    CHECK(rd_u16_le(&frame[1]) == WIRE_LEN_YAW);
    CHECK(frame[3] == crc_8(frame, 3U));
    CHECK(rd_u16_le(&frame[4]) == (uint16_t)MSG_YAW);
    CHECK(rd_u16_le(&frame[6]) == 0U);
    CHECK(rd_f32_le(&frame[8]) == 1.25f);
    CHECK(rd_u16_le(&frame[n - 2U]) == crc_16(frame, (uint16_t)(n - 2U)));

    /* 参数校验 */
    (void)memset(big, 0, sizeof(big));
    CHECK(seasky_build_frame(frame, (uint16_t)MSG_YAW, big,
                             (uint16_t)(SEASKY_MAX_PAYLOAD + 1U)) == 0U);
    CHECK(seasky_build_frame(frame, (uint16_t)MSG_YAW, NULL, 1U) == 0U);
    CHECK(seasky_build_frame(NULL, (uint16_t)MSG_YAW, payload, 4U) == 0U);
    CHECK(seasky_build_frame(frame, (uint16_t)MSG_YAW, NULL, 0U) ==
          (uint16_t)SEASKY_FRAME_OVERHEAD);

    /* 消息名表 */
    CHECK(strcmp(msg_id_name((uint16_t)MSG_HEARTBEAT), "node_status") == 0);
    CHECK(strcmp(msg_id_name((uint16_t)MSG_FIX_CONTROL), "environment_aggregate") == 0);
    CHECK(strcmp(msg_id_name((uint16_t)MSG_SENTRY_STATE), "device_status") == 0);
    CHECK(strcmp(msg_id_name(0x99U), "unknown") == 0);

    (void)i;
}

/* ============================ 解帧状态机用例 ============================ */

/** @brief 构造一个合法的 yaw 帧，返回总字节数 */
static uint16_t build_yaw_frame(uint8_t *frame, float yaw)
{
    YawData yd;
    uint8_t payload[WIRE_LEN_YAW];

    yd.yaw = yaw;
    (void)seasky_pack_yaw(payload, &yd);
    return seasky_build_frame(frame, (uint16_t)MSG_YAW, payload, (uint16_t)WIRE_LEN_YAW);
}

/** @brief 用例：单帧解析 */
static void test_parser_single(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);
    n = build_yaw_frame(frame, 1.25f);
    feed_bytes(&p, frame, n, 10U);

    CHECK(cap.count == 1U);
    CHECK(cap.last_id == (uint16_t)MSG_YAW);
    CHECK(cap.last_flags == 0U);
    CHECK(cap.last_len == WIRE_LEN_YAW);
    CHECK(rd_f32_le(cap.last_payload) == 1.25f);
    CHECK(p.stats.rx_frames == 1U);
    CHECK(p.stats.rx_crc8_err == 0U);
    CHECK(p.stats.rx_crc16_err == 0U);
    CHECK(p.state == PARSER_IDLE);
}

/** @brief 用例：粘包（3 帧连续）一次喂入全部交付 */
static void test_parser_sticky(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t f1[SEASKY_TX_BUF_SIZE];
    uint8_t f2[SEASKY_TX_BUF_SIZE];
    uint8_t f3[SEASKY_TX_BUF_SIZE];
    uint8_t stream[3U * SEASKY_TX_BUF_SIZE];
    uint16_t n1;
    uint16_t n2;
    uint16_t n3;
    uint16_t total;

    HeartbeatMcuToHost hb = {.timestamp = 7U, .set_launch = 1U, .set_arm = 1U,
                             .fault_flag = 0U};
    GameStatus gs = {.stage_remain_time = 300U, .game_progress = 4U};
    uint8_t pl[WIRE_LEN_IMU];

    parser_setup(&p, &rb, &cap);

    n1 = build_yaw_frame(f1, 0.5f);
    n2 = seasky_pack_heartbeat_mcu(pl, &hb);
    n2 = seasky_build_frame(f2, (uint16_t)MSG_HEARTBEAT, pl, n2);
    n3 = seasky_pack_game_status(pl, &gs);
    n3 = seasky_build_frame(f3, (uint16_t)MSG_GAME_STATUS, pl, n3);

    total = concat_bytes(stream, f1, n1, f2, n2);
    total = concat_bytes(stream, stream, total, f3, n3);
    feed_bytes(&p, stream, total, 20U);

    CHECK(cap.count == 3U);
    CHECK(cap.ids[0] == (uint16_t)MSG_YAW);
    CHECK(cap.ids[1] == (uint16_t)MSG_HEARTBEAT);
    CHECK(cap.ids[2] == (uint16_t)MSG_GAME_STATUS);
    CHECK(p.stats.rx_frames == 3U);
}

/** @brief 用例：半包（同一帧分两段到达） */
static void test_parser_half_packet(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);
    n = build_yaw_frame(frame, -0.5f);
    feed_bytes(&p, frame, (uint16_t)(n - 3U), 10U);
    CHECK(cap.count == 0U);
    CHECK(p.state == PARSER_GOT_CRC8);
    CHECK(p.pos == (uint16_t)(n - 3U));

    feed_bytes(&p, &frame[n - 3U], 3U, 12U);
    CHECK(cap.count == 1U);
    CHECK(cap.last_id == (uint16_t)MSG_YAW);
    CHECK(p.state == PARSER_IDLE);
}

/** @brief 用例：帧头 CRC-8 错 → 重同步后恢复下一帧 */
static void test_parser_crc8_error(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t f1[SEASKY_TX_BUF_SIZE];
    uint8_t f2[SEASKY_TX_BUF_SIZE];
    uint8_t stream[2U * SEASKY_TX_BUF_SIZE];
    uint8_t pl[WIRE_LEN_HEARTBEAT_MCU];
    HeartbeatMcuToHost hb = {.timestamp = 100U, .set_launch = 1U, .set_arm = 1U,
                             .fault_flag = 0U};
    uint16_t n1;
    uint16_t n2;

    parser_setup(&p, &rb, &cap);
    n1 = seasky_pack_heartbeat_mcu(pl, &hb);
    n1 = seasky_build_frame(f1, (uint16_t)MSG_HEARTBEAT, pl, n1);
    f1[3] ^= 0xFFU; /* 破坏帧头 CRC-8 */
    n2 = build_yaw_frame(f2, 0.25f);
    (void)concat_bytes(stream, f1, n1, f2, n2);

    feed_bytes(&p, stream, (uint16_t)(n1 + n2), 30U);
    CHECK(p.stats.rx_crc8_err >= 1U);
    CHECK(p.stats.rx_resync >= 1U);
    CHECK(cap.count == 1U);
    CHECK(cap.last_id == (uint16_t)MSG_YAW);
}

/** @brief 用例：整帧 CRC-16 错 → 重同步后恢复下一帧 */
static void test_parser_crc16_error(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t f1[SEASKY_TX_BUF_SIZE];
    uint8_t f2[SEASKY_TX_BUF_SIZE];
    uint8_t stream[2U * SEASKY_TX_BUF_SIZE];
    uint16_t n1;
    uint16_t n2;

    parser_setup(&p, &rb, &cap);
    n1 = build_yaw_frame(f1, 0.25f);
    f1[n1 - 1U] ^= 0xFFU; /* 破坏帧尾 CRC-16 */
    n2 = build_yaw_frame(f2, -0.25f);
    (void)concat_bytes(stream, f1, n1, f2, n2);

    feed_bytes(&p, stream, (uint16_t)(n1 + n2), 40U);
    CHECK(p.stats.rx_crc16_err >= 1U);
    CHECK(p.stats.rx_resync >= 1U);
    CHECK(cap.count == 1U);
    CHECK(cap.last_id == (uint16_t)MSG_YAW);
}

/** @brief 用例：长度域超限 → 记为超长并重同步 */
static void test_parser_oversize(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t bad[4];
    uint8_t good[SEASKY_TX_BUF_SIZE];
    uint8_t stream[4U + SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);

    /* 伪造头：Len = 201（0x00C9），CRC-8 合法 */
    bad[0] = (uint8_t)SEASKY_HEADER;
    bad[1] = 0xC9U;
    bad[2] = 0x00U;
    bad[3] = crc_8(bad, 3U);

    n = build_yaw_frame(good, 1.0f);
    (void)concat_bytes(stream, bad, 4U, good, n);
    feed_bytes(&p, stream, (uint16_t)(n + 4U), 50U);

    CHECK(p.stats.rx_oversize >= 1U);
    CHECK(p.stats.rx_resync >= 1U);
    CHECK(cap.count == 1U);
    CHECK(cap.last_id == (uint16_t)MSG_YAW);
}

/** @brief 用例：纯噪声（0xFF）不产生帧，随后正常帧仍可解析 */
static void test_parser_noise(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t noise[200];
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);
    (void)memset(noise, 0xFF, sizeof(noise));
    feed_bytes(&p, noise, (uint16_t)sizeof(noise), 60U);
    CHECK(cap.count == 0U);
    CHECK(p.state == PARSER_IDLE);

    n = build_yaw_frame(frame, 0.125f);
    feed_bytes(&p, frame, n, 70U);
    CHECK(cap.count == 1U);
    CHECK(p.stats.rx_frames == 1U);
}

/** @brief 用例：连续 0xA5 噪声不崩溃、缓冲下标有界、可复位恢复 */
static void test_parser_all_a5(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t noise[24];
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);
    (void)memset(noise, (int)SEASKY_HEADER, sizeof(noise));
    feed_bytes(&p, noise, (uint16_t)sizeof(noise), 80U);

    CHECK(cap.count == 0U);
    CHECK(p.pos <= SEASKY_TX_BUF_SIZE);
    CHECK(p.stats.rx_oversize > 0U); /* 长度域为 0xA5A5 → 超长 */
    CHECK(p.stats.rx_resync > 0U);

    parser_reset(&p);
    CHECK(p.state == PARSER_IDLE);
    CHECK(p.pos == 0U);
    n = build_yaw_frame(frame, 0.5f);
    feed_bytes(&p, frame, n, 90U);
    CHECK(cap.count == 1U);
}

/** @brief 用例：半帧超时 100ms 复位（parser_process 空缓冲触发） */
static void test_parser_timeout(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;

    parser_setup(&p, &rb, &cap);
    n = build_yaw_frame(frame, 1.0f);

    /* 半帧后停滞 > 100ms：parser_process 在无字节输入时也应复位 */
    feed_bytes(&p, frame, 6U, 10U);
    CHECK(p.state == PARSER_GOT_CRC8);
    CHECK(cap.count == 0U);
    (void)parser_process(&p, 200U);
    CHECK(p.state == PARSER_IDLE);
    CHECK(p.pos == 0U);

    /* 复位后完整帧可正常交付 */
    feed_bytes(&p, frame, n, 300U);
    CHECK(cap.count == 1U);

    /* parser_feed_byte 内部同样执行超时：半帧 @500，新帧首字节 @700 触发复位 */
    feed_bytes(&p, frame, 6U, 500U);
    feed_bytes(&p, frame, n, 700U);
    CHECK(cap.count == 2U);
}

/** @brief 用例：parser_process 从环形缓冲取数并同步溢出快照 */
static void test_parser_process_ringbuf(void)
{
    RingBuffer rb;
    Parser p;
    Capture cap;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t n;
    uint16_t i;
    uint16_t delivered;

    parser_setup(&p, &rb, &cap);
    n = build_yaw_frame(frame, 2.0f);
    for (i = 0U; i < n; i++) {
        CHECK(ring_buf_put(&rb, frame[i]));
    }
    delivered = parser_process(&p, 5U);
    CHECK(delivered == 1U);
    CHECK(cap.count == 1U);
    CHECK(p.stats.rx_overflow == 0U);

    /* 强制环形缓冲溢出一次（容量 SIZE-1，写入 SIZE 字节），parser_process 应同步 overflow_count */
    for (i = 0U; i < (uint16_t)RING_BUF_SIZE; i++) {
        (void)ring_buf_put(&rb, 0xFFU);
    }
    CHECK(rb.overflow_count == 1U);
    (void)parser_process(&p, 6U);
    CHECK(p.stats.rx_overflow == 1U);
}

/* ============================ 数据管理层用例 ============================ */

/** @brief 用例：表驱动分发 + 注册表/历史写入 + 参数校验 */
static void test_dispatch(void)
{
    AppCtx app;
    uint8_t payload[WIRE_LEN_HEARTBEAT_MCU];
    HeartbeatMcuToHost hb = {.timestamp = 100U, .set_launch = 1U, .set_arm = 1U,
                             .fault_flag = 0U};
    TelemetryRecord rec;
    const DeviceEntry *entry;

    CHECK(app_init(&app, NULL, NULL));
    app.now_ms = 1234U;

    (void)seasky_pack_heartbeat_mcu(payload, &hb);
    CHECK(dispatch_frame(&app, (uint16_t)MSG_HEARTBEAT, 0U, payload,
                         (uint16_t)WIRE_LEN_HEARTBEAT_MCU));
    CHECK(reg_count(&app.reg) == 1U);
    CHECK(app.hist.count == 1U);
    CHECK(hist_get_at(&app.hist, 0U, &rec));
    CHECK(rec.ts_ms == 1234U);
    CHECK(rec.msg_id == (uint16_t)MSG_HEARTBEAT);
    CHECK_NEAR(rec.value, 100.0, 1e-6);

    entry = reg_find(&app.reg, (uint16_t)MSG_HEARTBEAT);
    CHECK(entry != NULL);
    CHECK(entry->frame_count == 1U);
    CHECK(entry->last_ts_ms == 1234U);

    /* 同键再次分发：只更新不新增 */
    CHECK(dispatch_frame(&app, (uint16_t)MSG_HEARTBEAT, 0U, payload,
                         (uint16_t)WIRE_LEN_HEARTBEAT_MCU));
    CHECK(reg_count(&app.reg) == 1U);
    entry = reg_find(&app.reg, (uint16_t)MSG_HEARTBEAT);
    CHECK(entry != NULL);
    CHECK(entry->frame_count == 2U);
    CHECK(app.hist.count == 2U);

    /* 未知消息 / 长度不符 → false */
    CHECK(!dispatch_frame(&app, 0x99U, 0U, payload, (uint16_t)WIRE_LEN_HEARTBEAT_MCU));
    CHECK(!dispatch_frame(&app, (uint16_t)MSG_HEARTBEAT, 0U, payload, 4U));

    /* dispatch_register_hooks 已绑定上下文：app 传 NULL 仍可分发 */
    CHECK(dispatch_frame(NULL, (uint16_t)MSG_HEARTBEAT, 0U, payload,
                         (uint16_t)WIRE_LEN_HEARTBEAT_MCU));
    CHECK(!dispatch_frame(NULL, 0x99U, 0U, payload, 5U));

    app_shutdown(&app);
}

/** @brief 用例：注册表插入/更新/查找/遍历/节点上限 */
static void test_registry(void)
{
    DeviceRegistry r;
    const DeviceEntry *entry;
    uint32_t i;

    reg_init(&r);
    CHECK(reg_count(&r) == 0U);
    CHECK(!reg_update(NULL, 1U, 1.0f, 1U));

    CHECK(reg_update(&r, 0x0102U, 1.5f, 100U));
    CHECK(reg_count(&r) == 1U);
    CHECK(reg_update(&r, 0x0102U, 2.5f, 200U));
    CHECK(reg_count(&r) == 1U);
    entry = reg_find(&r, 0x0102U);
    CHECK(entry != NULL);
    CHECK(entry->frame_count == 2U);
    CHECK(entry->last_value == 2.5f);
    CHECK(entry->last_ts_ms == 200U);

    CHECK(reg_update(&r, 0x0304U, 3.5f, 300U));
    CHECK(reg_count(&r) == 2U);
    CHECK(reg_find(&r, 0x9999U) == NULL);
    CHECK(reg_find(NULL, 0x0102U) == NULL);

    /* 静态节点池容量上限：REG_NODE_CAP 个不同键后继续插入返回 false */
    for (i = 0U; i < (uint32_t)REG_NODE_CAP; i++) {
        (void)reg_update(&r, (uint16_t)(0x8000U + i), (float)i, 1U);
    }
    CHECK(reg_count(&r) >= (uint32_t)REG_NODE_CAP);
    CHECK(!reg_update(&r, 0xF000U, 1.0f, 1U));

    reg_init(&r);
    CHECK(reg_count(&r) == 0U);
}

/** @brief 注册表遍历回调：统计条目数与累计帧数 */
static void reg_visit_cb(const DeviceEntry *entry, void *user)
{
    uint32_t *count = (uint32_t *)user;

    if (entry != NULL && count != NULL) {
        (*count)++;
    }
}

/** @brief 用例：注册表遍历 */
static void test_registry_foreach(void)
{
    DeviceRegistry r;
    uint32_t visited = 0U;

    reg_init(&r);
    CHECK(reg_update(&r, 0x01U, 1.0f, 1U));
    CHECK(reg_update(&r, 0x02U, 2.0f, 2U));
    CHECK(reg_update(&r, 0x03U, 3.0f, 3U));
    reg_foreach(&r, reg_visit_cb, &visited);
    CHECK(visited == 3U);
    reg_foreach(NULL, reg_visit_cb, &visited);
    reg_foreach(&r, NULL, &visited);
    CHECK(visited == 3U);
}

/** @brief 用例：遥测历史覆盖写与逻辑下标读取 */
static void test_history(void)
{
    TelemetryHistory h;
    TelemetryRecord rec;
    TelemetryRecord out;
    uint32_t i;
    bool ok;

    hist_init(&h);
    CHECK(h.count == 0U);
    CHECK(!hist_push(NULL, &rec));
    CHECK(!hist_push(&h, NULL));

    for (i = 0U; i < (uint32_t)HISTORY_CAP + 1U; i++) {
        rec.ts_ms = i + 1U;
        rec.msg_id = (uint16_t)MSG_YAW;
        rec.value = (float)i;
        ok = hist_push(&h, &rec);
        CHECK(ok);
    }
    CHECK(h.count == (uint16_t)HISTORY_CAP);
    CHECK(h.total == (uint32_t)HISTORY_CAP + 1U);

    CHECK(hist_get_at(&h, 0U, &out));
    CHECK(out.ts_ms == 2U); /* 最旧记录（ts=1）已被覆盖 */
    CHECK(hist_get_at(&h, (uint16_t)(HISTORY_CAP - 1U), &out));
    CHECK(out.ts_ms == (uint32_t)HISTORY_CAP + 1U);
    CHECK(!hist_get_at(&h, (uint16_t)HISTORY_CAP, &out));
    CHECK(!hist_get_at(&h, 0U, NULL));
    CHECK(!hist_get_at(NULL, 0U, &out));
}

static void test_completed_algorithms(void)
{
    DeviceRegistry r;
    TelemetryRecord tr, rows[4];
    TelemetryHistory h;
    WindowedStats s;
    AlarmEngine ae;
    AlarmRule rule;
    AlarmRecord alarms[4];
    CommandQueue q;
    CmdNode cmd, out;
    LogStore ls;
    LogRecord lr, logs[4];
    FILE *fp;
    char line[128];
    const char *log_path = "build/test_completed.log";
    const char *csv_path = "build/test_completed.csv";
    float fv;
    uint32_t i;

    /* registry removal and rebuild keep all entries searchable */
    reg_init(&r);
    for (i = 0U; i < 50U; i++) CHECK(reg_update(&r, (uint16_t)(1000U + i), (float)i, i));
    CHECK(reg_remove(&r, 1025U));
    CHECK(reg_find(&r, 1025U) == NULL);
    CHECK(reg_count(&r) == 49U);
    CHECK(!reg_remove(&r, 1025U));
    CHECK(reg_rehash(&r));
    for (i = 0U; i < 50U; i++) if (i != 25U) CHECK(reg_find(&r, (uint16_t)(1000U + i)) != NULL);

    /* history query uses the logical chronological order */
    hist_init(&h);
    for (i = 0U; i < 10U; i++) {
        tr.ts_ms = i * 10U; tr.msg_id = (uint16_t)MSG_YAW; tr.value = (float)i;
        CHECK(hist_push(&h, &tr));
    }
    CHECK(hist_range_by_time(&h, 25U, 65U, rows, 4U) == 4U);
    CHECK(rows[0].ts_ms == 30U && rows[3].ts_ms == 60U);

    /* monotonic queues and order statistics */
    stats_init(&s);
    stats_push(&s, 5.0f); stats_push(&s, 1.0f); stats_push(&s, 4.0f);
    stats_push(&s, 2.0f); stats_push(&s, 3.0f);
    CHECK(stats_min(&s) == 1.0f && stats_max(&s) == 5.0f);
    CHECK(stats_median(&s, &fv) && fv == 3.0f);
    CHECK(stats_percentile(&s, 0.8f, &fv) && fv == 4.0f);
    for (i = 0U; i < STATS_WINDOW; i++) stats_push(&s, (float)i);
    CHECK(stats_min(&s) == 0.0f && stats_max(&s) == 255.0f);

    /* hysteresis + duration + sorted drain */
    alarm_init(&ae);
    (void)memset(&rule, 0, sizeof(rule));
    rule.key = 7U; rule.hi = 10.0f; rule.lo = -10.0f;
    rule.hysteresis = 1.0f; rule.min_duration_ms = 100U; rule.level = ALARM_WARN;
    CHECK(alarm_add_rule(&ae, &rule));
    alarm_feed(&ae, 7U, 11.0f, 0U);
    CHECK(alarm_active(&ae) == 1U);
    alarm_feed(&ae, 7U, 11.0f, 99U);
    CHECK(ae.total_generated == 0U);
    alarm_feed(&ae, 7U, 11.0f, 100U);
    CHECK(ae.total_generated == 1U);
    alarm_feed(&ae, 7U, 9.0f, 101U);
    CHECK(alarm_active(&ae) == 0U);
    CHECK(alarm_drain(&ae, alarms, 4U) == 1U && alarms[0].level == ALARM_WARN);

    /* priority commands leave the highest priority first */
    cmd_init(&q); (void)memset(&cmd, 0, sizeof(cmd));
    cmd.msg_id = (uint16_t)MSG_YAW; cmd.len = 1U;
    cmd.priority = 2U; cmd.payload[0] = 2U; CHECK(cmd_push(&q, &cmd));
    cmd.priority = 5U; cmd.payload[0] = 5U; CHECK(cmd_push(&q, &cmd));
    cmd.priority = 0U; cmd.payload[0] = 0U; CHECK(cmd_push(&q, &cmd));
    CHECK(cmd_pop(&q, &out) && out.priority == 5U);
    CHECK(cmd_pop(&q, &out) && out.priority == 2U);
    CHECK(cmd_pop(&q, &out) && out.priority == 0U);

    /* index-backed time query and CSV export */
    (void)remove(log_path); (void)remove(csv_path);
    CHECK(log_open(&ls, log_path, true));
    for (i = 0U; i < 130U; i++) {
        (void)memset(&lr, 0, sizeof(lr)); lr.ts_ms = i; lr.msg_id = (uint16_t)MSG_YAW;
        lr.payload_len = 2U; lr.payload[0] = (uint8_t)i; lr.payload[1] = 0xABU;
        CHECK(log_append(&ls, &lr));
    }
    CHECK(log_flush_index(&ls) && ls.index_count == 3U);
    CHECK(log_query_range(&ls, 65U, 69U, logs, 4U));
    CHECK(log_query_range(&ls, 65U, 69U, logs, 4U) && logs[0].ts_ms == 65U);
    CHECK(log_export_csv(&ls, csv_path));
    log_close(&ls);
    fp = fopen(csv_path, "r"); CHECK(fp != NULL);
    if (fp != NULL) { CHECK(fgets(line, sizeof(line), fp) != NULL); CHECK(strstr(line, "ts_ms,msg_id,payload_hex") != NULL); fclose(fp); }
    (void)remove(log_path); (void)remove(csv_path);
}

/** @brief 用例：滑动窗口 avg/方差（已实现部分） */
static void test_stats_avg_variance(void)
{
    WindowedStats s;
    uint32_t i;
    uint32_t count;

    stats_init(&s);
    CHECK(s.count == 0U);
    CHECK(stats_avg(NULL) == 0.0f);
    CHECK(stats_variance(NULL) == 0.0f);
    CHECK(stats_avg(&s) == 0.0f);

    for (i = 1U; i <= 5U; i++) {
        stats_push(&s, (float)i);
    }
    CHECK(s.count == 5U);
    CHECK_NEAR(stats_avg(&s), 3.0, 1e-6);
    CHECK_NEAR(stats_variance(&s), 2.0, 1e-5);

    /* 超过窗口容量：只保留最近 STATS_WINDOW 个样本 */
    stats_reset(&s);
    for (i = 1U; i <= (uint32_t)STATS_WINDOW + 44U; i++) {
        stats_push(&s, (float)i);
    }
    count = (uint32_t)STATS_WINDOW;
    CHECK(s.count == (uint16_t)count);
    /* 窗口内样本为 45..300，均值 = (45+300)/2 = 172.5 */
    CHECK_NEAR(stats_avg(&s), 172.5, 1e-4);

    stats_reset(&s);
    CHECK(s.count == 0U);
    CHECK(stats_avg(&s) == 0.0f);
    stats_push(NULL, 1.0f);
}

/** @brief 用例：指令队列 FIFO 入队/出队/计数/长度校验 */
static void test_command_queue_fifo(void)
{
    CommandQueue q;
    CmdNode node;
    CmdNode out;
    uint8_t i;

    cmd_init(&q);
    CHECK(cmd_pending(&q) == 0U);
    CHECK(!cmd_push(NULL, &node));
    CHECK(!cmd_push(&q, NULL));

    (void)memset(&node, 0, sizeof(node));
    node.msg_id = (uint16_t)MSG_YAW;
    node.len = 4U;
    node.priority = 0U;
    node.enqueue_ms = 111U;
    for (i = 0U; i < 3U; i++) {
        node.payload[0] = i;
        CHECK(cmd_push(&q, &node));
    }
    CHECK(cmd_pending(&q) == 3U);
    CHECK(q.enqueued == 3U);

    (void)memset(&out, 0, sizeof(out));
    CHECK(cmd_pop(&q, &out));
    CHECK(out.payload[0] == 0U);
    CHECK(out.enqueue_ms == 111U);
    CHECK(cmd_pop(&q, &out));
    CHECK(out.payload[0] == 1U);
    CHECK(cmd_pop(&q, &out));
    CHECK(out.payload[0] == 2U);
    CHECK(q.dequeued == 3U);
    CHECK(cmd_pending(&q) == 0U);
    CHECK(!cmd_pop(&q, &out));
    CHECK(!cmd_pop(NULL, &out));
    CHECK(!cmd_pop(&q, NULL));
    CHECK(cmd_pending(NULL) == 0U);

    /* 载荷超长拒绝 */
    node.len = (uint16_t)(CMD_PAYLOAD_MAX + 1U);
    CHECK(!cmd_push(&q, &node));
}

/** @brief 用例：二进制日志创建/追加/重开/文件尺寸 */
static void test_log_store(void)
{
    LogStore ls;
    LogRecord rec;
    struct stat st;
    uint32_t i;
    const char *path = "build/test_log.bin";

    (void)remove(path);
    CHECK(!log_open(NULL, path, true));
    CHECK(!log_open(&ls, NULL, true));

    CHECK(log_open(&ls, path, true));
    CHECK(ls.fp != NULL);
    CHECK(ls.hdr.magic == LOG_MAGIC);
    CHECK(ls.hdr.record_size == (uint16_t)sizeof(LogRecord));

    for (i = 0U; i < 100U; i++) {
        (void)memset(&rec, 0, sizeof(rec));
        rec.ts_ms = i;
        rec.msg_id = (uint16_t)MSG_YAW;
        rec.payload_len = 4U;
        wr_f32_le(rec.payload, (float)i);
        CHECK(log_append(&ls, &rec));
    }
    CHECK(ls.hdr.record_count == 100U);
    log_close(&ls);
    CHECK(ls.fp == NULL);

    /* 重新打开：记录数与写偏移应从文件恢复 */
    CHECK(log_open(&ls, path, false));
    CHECK(ls.hdr.record_count == 100U);
    (void)memset(&rec, 0, sizeof(rec));
    rec.ts_ms = 100U;
    rec.msg_id = (uint16_t)MSG_HEARTBEAT;
    rec.payload_len = 5U;
    CHECK(log_append(&ls, &rec));
    log_close(&ls);

    CHECK(stat(path, &st) == 0);
    CHECK(st.st_size ==
          (off_t)(sizeof(LogHeader) + (101U * sizeof(LogRecord))));

    /* 非法输入 */
    CHECK(log_open(&ls, path, true));
    (void)memset(&rec, 0, sizeof(rec));
    rec.payload_len = (uint16_t)(sizeof(rec.payload) + 1U);
    CHECK(!log_append(&ls, &rec));
    CHECK(!log_append(NULL, &rec));
    log_close(&ls);
    log_close(NULL);
    CHECK(!log_open(&ls, "build/no_such_log_xyz.bin", false));

    (void)remove(path);
}

/** @brief 用例：回放数据源读块与计数 */
static void test_sim_source(void)
{
    const char *path = "build/test_sim.bin";
    FILE *fp;
    SimSource s;
    uint8_t buf[32];
    uint8_t i;
    uint16_t got;

    fp = fopen(path, "wb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        for (i = 0U; i < 100U; i++) {
            (void)fputc((int)i, fp);
        }
        (void)fclose(fp);
    }

    CHECK(!sim_open(NULL, path));
    CHECK(!sim_open(&s, NULL));
    CHECK(sim_open(&s, path));
    CHECK(sim_read(&s, buf, (uint16_t)sizeof(buf)) == 32U);
    CHECK(sim_read(&s, buf, (uint16_t)sizeof(buf)) == 32U);
    CHECK(sim_read(&s, buf, (uint16_t)sizeof(buf)) == 32U);
    got = sim_read(&s, buf, (uint16_t)sizeof(buf));
    CHECK(got == 4U);
    CHECK(sim_read(&s, buf, (uint16_t)sizeof(buf)) == 0U);
    CHECK(s.bytes_read == 100U);
    sim_close(&s);
    CHECK(s.fp == NULL);
    sim_close(NULL);
    CHECK(!sim_open(&s, "build/no_such_replay_xyz.bin"));

    (void)remove(path);
}

/** @brief 用例：主机 HAL 单调 tick 与发送统计 */
static void test_hal_host(void)
{
    struct timespec ts;
    uint32_t t1;
    uint32_t t2;
    uint32_t frames0;
    uint32_t bytes0;
    uint32_t frames1;
    uint32_t bytes1;
    uint8_t data[4] = {1U, 2U, 3U, 4U};

    hal_init();
    t1 = hal_get_tick_ms();
    ts.tv_sec = 0;
    ts.tv_nsec = 5L * 1000L * 1000L;
    (void)nanosleep(&ts, NULL);
    t2 = hal_get_tick_ms();
    CHECK(t2 >= t1);
    CHECK((t2 - t1) >= 3U);

    hal_get_tx_stats(&frames0, &bytes0);
    hal_send(data, 4U);
    hal_get_tx_stats(&frames1, &bytes1);
    CHECK(frames1 == frames0 + 1U);
    CHECK(bytes1 == bytes0 + 4U);
    hal_send(NULL, 4U);
    hal_send(data, 0U);
    hal_get_tx_stats(&frames1, &bytes1);
    CHECK(frames1 == frames0 + 1U);
    hal_enter_critical();
    hal_exit_critical();
}

/** @brief 用例：app 集成（50 帧干净回放 → 解析/历史/日志） */
static void test_app_integration(void)
{
    const char *replay_path = "build/test_replay.bin";
    const char *log_path = "build/test_app.log";
    AppCtx app;
    FILE *fp;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t frame_len;
    uint32_t total = 0U;
    uint32_t i;

    frame_len = build_yaw_frame(frame, 0.5f);
    fp = fopen(replay_path, "wb");
    CHECK(fp != NULL);
    if (fp != NULL) {
        for (i = 0U; i < 50U; i++) {
            CHECK(fwrite(frame, 1U, (size_t)frame_len, fp) == (size_t)frame_len);
            total += (uint32_t)frame_len;
        }
        (void)fclose(fp);
    }

    CHECK(app_init(&app, replay_path, log_path));
    CHECK(app.running);
    (void)app_run_replay(&app);

    CHECK(app.bytes_total == total);
    CHECK(app.frames_total == 50U);
    CHECK(app.hist.count == 50U);
    CHECK(reg_count(&app.reg) == 1U);
    CHECK(app.parser.stats.rx_crc8_err == 0U);
    CHECK(app.parser.stats.rx_crc16_err == 0U);
    CHECK(app.parser.stats.rx_overflow == 0U);
    CHECK(app.log.hdr.record_count == 50U);
    CHECK(app.cmdq.enqueued == 3U);
    CHECK(app.cmdq.dequeued == 3U);
    printf("    集成结果: 回放 %u 字节 → 解析 %u 帧，历史 %u 条，日志 %u 条\n",
           (unsigned)total, (unsigned)app.frames_total, (unsigned)app.hist.count,
           (unsigned)app.log.hdr.record_count);

    app_shutdown(&app);
    CHECK(!app.running);

    (void)remove(replay_path);
    (void)remove(log_path);
}

/**
 * @brief 用例：TODO 函数参数校验与安全返回值
 *
 * 本用例验证“未实现函数不崩溃、参数非法返回安全值”，确保答辩前
 * 骨架可稳定演示；TODO 功能本身的正确性由 SKIP 用例占位。
 */
static void test_todo_safe_values(void)
{
    DeviceRegistry r;
    TelemetryHistory h;
    WindowedStats s;
    AlarmEngine e;
    CommandQueue q;
    TelemetryRecord hist_out[2];
    AlarmRecord alarm_out[2];
    LogRecord log_out[2];
    CmdNode node;
    float fv = 0.0f;

    /* registry 删除/再散列：返回 false 安全值 */
    reg_init(&r);
    CHECK(!reg_remove(NULL, 1U));
    CHECK(!reg_remove(&r, 1U));
    CHECK(!reg_rehash(NULL));
    CHECK(!reg_rehash(&r));

    /* history 二分区间查询：参数非法或无数据返回 0 */
    hist_init(&h);
    CHECK(hist_range_by_time(NULL, 0U, 1U, hist_out, 2U) == 0U);
    CHECK(hist_range_by_time(&h, 0U, 1U, hist_out, 2U) == 0U);
    CHECK(hist_range_by_time(&h, 0U, 1U, NULL, 2U) == 0U);
    CHECK(hist_range_by_time(&h, 0U, 1U, hist_out, 0U) == 0U);
    CHECK(hist_range_by_time(&h, 2U, 1U, hist_out, 2U) == 0U);

    /* stats min/max/中位数/p95：无样本/参数非法返回安全值 */
    stats_init(&s);
    CHECK(stats_min(NULL) == 0.0f);
    CHECK(stats_max(NULL) == 0.0f);
    CHECK(stats_min(&s) == 0.0f);
    CHECK(stats_max(&s) == 0.0f);
    CHECK(!stats_median(NULL, &fv));
    CHECK(!stats_median(&s, NULL));
    CHECK(!stats_median(&s, &fv));
    CHECK(!stats_percentile(&s, 0.95f, &fv));
    stats_push(&s, 1.0f);
    CHECK(stats_median(&s, &fv) && fv == 1.0f);
    CHECK(stats_percentile(&s, 0.95f, &fv) && fv == 1.0f);
    CHECK(!stats_percentile(&s, 0.0f, &fv));
    CHECK(!stats_percentile(&s, 1.0f, &fv));
    CHECK(!stats_percentile(NULL, 0.95f, &fv));

    /* alarm 迟滞/持续时间/排序：空操作或返回 0 / false */
    alarm_init(&e);
    alarm_feed(NULL, 1U, 1.0f, 0U);
    alarm_feed(&e, 1U, 1.0f, 0U);
    CHECK(alarm_drain(NULL, alarm_out, 2U) == 0U);
    CHECK(alarm_drain(&e, NULL, 2U) == 0U);
    CHECK(alarm_drain(&e, alarm_out, 0U) == 0U);
    CHECK(alarm_drain(&e, alarm_out, 2U) == 0U);
    CHECK(alarm_active(NULL) == 0U);
    CHECK(alarm_active(&e) == 0U);

    /* cmd 优先级堆 */
    cmd_init(&q);
    (void)memset(&node, 0, sizeof(node));
    node.msg_id = (uint16_t)MSG_YAW;
    node.len = 4U;
    node.priority = 3U;
    CHECK(cmd_push(&q, &node));
    CHECK(cmd_pending(&q) == 1U);

    /* log 索引/查询/导出：参数非法或未实现返回 false */
    CHECK(!log_flush_index(NULL));
    CHECK(!log_query_range(NULL, 0U, 1U, log_out, 2U));
    CHECK(!log_export_csv(NULL, "build/test_export.csv"));
    CHECK(!log_export_csv(NULL, NULL));
}

/* ============================ 用例调度 ============================ */

/** @brief 单个用例执行器 */
static void run_case(const char *name, void (*fn)(void))
{
    g_case_fail = 0;
    g_case_checks = 0;
    fn();
    if (g_case_fail == 0) {
        g_pass++;
        printf("[PASS] %s（%d 项断言）\n", name, g_case_checks);
    } else {
        g_fail++;
        printf("[FAIL] %s（%d/%d 项断言失败）\n", name, g_case_fail, g_case_checks);
    }
}

int main(void)
{
    printf("========== Seasky 遥测数据管理 单元测试 ==========\n");

    printf("-- 基础设施层 --\n");
    run_case("common 小端读写/NULL 安全", test_common_endian);
    run_case("crc8 查表 vs 位运算 + 向量 0x6E", test_crc8);
    run_case("crc16 查表 vs 位运算 + 向量 0x4B37/0xBB3D", test_crc16);
    run_case("ringbuf 空/满/回绕/溢出/批量读", test_ringbuf);
    run_case("mem_pool 分配/释放/耗尽/非法参数", test_mem_pool);
    run_case("hal_host tick 单调/发送统计", test_hal_host);

    printf("-- 协议层 --\n");
    run_case("protocol 12 组 pack/unpack 往返", test_protocol_roundtrip);
    run_case("protocol 线格式布局/组帧/消息名", test_protocol_wire_layout);
    run_case("parser 单帧", test_parser_single);
    run_case("parser 粘包 3 帧", test_parser_sticky);
    run_case("parser 半包两段", test_parser_half_packet);
    run_case("parser CRC-8 错重同步", test_parser_crc8_error);
    run_case("parser CRC-16 错重同步", test_parser_crc16_error);
    run_case("parser 长度超限", test_parser_oversize);
    run_case("parser 纯噪声", test_parser_noise);
    run_case("parser 连续 0xA5", test_parser_all_a5);
    run_case("parser 半帧 100ms 超时", test_parser_timeout);
    run_case("parser 环形缓冲批量处理/溢出快照", test_parser_process_ringbuf);

    printf("-- 数据管理层 --\n");
    run_case("dispatch 表驱动分发/长度校验/钩子绑定", test_dispatch);
    run_case("registry 插入/更新/查找/节点上限", test_registry);
    run_case("registry 遍历", test_registry_foreach);
    run_case("history 覆盖写/逻辑下标", test_history);
    run_case("核心算法完成版", test_completed_algorithms);
    run_case("stats 均值/方差", test_stats_avg_variance);
    run_case("cmd 队列 FIFO", test_command_queue_fifo);
    run_case("log 创建/追加/重开/尺寸", test_log_store);
    run_case("sim 回放数据源", test_sim_source);
    run_case("app 集成（50 帧回放）", test_app_integration);
    run_case("TODO 函数参数校验/安全返回值", test_todo_safe_values);

    printf("-- 核心算法功能测试已启用 --\n");
    printf("\n总计: PASS %d, SKIP %d, FAIL %d，断言 %d 项\n", g_pass,
           g_skip, g_fail, g_checks);
    printf("结果: %s\n", (g_fail == 0) ? "ALL PASS" : "FAILED");

    return (g_fail == 0) ? 0 : 1;
}
