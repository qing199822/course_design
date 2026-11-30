/**
 * @file    hal_host.c
 * @brief   基础设施层实现 —— 主机端 HAL（单调时钟 / 发送统计 / 空临界区）
 *
 * 复用来源：本地真实项目 docs/mcu_reference/hal_uart.h 的接口定义。
 * 主机端适配：
 *   - hal_get_tick_ms() 用 clock_gettime(CLOCK_MONOTONIC) 实现，避免
 *     系统墙钟被 NTP 调整导致时间倒退；
 *   - hal_enter_critical()/hal_exit_critical() 为空操作（单线程程序）；
 *   - hal_send() 只累计发送统计，不写控制台，避免污染演示输出。
 */
#define _POSIX_C_SOURCE 199309L

#include "hal_host.h"

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/** @brief 单调时钟起点（hal_init 记录） */
static struct timespec s_t0;

/** @brief HAL 是否已初始化 */
static bool s_inited;

/** @brief 累计发送帧数 */
static uint32_t s_tx_frames;

/** @brief 累计发送字节数 */
static uint32_t s_tx_bytes;

void hal_init(void)
{
    (void)clock_gettime(CLOCK_MONOTONIC, &s_t0);
    s_tx_frames = 0U;
    s_tx_bytes = 0U;
    s_inited = true;
}

uint32_t hal_get_tick_ms(void)
{
    struct timespec now;
    int64_t delta_ns;
    int64_t ms;

    if (!s_inited) {
        hal_init();
    }

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    delta_ns = ((int64_t)now.tv_sec - (int64_t)s_t0.tv_sec) * 1000000000LL +
               ((int64_t)now.tv_nsec - (int64_t)s_t0.tv_nsec);
    if (delta_ns < 0) {
        delta_ns = 0;
    }
    ms = delta_ns / 1000000LL;
    return (uint32_t)(ms & 0xFFFFFFFFLL);
}

void hal_send(const uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0U) {
        return;
    }
    /* 主机端无真实串口：仅统计，便于验证指令下发链路是否工作 */
    s_tx_frames++;
    s_tx_bytes += (uint32_t)len;
}

void hal_enter_critical(void)
{
    /* 主机端单线程：空操作（与 MCU 端关闭中断的语义等价） */
}

void hal_exit_critical(void)
{
    /* 主机端单线程：空操作 */
}

void hal_get_tx_stats(uint32_t *frames, uint32_t *bytes)
{
    if (frames != NULL) {
        *frames = s_tx_frames;
    }
    if (bytes != NULL) {
        *bytes = s_tx_bytes;
    }
}
