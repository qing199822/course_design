/**
 * @file    parser.h
 * @brief   协议层 —— 解帧有限状态机（FSM）+ 重同步 + 半帧超时
 *
 * 复用来源：本地真实项目 docs/mcu_reference/seasky_protocol.c 中的
 * seasky_process()/seasky_try_complete_header()/seasky_resync_from_buffer()。
 *
 * 移植适配点：
 *   1. 原实现从 ring buffer 中逐字节读取并驱动状态机；本设计把“单字节
 *      推进”抽象为 parser_feed_byte()，既供主循环批量处理使用，也便于
 *      单元测试直接注入字节序列（无需构造 ring buffer 内容）；
 *   2. 原实现的时间戳来自 hal_get_tick_ms()，本设计把 now_ms 作为参数传入，
 *      使超时逻辑可被测试精确控制；
 *   3. 修正原参考实现 seasky_try_complete_header() 中 for 循环内 continue
 *      的作用域问题：原代码在找到候选 0xA5 后 continue 的是 for 而非 while(1)，
 *      导致候选帧未重新校验就落入重置分支；本实现改为“找到候选 → 返回外层
 *      迭代继续校验”，语义与原注释一致；
 *   4. 新增 rx_oversize / rx_resync 计数，满足可观测性要求（NFR2）。
 *
 * 状态机：
 * @code
 *   IDLE --0xA5--> GOT_HEADER --收到4字节且CRC8通过--> GOT_CRC8 --帧收齐且CRC16通过--> 回调
 *     ^                 |                                  |
 *     |                 +---- 长度超限/CRC8错 --> 重同步 <--+--- CRC16错 --> 重同步
 *     +------------------- 找不到下一个0xA5 / 超时 100ms ---+
 * @endcode
 */
#ifndef PARSER_H
#define PARSER_H

#include <stdbool.h>
#include <stdint.h>

#include "protocol.h"
#include "ringbuf.h"

/** @brief 解帧状态机状态 */
typedef enum {
    PARSER_IDLE = 0,     /**< 等待帧头 0xA5 */
    PARSER_GOT_HEADER,   /**< 已收到帧头，等待 2B 长度 + CRC8 */
    PARSER_GOT_CRC8      /**< 头部校验通过，等待帧体 + CRC16 */
} ParserState;

/** @brief 解帧统计（用于可观测性与演示输出） */
typedef struct {
    uint32_t rx_frames;    /**< 成功解析并交付的帧数 */
    uint32_t rx_crc8_err;  /**< 帧头 CRC-8 错误次数 */
    uint32_t rx_crc16_err; /**< 整帧 CRC-16 错误次数 */
    uint32_t rx_oversize;  /**< 长度域超过 SEASKY_MAX_PAYLOAD 的次数 */
    uint32_t rx_resync;    /**< 重同步（丢弃噪声、寻找下一帧头）次数 */
    uint32_t rx_overflow;  /**< 环形缓冲溢出丢弃字节数（快照） */
} ParserStats;

/**
 * @brief 完整帧回调
 * @param user    用户上下文（AppCtx 指针）
 * @param msg_id  消息 ID
 * @param flags   帧标志（当前固定 0，预留扩展）
 * @param payload 载荷数据指针（指向 Parser 内部缓冲区，回调返回后失效）
 * @param len     载荷长度
 */
typedef void (*FrameCallback)(void *user, uint16_t msg_id, uint16_t flags,
                              const uint8_t *payload, uint16_t len);

/**
 * @brief 解帧器上下文
 *
 * buf 大小取 SEASKY_TX_BUF_SIZE（210B），足以容纳最大合法帧。
 */
typedef struct {
    RingBuffer *rb;             /**< 输入环形缓冲区（外部提供） */
    ParserState state;          /**< 当前状态机状态 */
    uint8_t buf[SEASKY_TX_BUF_SIZE]; /**< 组帧/接收暂存区 */
    uint16_t pos;               /**< buf 中已缓存字节数 */
    uint16_t expected_len;      /**< 期望的 payload 长度 */
    uint32_t last_byte_ms;      /**< 最近一次收到字节的时间戳（超时判定） */
    FrameCallback on_frame;     /**< 帧交付回调 */
    void *user;                 /**< 回调用户上下文 */
    ParserStats stats;          /**< 统计信息 */
} Parser;

/**
 * @brief 初始化解帧器
 * @param p  解帧器（不可为 NULL）
 * @param rb 输入环形缓冲区（可为 NULL，此时 parser_process 不取数据，
 *           仅 parser_feed_byte 可用于单元测试）
 * @param cb 帧交付回调（可为 NULL，此时只统计不交付）
 * @param user 回调用户上下文
 */
void parser_init(Parser *p, RingBuffer *rb, FrameCallback cb, void *user);

/**
 * @brief 从环形缓冲区批量取字节并推进状态机（主循环调用）
 * @param p      解帧器（不可为 NULL）
 * @param now_ms 当前时间戳（ms）
 * @return 本次调用成功交付的帧数（超过 65535 时截断）
 */
uint16_t parser_process(Parser *p, uint32_t now_ms);

/**
 * @brief 向状态机喂入一个字节（单元测试/单步调试用）
 * @param p      解帧器（不可为 NULL）
 * @param byte   输入字节
 * @param now_ms 当前时间戳（ms），用于半帧超时判定
 * @return true 表示该字节促成一次帧交付（回调已被调用）
 */
bool parser_feed_byte(Parser *p, uint8_t byte, uint32_t now_ms);

/**
 * @brief 复位状态机（丢弃半帧缓冲；统计计数保留）
 * @param p 解帧器（NULL 时直接返回）
 */
void parser_reset(Parser *p);

#endif /* PARSER_H */
