/**
 * @file    alarm_engine.h
 * @brief   数据管理层 —— 告警引擎（规则匹配 + 迟滞 + 最短持续时间 + 记录环）
 *
 * 规则包含：键、上下阈值、迟滞量、最短持续时间、告警等级。
 * 告警记录存入 512 条环形存储，支持按等级/时间排序输出。
 *
 * 实现状态：
 *   - 已实现：alarm_init / alarm_add_rule
 *   - TODO  ：alarm_feed（迟滞 + 持续时间判定）、alarm_drain（按等级降序、
 *             时间升序插入排序输出）、alarm_active（活动告警计数）。
 *             见 code/README.md「待实现清单」第 4 组，答辩前必须完成。
 *
 * @note 契约结构体 AlarmRule 未包含运行时状态字段（active/since_ms），
 *       实现迟滞与持续时间时可自行扩展该结构体或在 .c 内维护状态数组。
 *       本骨架在 .c 内使用静态规则节点池，避免运行期 malloc。
 */
#ifndef ALARM_ENGINE_H
#define ALARM_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

/** @brief 告警等级（数值越大越严重，排序时降序） */
typedef enum {
    ALARM_INFO = 1,     /**< 提示 */
    ALARM_WARN = 2,     /**< 警告 */
    ALARM_CRITICAL = 3  /**< 严重 */
} AlarmLevel;

/** @brief 告警规则（单链表节点） */
typedef struct AlarmRule {
    uint16_t key;              /**< 关联键（通常为 MsgID） */
    float hi;                  /**< 上限阈值 */
    float lo;                  /**< 下限阈值 */
    float hysteresis;          /**< 迟滞量（回差，避免阈值附近抖动） */
    uint32_t min_duration_ms;  /**< 最短持续时间（ms） */
    AlarmLevel level;          /**< 告警等级 */
    bool active;               /**< 当前是否处于越限状态 */
    bool generated;            /**< 当前越限是否已生成记录 */
    uint32_t since_ms;         /**< 本次越限起始时间 */
    struct AlarmRule *next;    /**< 下一规则 */
} AlarmRule;

/** @brief 告警记录环形存储容量 */
#define ALARM_RECORD_CAP 512U

/** @brief 单条告警记录 */
typedef struct {
    uint32_t ts_ms;   /**< 触发时间戳（ms） */
    uint16_t key;     /**< 关联键 */
    AlarmLevel level; /**< 告警等级 */
    float value;      /**< 触发时数值 */
    char text[40];    /**< 告警描述文本 */
} AlarmRecord;

/** @brief 告警引擎 */
typedef struct {
    AlarmRule *rules;                          /**< 规则单链表头 */
    AlarmRecord records[ALARM_RECORD_CAP];     /**< 告警记录环形存储 */
    uint16_t head;                             /**< 记录写入位置 */
    uint16_t count;                            /**< 当前记录数 */
    uint32_t total_generated;                  /**< 累计生成告警数 */
} AlarmEngine;

/**
 * @brief 初始化告警引擎（清空规则与记录，复位静态规则池）
 * @param e 告警引擎（NULL 时直接返回）
 */
void alarm_init(AlarmEngine *e);

/**
 * @brief 追加一条告警规则（链表头插）
 * @param e    告警引擎（不可为 NULL）
 * @param rule 规则内容（不可为 NULL，内部会拷贝）
 * @return true 成功；false 参数非法或静态规则池耗尽
 */
bool alarm_add_rule(AlarmEngine *e, const AlarmRule *rule);

/**
 * @brief 送入一个观测值，评估是否生成告警
 *
 * @todo 待实现（答辩前必须完成）：按 key 匹配规则；带迟滞的阈值判定
 *       （进入告警用 hi/lo，解除告警用 hi-hysteresis/lo+hysteresis），
 *       并满足最短持续时间 min_duration_ms 后才生成记录：
 *       写入 records 环形存储、total_generated++、填写 text。
 *       当前骨架完成参数校验后直接返回（安全空操作）。
 *
 * @param e     告警引擎（不可为 NULL）
 * @param key   关联键（通常为 MsgID）
 * @param value 观测值
 * @param ts_ms 时间戳（ms）
 */
void alarm_feed(AlarmEngine *e, uint16_t key, float value, uint32_t ts_ms);

/**
 * @brief 取出告警记录（按等级降序、同等级按时间升序排序输出）
 *
 * @todo 待实现（答辩前必须完成）：对 records 中已有记录做插入排序
 *       （n ≤ 512，插入排序常数小且稳定），按排序结果拷贝到 out，
 *       返回拷贝条数。当前骨架完成参数校验后返回 0（安全值）。
 *
 * @param e   告警引擎（不可为 NULL）
 * @param out 输出数组（不可为 NULL）
 * @param max 输出数组容量
 * @return 实际输出条数（骨架恒为 0）
 */
uint16_t alarm_drain(AlarmEngine *e, AlarmRecord *out, uint16_t max);

/**
 * @brief 查询当前活动告警数量
 *
 * @todo 待实现（答辩前必须完成）：依赖 alarm_feed 维护的规则运行时状态。
 *       当前骨架返回 0（安全值）。
 *
 * @param e 告警引擎（NULL 返回 0）
 * @return 活动告警数量
 */
uint16_t alarm_active(const AlarmEngine *e);

#endif /* ALARM_ENGINE_H */
