/**
 * @file    ringbuf.c
 * @brief   链路层实现 —— SPSC 环形字节缓冲区
 *
 * 复用来源：本地真实项目 docs/mcu_reference/ring_buffer.c（ISR 安全 SPSC）。
 * 移植适配点：
 *   1. ring_buf_put_isr() → ring_buf_put()，单生产者语义不变；
 *   2. 消费侧临界区调用 hal_enter_critical/hal_exit_critical，
 *      主机端 HAL 实现为空操作，因此无中断屏蔽开销；
 *   3. “留一个空槽判满”与位掩码取模逻辑保持与原实现一致。
 *
 * 边界与正确性：
 *   - 满条件：(head + 1) & MASK == tail，即最多存 RING_BUF_SIZE - 1 字节；
 *   - 空条件：head == tail；
 *   - 下标回绕：& RING_BUF_MASK 自动回绕，16 位无符号运算无符号溢出问题。
 */
#include "ringbuf.h"

#include "hal_host.h"

void ring_buf_init(RingBuffer *rb)
{
    if (rb == NULL) {
        return;
    }
    rb->head = 0U;
    rb->tail = 0U;
    rb->overflow_count = 0U;
}

bool ring_buf_put(RingBuffer *rb, uint8_t byte)
{
    uint16_t next_head;

    if (rb == NULL) {
        return false;
    }

    next_head = (uint16_t)((rb->head + 1U) & RING_BUF_MASK);
    if (next_head == rb->tail) {
        /* 缓冲区满：丢弃当前字节并累计丢字节数（NFR2 可观测性） */
        rb->overflow_count++;
        return false;
    }

    rb->buffer[rb->head] = byte;
    rb->head = next_head;
    return true;
}

bool ring_buf_get(RingBuffer *rb, uint8_t *byte)
{
    bool ok = false;

    if (rb == NULL || byte == NULL) {
        return false;
    }

    hal_enter_critical();
    if (rb->tail != rb->head) {
        *byte = rb->buffer[rb->tail];
        rb->tail = (uint16_t)((rb->tail + 1U) & RING_BUF_MASK);
        ok = true;
    }
    hal_exit_critical();
    return ok;
}

uint16_t ring_buf_get_batch(RingBuffer *rb, uint8_t *out, uint16_t max_len)
{
    uint16_t count = 0U;

    if (rb == NULL || out == NULL) {
        return 0U;
    }

    hal_enter_critical();
    while ((count < max_len) && (rb->tail != rb->head)) {
        out[count] = rb->buffer[rb->tail];
        count++;
        rb->tail = (uint16_t)((rb->tail + 1U) & RING_BUF_MASK);
    }
    hal_exit_critical();
    return count;
}

uint16_t ring_buf_available(const RingBuffer *rb)
{
    uint16_t head;
    uint16_t tail;

    if (rb == NULL) {
        return 0U;
    }

    /* 先读到局部变量，避免读取期间被生产者修改导致半更新值 */
    head = rb->head;
    tail = rb->tail;
    return (uint16_t)((head - tail) & RING_BUF_MASK);
}

uint16_t ring_buf_free(const RingBuffer *rb)
{
    if (rb == NULL) {
        return 0U;
    }
    return (uint16_t)(RING_BUF_SIZE - 1U - ring_buf_available(rb));
}

void ring_buf_flush(RingBuffer *rb)
{
    if (rb == NULL) {
        return;
    }

    hal_enter_critical();
    rb->head = 0U;
    rb->tail = 0U;
    hal_exit_critical();
}
