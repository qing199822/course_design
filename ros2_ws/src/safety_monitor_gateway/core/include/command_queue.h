/**
 * @file    command_queue.h
 * @brief   数据管理层 —— 指令队列（普通 FIFO + 紧急优先级堆）
 *
 * 设计：
 *   - priority == 0 的普通指令入链式 FIFO，O(1) 入队/出队；
 *   - priority > 0 的紧急指令入大顶堆（数组实现，下标 i 的父子为 2i+1/2i+2），
 *     按 priority 出堆，O(log n)；
 *   - 出队策略：先堆后 FIFO，保证紧急指令不被普通指令饿死；
 *   - 节点来自静态内存池（POOL_BLOCK_SIZE×CMD_POOL_BLOCKS），不依赖 malloc。
 *
 * 实现状态：
 *   - 已实现：cmd_init / cmd_push（FIFO 路径）/ cmd_pop（FIFO 路径）/ cmd_pending
 *   - TODO  ：cmd_push 的优先级堆入堆（上浮）与 cmd_pop 的堆顶出队（下沉）。
 *             见 code/README.md「待实现清单」第 5 组，答辩前必须完成。
 */
#ifndef COMMAND_QUEUE_H
#define COMMAND_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief 单条指令载荷上限（字节） */
#define CMD_PAYLOAD_MAX 32U

/** @brief 优先级堆容量 */
#define CMD_HEAP_CAP 32U

/** @brief 指令队列节点 */
typedef struct CmdNode {
    uint16_t msg_id;                 /**< 下发消息 ID */
    uint8_t payload[CMD_PAYLOAD_MAX];/**< 载荷 */
    uint16_t len;                    /**< 载荷长度 */
    uint8_t priority;                /**< 0=FIFO 普通，>0=堆调度紧急 */
    uint32_t enqueue_ms;             /**< 入队时间戳（用于统计延迟） */
    struct CmdNode *next;            /**< FIFO 链指针 */
} CmdNode;

/** @brief 指令队列 */
typedef struct {
    CmdNode *fifo_head;          /**< FIFO 头（出队端） */
    CmdNode *fifo_tail;          /**< FIFO 尾（入队端） */
    CmdNode *heap[CMD_HEAP_CAP]; /**< 大顶堆数组 */
    uint16_t heap_size;          /**< 堆元素数 */
    uint32_t enqueued;           /**< 累计入队数 */
    uint32_t dequeued;           /**< 累计出队数 */
} CommandQueue;

/**
 * @brief 初始化指令队列（清空 FIFO/堆/计数，复位静态节点池）
 * @param q 指令队列（NULL 时直接返回）
 */
void cmd_init(CommandQueue *q);

/**
 * @brief 指令入队（priority>0 入堆，否则入 FIFO）
 *
 * @todo 待实现（答辩前必须完成）：priority>0 时从内存池分配节点并插入
 *       大顶堆（尾部插入 + 上浮），维护 heap_size。当前骨架 FIFO 路径
 *       已实现；堆路径返回 false（安全值，不外泄半初始化节点）。
 *
 * @param q    指令队列（不可为 NULL）
 * @param node 指令内容（不可为 NULL，内部拷贝到池节点）
 * @return true 入队成功；false 参数非法、池耗尽或优先级堆未实现
 */
bool cmd_push(CommandQueue *q, const CmdNode *node);

/**
 * @brief 指令出队（先堆后 FIFO）
 *
 * @todo 待实现（答辩前必须完成）：heap_size>0 时弹出堆顶（堆尾换顶 +
 *       下沉），O(log n)。当前骨架 FIFO 路径已实现；堆非空时返回 false
 *       （保证不破坏优先级语义）。
 *
 * @param q   指令队列（不可为 NULL）
 * @param out 输出节点副本（不可为 NULL）
 * @return true 出队成功；false 队列为空/参数非法/优先级堆未实现
 */
bool cmd_pop(CommandQueue *q, CmdNode *out);

/**
 * @brief 查询待处理指令总数（堆 + FIFO）
 * @param q 指令队列（NULL 返回 0）
 * @return 待处理指令数
 */
uint16_t cmd_pending(const CommandQueue *q);

#endif /* COMMAND_QUEUE_H */
