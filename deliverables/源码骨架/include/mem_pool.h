/**
 * @file    mem_pool.h
 * @brief   基础设施层 —— 定长块内存池（静态缓冲区切块 + 空闲链表）
 *
 * 设计目的：避免运行期频繁 malloc/free 带来的碎片与不确定延迟
 * （NFR1：内存占用静态）。内存池把一块静态字节区按 block_size 切块，
 * 用空闲链表（栈式）管理，分配/释放均为 O(1)。
 *
 * 使用约束：
 *   - area 必须按 8 字节对齐、大小 ≥ block_size * block_count；
 *   - block_size 必须 ≥ sizeof(MemBlock)（至少能存一个 next 指针）；
 *   - 本池为非线程安全实现（主机端单线程；MCU 端需外部临界区）。
 */
#ifndef MEM_POOL_H
#define MEM_POOL_H

#include <stdint.h>

/** @brief 池内单块大小（字节） */
#define POOL_BLOCK_SIZE 512U

/** @brief 池内块数量 */
#define POOL_BLOCK_COUNT 64U

/** @brief 空闲块链表节点（复用块首部存放 next 指针） */
typedef struct MemBlock {
    struct MemBlock *next; /**< 下一空闲块 */
} MemBlock;

/** @brief 定长块内存池 */
typedef struct {
    uint8_t *base;        /**< 静态内存区起始地址 */
    uint16_t block_size;  /**< 单块字节数 */
    uint16_t block_count; /**< 块总数 */
    MemBlock *free_list;  /**< 空闲块链表头 */
    uint16_t used;        /**< 已分配块数 */
} MemPool;

/**
 * @brief 初始化内存池并把所有块挂入空闲链表
 * @param pool        待初始化的内存池（不可为 NULL）
 * @param area        外部提供的静态内存区（不可为 NULL，需 8 字节对齐）
 * @param block_size  单块字节数（必须 ≥ sizeof(MemBlock)）
 * @param block_count 块数量（必须 > 0）
 */
void pool_init(MemPool *pool, void *area, uint16_t block_size, uint16_t block_count);

/**
 * @brief 分配一个块
 * @param pool 内存池（不可为 NULL）
 * @return 块地址；池耗尽或参数非法返回 NULL
 */
void *pool_alloc(MemPool *pool);

/**
 * @brief 释放一个块（归还空闲链表头部）
 * @param pool 内存池（不可为 NULL）
 * @param p    待释放块地址（NULL 或非本池地址时忽略）
 */
void pool_free(MemPool *pool, void *p);

/**
 * @brief 查询已分配块数
 * @param pool 内存池（NULL 返回 0）
 * @return 已分配块数
 */
uint16_t pool_used(const MemPool *pool);

#endif /* MEM_POOL_H */
