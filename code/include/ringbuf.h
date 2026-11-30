/**
 * @file    ringbuf.h
 * @brief   链路层 —— SPSC 环形字节缓冲区（1024B，2 的幂，位掩码取模）
 *
 * 复用来源：本地真实项目 docs/mcu_reference/ring_buffer.h（ISR 安全的 SPSC
 * 环形缓冲区）。移植到主机端后的适配点：
 *   1. 原实现的生产者接口名为 ring_buf_put_isr()，本课程设计约定为
 *      ring_buf_put()（语义不变：单生产者写入，不做加锁）；
 *   2. 临界区（hal_enter_critical/hal_exit_critical）在主机单线程实现中
 *      退化为空操作，因此消费端不再有中断屏蔽开销；
 *   3. 保留“留一个空槽判满”的设计，可用容量为 RING_BUF_SIZE - 1 字节。
 *
 * 线程模型（主机端为单线程，语义仍按经典 SPSC 书写，便于回移植 MCU）：
 *   - ring_buf_put():      生产者（主机端为回放/模拟源灌入线程）
 *   - ring_buf_get():      消费者（解帧主循环）
 *   - head 只由生产者写，tail 只由消费者写，volatile 保证可见性。
 */
#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief 环形缓冲区容量（必须是 2 的幂，便于用位掩码代替取模） */
#define RING_BUF_SIZE 1024U

/** @brief 下标掩码：index & RING_BUF_MASK 等价于 index % RING_BUF_SIZE */
#define RING_BUF_MASK (RING_BUF_SIZE - 1U)

/* 编译期检查：容量必须是大于 1 的 2 的幂 */
_Static_assert((RING_BUF_SIZE > 1U) && ((RING_BUF_SIZE & (RING_BUF_SIZE - 1U)) == 0U),
               "RING_BUF_SIZE 必须是 2 的幂");

/**
 * @brief SPSC 环形缓冲区结构体
 *
 * buffer 为静态数组，不依赖动态内存；head/tail 为 16 位下标；
 * overflow_count 累计“缓冲区满导致丢弃的字节数”，供错误观测。
 */
typedef struct {
    uint8_t buffer[RING_BUF_SIZE];      /**< 字节存储区 */
    volatile uint16_t head;             /**< 生产者写指针 */
    volatile uint16_t tail;             /**< 消费者读指针 */
    volatile uint32_t overflow_count;   /**< 累计溢出丢弃字节数 */
} RingBuffer;

/**
 * @brief 初始化环形缓冲区（清空 head/tail/溢出计数）
 * @param rb 待初始化的缓冲区（NULL 时直接返回）
 */
void ring_buf_init(RingBuffer *rb);

/**
 * @brief 写入一个字节（单生产者调用，无临界区）
 * @param rb   目标环形缓冲区（不可为 NULL）
 * @param byte 待写入字节
 * @return true 写入成功；false 缓冲区满（同时 overflow_count++）
 */
bool ring_buf_put(RingBuffer *rb, uint8_t byte);

/**
 * @brief 读取一个字节（单消费者调用）
 * @param rb   源环形缓冲区（不可为 NULL）
 * @param byte 输出参数：读出的字节（不可为 NULL）
 * @return true 读取成功；false 缓冲区为空
 */
bool ring_buf_get(RingBuffer *rb, uint8_t *byte);

/**
 * @brief 批量读取字节（单消费者调用，减少函数调用开销）
 * @param rb      源环形缓冲区（不可为 NULL）
 * @param out     输出缓冲区（不可为 NULL）
 * @param max_len 最多读取字节数
 * @return 实际读取的字节数（0 表示缓冲区为空）
 */
uint16_t ring_buf_get_batch(RingBuffer *rb, uint8_t *out, uint16_t max_len);

/**
 * @brief 查询当前可读字节数（瞬时快照，仅用于监控/调试）
 * @param rb 目标环形缓冲区（NULL 返回 0）
 * @return 可读字节数
 */
uint16_t ring_buf_available(const RingBuffer *rb);

/**
 * @brief 查询当前空闲字节数（瞬时快照，仅用于监控/调试）
 * @param rb 目标环形缓冲区（NULL 返回 0）
 * @return 空闲字节数（最多 RING_BUF_SIZE - 1）
 */
uint16_t ring_buf_free(const RingBuffer *rb);

/**
 * @brief 清空缓冲区（head/tail 归零；不清零 overflow_count）
 * @param rb 目标环形缓冲区（NULL 时直接返回）
 */
void ring_buf_flush(RingBuffer *rb);

#endif /* RINGBUF_H */
