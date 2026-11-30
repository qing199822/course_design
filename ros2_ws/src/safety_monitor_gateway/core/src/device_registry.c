/**
 * @file    device_registry.c
 * @brief   数据管理层实现 —— 设备注册表（64 桶哈希表 + FNV-1a + 链地址法）
 *
 * 已实现：插入/更新、查找、计数、遍历。
 * TODO  ：reg_remove（删除）与 reg_rehash（负载因子超阈值再散列），
 *         见 code/README.md「待实现清单」第 1 组，答辩前必须完成。
 *
 * 设计说明：
 *   - 哈希函数 FNV-1a（32 位），对 2 字节 key 逐字节处理，末尾乘质数；
 *   - 桶数 64 为 2 的幂，取桶下标用 h & (REG_BUCKETS - 1)；
 *   - 节点来自 .c 内静态节点池（REG_NODE_CAP 个），避免运行期 malloc；
 *   - 链表头插 O(1)；查找平均 O(1)、最坏 O(n)（全部冲突时）。
 */
#include "device_registry.h"

#include <string.h>

/** @brief 静态节点池（单实例场景；reg_init 复位） */
static DeviceEntry s_nodes[REG_NODE_CAP];

/** @brief 静态节点池已用数量 */
static uint16_t s_node_used;
static uint16_t s_free_nodes[REG_NODE_CAP];
static uint16_t s_free_count;

/**
 * @brief 计算 2 字节 key 的 FNV-1a 32 位哈希
 * @param key 主键
 * @return 32 位哈希值
 */
static uint32_t reg_hash(uint16_t key)
{
    uint32_t h = 2166136261U;

    h = (h ^ (uint32_t)(key & 0x00FFU)) * 16777619U;
    h = (h ^ (uint32_t)((key >> 8) & 0x00FFU)) * 16777619U;
    return h;
}

void reg_init(DeviceRegistry *r)
{
    if (r == NULL) {
        return;
    }
    (void)memset(r->buckets, 0, sizeof(r->buckets));
    r->count = 0U;
    s_node_used = 0U;
    s_free_count = 0U;
    (void)memset(s_nodes, 0, sizeof(s_nodes));
}

bool reg_update(DeviceRegistry *r, uint16_t key, float value, uint32_t ts_ms)
{
    uint32_t bucket;
    DeviceEntry *entry;

    if (r == NULL) {
        return false;
    }

    bucket = reg_hash(key) & (REG_BUCKETS - 1U);

    /* 先查找：键已存在则更新（不新建节点） */
    for (entry = r->buckets[bucket]; entry != NULL; entry = entry->next) {
        if (entry->key == key) {
            entry->last_ts_ms = ts_ms;
            entry->last_value = value;
            entry->frame_count++;
            return true;
        }
    }

    /* 键不存在：从静态节点池取节点并头插 */
    if (s_free_count > 0U) {
        entry = &s_nodes[s_free_nodes[--s_free_count]];
    } else {
        if (s_node_used >= (uint16_t)REG_NODE_CAP) return false;
        entry = &s_nodes[s_node_used++];
    }
    entry->key = key;
    entry->last_ts_ms = ts_ms;
    entry->frame_count = 1U;
    entry->last_value = value;
    entry->next = r->buckets[bucket];
    r->buckets[bucket] = entry;
    r->count++;
    return true;
}

const DeviceEntry *reg_find(const DeviceRegistry *r, uint16_t key)
{
    uint32_t bucket;
    const DeviceEntry *entry;

    if (r == NULL) {
        return NULL;
    }

    bucket = reg_hash(key) & (REG_BUCKETS - 1U);
    for (entry = r->buckets[bucket]; entry != NULL; entry = entry->next) {
        if (entry->key == key) {
            return entry;
        }
    }
    return NULL;
}

uint32_t reg_count(const DeviceRegistry *r)
{
    if (r == NULL) {
        return 0U;
    }
    return r->count;
}

void reg_foreach(const DeviceRegistry *r, void (*fn)(const DeviceEntry *, void *), void *user)
{
    uint32_t i;

    if (r == NULL || fn == NULL) {
        return;
    }

    for (i = 0U; i < (uint32_t)REG_BUCKETS; i++) {
        const DeviceEntry *entry;
        for (entry = r->buckets[i]; entry != NULL; entry = entry->next) {
            fn(entry, user);
        }
    }
}

bool reg_remove(DeviceRegistry *r, uint16_t key)
{
    uint32_t bucket;
    DeviceEntry **link;
    if (r == NULL) {
        return false;
    }
    bucket = reg_hash(key) & (REG_BUCKETS - 1U);
    link = &r->buckets[bucket];
    while (*link != NULL) {
        DeviceEntry *entry = *link;
        if (entry->key == key) {
            uint16_t index = (uint16_t)(entry - s_nodes);
            *link = entry->next;
            if (r->count > 0U) r->count--;
            if (index < REG_NODE_CAP && s_free_count < REG_NODE_CAP)
                s_free_nodes[s_free_count++] = index;
            (void)memset(entry, 0, sizeof(*entry));
            return true;
        }
        link = &entry->next;
    }
    return false;
}

bool reg_rehash_legacy(DeviceRegistry *r)
{
    if (r == NULL) {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 计算负载因子 count / REG_BUCKETS；
     *   2. 超过 0.75 时扩容（需把 buckets 改为动态数组或引入分代桶），
     *      重新计算每个条目桶下标并重排；
     *   3. 返回 true；无需扩容/未实现返回 false。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

bool reg_rehash(DeviceRegistry *r)
{
    DeviceEntry *live[REG_NODE_CAP];
    uint16_t n = 0U;
    uint32_t b;
    if (r == NULL || r->count * 4U <= REG_BUCKETS * 3U) return false;
    for (b = 0U; b < REG_BUCKETS; b++) {
        DeviceEntry *entry;
        for (entry = r->buckets[b]; entry != NULL && n < REG_NODE_CAP;
             entry = entry->next) live[n++] = entry;
    }
    (void)memset(r->buckets, 0, sizeof(r->buckets));
    while (n > 0U) {
        DeviceEntry *entry = live[--n];
        uint32_t bucket = reg_hash(entry->key) & (REG_BUCKETS - 1U);
        entry->next = r->buckets[bucket];
        r->buckets[bucket] = entry;
    }
    return true;
}
