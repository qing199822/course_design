/**
 * @file    device_registry.h
 * @brief   数据管理层 —— 设备注册表（哈希表 + 链地址法）
 *
 * 以 (MsgID) 或 (模块号<<8 | 设备号) 为键，维护每个在线设备/数据源
 * 的最近值、最近时间与累计帧数。64 个桶，哈希函数采用 FNV-1a。
 *
 * 实现状态：
 *   - 已实现：reg_init / reg_update（插入+更新）/ reg_find / reg_count / reg_foreach
 *   - TODO  ：reg_remove（删除）与 reg_rehash（负载因子超阈值再散列），
 *             见 code/README.md「待实现清单」第 1 组，答辩前必须完成。
 *
 * @note 静态节点池：为避免运行期 malloc，本骨架在 .c 内部维护
 *       REG_NODE_CAP 个 DeviceEntry 静态节点（单实例场景足够）。
 */
#ifndef DEVICE_REGISTRY_H
#define DEVICE_REGISTRY_H

#include <stdbool.h>
#include <stdint.h>

/** @brief 哈希桶数量（2 的幂，键 FNV-1a 结果取低 6 位） */
#define REG_BUCKETS 64U

/** @brief 静态节点池容量（避免运行期动态分配） */
#define REG_NODE_CAP 256U

/** @brief 设备注册表条目（链地址法节点） */
typedef struct DeviceEntry {
    uint16_t key;          /**< 主键：MsgID 或 (模块号<<8|设备号) */
    uint32_t last_ts_ms;   /**< 最近更新时间戳（ms） */
    uint32_t frame_count;  /**< 累计帧数 */
    float last_value;      /**< 最近一次数值（按消息类型取主指标） */
    struct DeviceEntry *next; /**< 同桶冲突链 */
} DeviceEntry;

/** @brief 设备注册表 */
typedef struct {
    DeviceEntry *buckets[REG_BUCKETS]; /**< 哈希桶数组 */
    uint32_t count;                    /**< 当前条目数 */
} DeviceRegistry;

/**
 * @brief 初始化注册表（清空桶与计数，复位静态节点池）
 * @param r 注册表（NULL 时直接返回）
 */
void reg_init(DeviceRegistry *r);

/**
 * @brief 插入或更新一个设备状态
 * @param r      注册表（不可为 NULL）
 * @param key    主键
 * @param value  最近值（float 主指标）
 * @param ts_ms  时间戳（ms）
 * @return true 成功；false 参数非法或静态节点池耗尽
 */
bool reg_update(DeviceRegistry *r, uint16_t key, float value, uint32_t ts_ms);

/**
 * @brief 按键查找设备条目
 * @param r   注册表（不可为 NULL）
 * @param key 主键
 * @return 条目指针（只读，注册表持有）；未找到或参数非法返回 NULL
 */
const DeviceEntry *reg_find(const DeviceRegistry *r, uint16_t key);

/**
 * @brief 查询当前条目数
 * @param r 注册表（NULL 返回 0）
 * @return 条目数
 */
uint32_t reg_count(const DeviceRegistry *r);

/**
 * @brief 遍历所有条目（用于统计打印）
 * @param r    注册表（不可为 NULL）
 * @param fn   回调（不可为 NULL）
 * @param user 回调用户上下文
 */
void reg_foreach(const DeviceRegistry *r, void (*fn)(const DeviceEntry *, void *), void *user);

/**
 * @brief 删除指定键的条目
 *
 * @todo 待实现（答辩前必须完成）：桶链前驱遍历摘链、释放静态节点回池、
 *       count--。当前骨架参数校验后直接返回 false（安全值）。
 *
 * @param r   注册表（不可为 NULL）
 * @param key 主键
 * @return true 删除成功；false 未找到/未实现/参数非法
 */
bool reg_remove(DeviceRegistry *r, uint16_t key);

/**
 * @brief 按负载因子再散列（扩展桶数量并重排全部条目）
 *
 * @todo 待实现（答辩前必须完成）：当 count / REG_BUCKETS > 0.75 时扩容并
 *       重新计算每个条目的桶下标。契约结构体中桶数组为定长 64，本骨架保留
 *       函数骨架供学生扩展 buckets 为动态数组或引入分代桶后实现。
 *
 * @param r 注册表（不可为 NULL）
 * @return true 再散列完成；false 未实现/参数非法/无需扩容
 */
bool reg_rehash(DeviceRegistry *r);

#endif /* DEVICE_REGISTRY_H */
