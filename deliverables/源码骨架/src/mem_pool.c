/**
 * @file    mem_pool.c
 * @brief   基础设施层实现 —— 定长块内存池（空闲链表，O(1) 分配/释放）
 *
 * 实现要点：
 *   - 初始化时把静态区按 block_size 切成 block_count 块，用块首部存放
 *     next 指针，从后向前串成空闲链表（保证分配顺序可预测，便于测试）；
 *   - 分配 = 摘链头（O(1)）；释放 = 压链头（O(1)）；
 *   - 释放时校验地址必须落在池内且按 block_size 对齐，防止误释放；
 *   - 非线程安全（主机单线程；MCU 端由调用者加临界区）。
 */
#include "mem_pool.h"

#include <stddef.h>
#include <stdint.h>

void pool_init(MemPool *pool, void *area, uint16_t block_size, uint16_t block_count)
{
    uint16_t i;

    if (pool == NULL) {
        return;
    }

    pool->base = (uint8_t *)area;
    pool->block_size = block_size;
    pool->block_count = block_count;
    pool->free_list = NULL;
    pool->used = 0U;

    /* 参数校验：块必须能容纳 next 指针，且块数为正 */
    if (area == NULL || block_size < (uint16_t)sizeof(MemBlock) || block_count == 0U) {
        pool->base = NULL;
        pool->block_size = 0U;
        pool->block_count = 0U;
        return;
    }

    /* 从后向前挂链：alloc 时先返回低地址块 */
    for (i = block_count; i > 0U; i--) {
        MemBlock *blk = (MemBlock *)(void *)(pool->base + (size_t)(i - 1U) * block_size);
        blk->next = pool->free_list;
        pool->free_list = blk;
    }
}

void *pool_alloc(MemPool *pool)
{
    MemBlock *blk;

    if (pool == NULL || pool->free_list == NULL) {
        return NULL;
    }

    blk = pool->free_list;
    pool->free_list = blk->next;
    blk->next = NULL;
    pool->used++;
    return (void *)blk;
}

void pool_free(MemPool *pool, void *p)
{
    uintptr_t base;
    uintptr_t addr;
    uintptr_t offset;

    if (pool == NULL || p == NULL || pool->base == NULL || pool->block_size == 0U) {
        return;
    }

    base = (uintptr_t)pool->base;
    addr = (uintptr_t)p;
    if (addr < base) {
        return;
    }

    offset = addr - base;
    if ((offset % (uintptr_t)pool->block_size) != 0U) {
        return; /* 非块首地址，拒绝释放，防止链表破坏 */
    }
    if (offset / (uintptr_t)pool->block_size >= (uintptr_t)pool->block_count) {
        return; /* 超出池范围，拒绝释放 */
    }

    {
        MemBlock *blk = (MemBlock *)p;
        blk->next = pool->free_list;
        pool->free_list = blk;
    }
    if (pool->used > 0U) {
        pool->used--;
    }
}

uint16_t pool_used(const MemPool *pool)
{
    if (pool == NULL) {
        return 0U;
    }
    return pool->used;
}
