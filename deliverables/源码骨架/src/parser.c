/**
 * @file    parser.c
 * @brief   协议层实现 —— 三态解帧有限状态机 + 重同步 + 半帧超时
 *
 * 复用来源：本地真实项目 docs/mcu_reference/seasky_protocol.c 的
 * seasky_process() / seasky_try_complete_header() / seasky_resync_from_buffer()。
 *
 * 移植适配点（与 header 注释一致）：
 *   1. 单字节推进抽象为 parser_feed_byte()，便于单元测试注入；
 *   2. now_ms 作为参数传入，超时判定可被测试精确控制；
 *   3. 修正参考实现中 for 内 continue 的作用域问题：本实现的
 *      parser_recover() 用 while(1) 迭代重新校验候选帧，避免递归
 *      （全 0xA5 噪声下最多回退 210 字节，不会栈溢出）；
 *   4. 增加 rx_oversize / rx_resync 计数，错误可观测。
 *
 * 复杂度：正常字节流每字节 O(1)；最坏（全 0xA5 噪声）每字节回扫当前
 * 缓冲（≤210B），即 O(n²) 上界但常数极小；由于每次回扫后缓冲大幅前移，
 * 实际摊还接近 O(n)，文档第四章将给出该界的讨论。
 */
#include "parser.h"

#include <string.h>

#include "common.h"
#include "crc.h"

/** @brief 判定头部（长度域 + CRC-8），成功则转 GOT_CRC8 并记录期望长度 */
static bool parser_check_header(Parser *p)
{
    uint16_t payload_len = rd_u16_le(&p->buf[1]);

    if (payload_len > SEASKY_MAX_PAYLOAD) {
        p->stats.rx_oversize++;
        return false;
    }
    if (crc_8(p->buf, 3U) != p->buf[3]) {
        p->stats.rx_crc8_err++;
        return false;
    }

    p->expected_len = payload_len;
    p->state = PARSER_GOT_CRC8;
    return true;
}

/**
 * @brief 头部/整帧校验失败后，在已缓存字节内寻找下一个 0xA5 重新同步
 *
 * 迭代实现：每次把候选项及其后续字节 memmove 到缓冲头部，重新判定头部；
 * 若候选头部再次失败则继续寻找，直到缓冲内无 0xA5（复位 IDLE）。
 * 每调用一次记 1 次重同步事件（rx_resync），便于演示与测试统计。
 */
static void parser_recover(Parser *p)
{
    p->stats.rx_resync++;

    for (;;) {
        uint16_t search_idx;
        uint16_t remaining;

        /* 从下标 1 开始搜索（下标 0 是当前被否定的候选帧头） */
        for (search_idx = 1U; search_idx < p->pos; search_idx++) {
            if (p->buf[search_idx] == (uint8_t)SEASKY_HEADER) {
                break;
            }
        }

        if (search_idx >= p->pos) {
            /* 缓冲内没有新的帧头候选：完全复位 */
            p->pos = 0U;
            p->expected_len = 0U;
            p->state = PARSER_IDLE;
            return;
        }

        remaining = (uint16_t)(p->pos - search_idx);
        (void)memmove(p->buf, &p->buf[search_idx], (size_t)remaining);
        p->pos = remaining;

        if (p->pos < 4U) {
            /* 候选帧头还不足 4 字节，等待后续字节到达后再判定 */
            p->state = PARSER_GOT_HEADER;
            return;
        }
        if (parser_check_header(p)) {
            return;
        }
        /* 候选帧头校验失败：继续在本缓冲内寻找下一个 0xA5 */
    }
}

/**
 * @brief 半帧超时：非 IDLE 且停滞超过 SEASKY_RX_TIMEOUT_MS 则复位
 *
 * uint32_t 无符号差值天然抗回绕（约 49.7 天）。
 * last_byte_ms == 0 表示尚未收到任何字节，此时不做超时判定。
 */
static void parser_apply_timeout(Parser *p, uint32_t now_ms)
{
    if (p->state == PARSER_IDLE) {
        return;
    }
    if (p->last_byte_ms == 0U) {
        return;
    }
    if ((uint32_t)(now_ms - p->last_byte_ms) > SEASKY_RX_TIMEOUT_MS) {
        parser_reset(p);
    }
}

/**
 * @brief 交付一帧（调用回调）并复位状态机
 * @return 恒为 true，便于 parser_feed_byte 直接返回
 */
static bool parser_deliver(Parser *p)
{
    uint16_t msg_id = rd_u16_le(&p->buf[4]);
    uint16_t flags = rd_u16_le(&p->buf[6]);
    const uint8_t *payload = &p->buf[8];

    p->stats.rx_frames++;
    if (p->on_frame != NULL) {
        p->on_frame(p->user, msg_id, flags, payload, p->expected_len);
    }

    p->pos = 0U;
    p->expected_len = 0U;
    p->state = PARSER_IDLE;
    return true;
}

/**
 * @brief 单字节推进状态机（内部函数）
 * @return true 表示该字节促成一次完整帧交付
 */
static bool parser_consume(Parser *p, uint8_t byte, uint32_t now_ms)
{
    p->last_byte_ms = now_ms;

    switch (p->state) {
    case PARSER_IDLE:
        if (byte == (uint8_t)SEASKY_HEADER) {
            p->buf[0] = byte;
            p->pos = 1U;
            p->state = PARSER_GOT_HEADER;
        }
        /* 非帧头字节：丢弃，继续搜索 */
        return false;

    case PARSER_GOT_HEADER:
        p->buf[p->pos] = byte;
        p->pos++;
        if (p->pos == 4U) {
            /* 已有 Header + Len(2) + CRC8，立即校验头部 */
            if (!parser_check_header(p)) {
                parser_recover(p);
            }
        }
        return false;

    case PARSER_GOT_CRC8: {
        uint16_t total_len = (uint16_t)(p->expected_len + SEASKY_FRAME_OVERHEAD);

        if (p->pos < total_len) {
            p->buf[p->pos] = byte;
            p->pos++;
        }

        if (p->pos >= total_len) {
            /* 帧收全：CRC-16 校验整帧（不含末尾 2 字节） */
            uint16_t calc = crc_16(p->buf, (uint16_t)(total_len - 2U));
            uint16_t recv = rd_u16_le(&p->buf[total_len - 2U]);

            if (calc == recv) {
                return parser_deliver(p);
            }
            p->stats.rx_crc16_err++;
            parser_recover(p);
        }
        return false;
    }

    default:
        /* 非法状态：复位，防止状态机卡死 */
        parser_reset(p);
        return false;
    }
}

void parser_init(Parser *p, RingBuffer *rb, FrameCallback cb, void *user)
{
    if (p == NULL) {
        return;
    }
    (void)memset(p, 0, sizeof(*p));
    p->rb = rb;
    p->on_frame = cb;
    p->user = user;
    p->state = PARSER_IDLE;
}

uint16_t parser_process(Parser *p, uint32_t now_ms)
{
    uint8_t chunk[64];
    uint16_t got;
    uint32_t before;

    if (p == NULL || p->rb == NULL) {
        return 0U;
    }

    /* 同步环形缓冲溢出统计（NFR2 可观测性） */
    p->stats.rx_overflow = p->rb->overflow_count;

    parser_apply_timeout(p, now_ms);

    before = p->stats.rx_frames;
    while ((got = ring_buf_get_batch(p->rb, chunk, (uint16_t)sizeof(chunk))) > 0U) {
        uint16_t i;
        for (i = 0U; i < got; i++) {
            (void)parser_consume(p, chunk[i], now_ms);
        }
    }

    {
        uint32_t delivered = p->stats.rx_frames - before;
        return (uint16_t)((delivered > 0xFFFFU) ? 0xFFFFU : delivered);
    }
}

bool parser_feed_byte(Parser *p, uint8_t byte, uint32_t now_ms)
{
    if (p == NULL) {
        return false;
    }
    parser_apply_timeout(p, now_ms);
    return parser_consume(p, byte, now_ms);
}

void parser_reset(Parser *p)
{
    if (p == NULL) {
        return;
    }
    p->pos = 0U;
    p->expected_len = 0U;
    p->last_byte_ms = 0U;
    p->state = PARSER_IDLE;
}
