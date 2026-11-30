/**
 * @file    command_queue.c
 * @brief   数据管理层实现 —— 指令队列（FIFO + 优先级堆骨架）
 *
 * 已实现：
 *   - cmd_init：清空队列并复位模块内静态内存池；
 *   - cmd_push：priority == 0 的普通指令从内存池取节点，尾插 FIFO；
 *   - cmd_pop：FIFO 出队（拷贝节点内容到 out 后回收节点）；
 *   - cmd_pending：堆元素数 + FIFO 链长度。
 *
 * TODO（答辩前必须完成）：
 *   - cmd_push 的优先级堆入堆（尾部插入 + 上浮，priority 大顶堆）；
 *   - cmd_pop 的堆顶出队（堆尾换顶 + 下沉）。
 *   见 code/README.md「待实现清单」第 5 组。
 *
 * 说明：契约结构体 CommandQueue 未包含内存池指针，因此本模块使用
 * .c 内静态内存池（512B × 64 块）；单实例场景下与 AppCtx 的内存在同一进程，
 * 语义等价且避免修改契约。
 */
#include "command_queue.h"

#include <string.h>

#include "mem_pool.h"

/** @brief 指令节点内存池块数 */
#define CMD_POOL_BLOCKS 64U

/* 编译期确认池块能容纳一个指令节点 */
_Static_assert(POOL_BLOCK_SIZE >= sizeof(CmdNode), "内存池块必须能容纳 CmdNode");

/** @brief 指令节点静态内存区（8 字节对齐） */
static _Alignas(8) uint8_t s_cmd_area[(size_t)POOL_BLOCK_SIZE * CMD_POOL_BLOCKS];

/** @brief 指令节点内存池 */
static MemPool s_cmd_pool;

void cmd_init(CommandQueue *q)
{
    if (q == NULL) {
        return;
    }
    (void)memset(q, 0, sizeof(*q));
    pool_init(&s_cmd_pool, s_cmd_area, (uint16_t)POOL_BLOCK_SIZE, (uint16_t)CMD_POOL_BLOCKS);
}

bool cmd_push(CommandQueue *q, const CmdNode *node)
{
    CmdNode *slot;

    if (q == NULL || node == NULL) {
        return false;
    }
    if (node->len > (uint16_t)CMD_PAYLOAD_MAX) {
        return false;
    }

    if (node->priority > 0U) {
        uint16_t i;
        if (q->heap_size >= CMD_HEAP_CAP) return false;
        slot = (CmdNode *)pool_alloc(&s_cmd_pool);
        if (slot == NULL) return false;
        *slot = *node; slot->next = NULL;
        i = q->heap_size++;
        q->heap[i] = slot;
        while (i > 0U) {
            uint16_t parent = (uint16_t)((i - 1U) / 2U);
            if (q->heap[parent]->priority >= q->heap[i]->priority) break;
            slot = q->heap[parent]; q->heap[parent] = q->heap[i]; q->heap[i] = slot;
            i = parent;
        }
        q->enqueued++;
        return true;
    }

    slot = (CmdNode *)pool_alloc(&s_cmd_pool);
    if (slot == NULL) {
        return false;
    }

    *slot = *node;
    slot->next = NULL;

    /* 尾插 FIFO，O(1) */
    if (q->fifo_tail == NULL) {
        q->fifo_head = slot;
        q->fifo_tail = slot;
    } else {
        q->fifo_tail->next = slot;
        q->fifo_tail = slot;
    }
    q->enqueued++;
    return true;
}

bool cmd_pop(CommandQueue *q, CmdNode *out)
{
    CmdNode *node;

    if (q == NULL || out == NULL) {
        return false;
    }

    if (q->heap_size > 0U) {
        uint16_t i = 0U;
        node = q->heap[0];
        *out = *node; out->next = NULL;
        q->heap_size--;
        if (q->heap_size > 0U) {
            q->heap[0] = q->heap[q->heap_size];
            while (1) {
                uint16_t left = (uint16_t)(2U * i + 1U);
                uint16_t right = (uint16_t)(left + 1U);
                uint16_t largest = i;
                CmdNode *tmp;
                if (left < q->heap_size && q->heap[left]->priority > q->heap[largest]->priority) largest = left;
                if (right < q->heap_size && q->heap[right]->priority > q->heap[largest]->priority) largest = right;
                if (largest == i) break;
                tmp = q->heap[i]; q->heap[i] = q->heap[largest]; q->heap[largest] = tmp;
                i = largest;
            }
        }
        q->heap[q->heap_size] = NULL;
        pool_free(&s_cmd_pool, node);
        q->dequeued++;
        return true;
    }

    if (q->fifo_head == NULL) {
        return false;
    }

    node = q->fifo_head;
    q->fifo_head = node->next;
    if (q->fifo_head == NULL) {
        q->fifo_tail = NULL;
    }

    *out = *node; /* 拷贝节点内容，调用者无需感知内存池 */
    out->next = NULL;
    pool_free(&s_cmd_pool, node);
    q->dequeued++;
    return true;
}

uint16_t cmd_pending(const CommandQueue *q)
{
    uint16_t fifo_count = 0U;
    const CmdNode *node;

    if (q == NULL) {
        return 0U;
    }

    for (node = q->fifo_head; node != NULL; node = node->next) {
        fifo_count++;
    }
    return (uint16_t)(q->heap_size + fifo_count);
}
