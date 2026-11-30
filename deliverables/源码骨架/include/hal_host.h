/**
 * @file    hal_host.h
 * @brief   基础设施层 —— 主机端硬件抽象层（HAL）
 *
 * 对应本地真实项目 docs/mcu_reference/hal_uart.h 的 4 个核心函数：
 *   hal_init / hal_send / hal_get_tick_ms / hal_enter_critical / hal_exit_critical。
 *
 * 移植适配说明（答辩要点）：
 *   1. MCU 端 hal_get_tick_ms 来自 SysTick，主机端改用
 *      clock_gettime(CLOCK_MONOTONIC) 计算单调毫秒时基（不受系统时间调整影响）；
 *   2. MCU 端临界区用于关中断保护，主机端为单线程程序，故
 *      hal_enter_critical/hal_exit_critical 退化为空操作（ringbuf 的临界区
 *      语义在主机端保持不变，仅开销为 0）；
 *   3. MCU 端 hal_uart_send 把字节写入 UART 寄存器/DMA，主机端
 *      只做发送统计（便于验证组帧下发链路），不向控制台输出，避免污染
 *      演示输出。
 *
 * 若移植回真实串口，只需替换本文件实现，协议层/数据管理层无需修改（NFR3）。
 */
#ifndef HAL_HOST_H
#define HAL_HOST_H

#include <stdint.h>

/**
 * @brief 初始化 HAL（记录单调时钟起点，清零发送统计）
 */
void hal_init(void);

/**
 * @brief 发送一帧原始字节（主机端实现：仅累计发送统计）
 * @param data 待发送数据（NULL 或 len==0 时忽略）
 * @param len  字节数
 */
void hal_send(const uint8_t *data, uint16_t len);

/**
 * @brief 获取单调毫秒时基（自 hal_init 起）
 * @return 毫秒时间戳（uint32_t，约 49.7 天回绕，差值计算天然安全）
 */
uint32_t hal_get_tick_ms(void);

/**
 * @brief 进入临界区（主机单线程实现：空操作）
 */
void hal_enter_critical(void);

/**
 * @brief 退出临界区（主机单线程实现：空操作）
 */
void hal_exit_critical(void);

/**
 * @brief 查询主机 HAL 的发送统计（诊断用）
 * @param frames 输出：累计发送帧数（可为 NULL）
 * @param bytes  输出：累计发送字节数（可为 NULL）
 */
void hal_get_tx_stats(uint32_t *frames, uint32_t *bytes);

#endif /* HAL_HOST_H */
