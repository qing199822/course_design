/**
 * @file    alarm_engine.c
 * @brief   数据管理层实现 —— 告警引擎（规则链 + 记录环）
 *
 * 已实现：alarm_init / alarm_add_rule（规则静态节点池 + 链表头插）。
 * TODO  ：alarm_feed（迟滞 + 最短持续时间判定）、alarm_drain（按等级降序、
 *         时间升序插入排序输出）、alarm_active（活动告警计数）。
 *         见 code/README.md「待实现清单」第 4 组，答辩前必须完成。
 *
 * @note 契约结构体 AlarmRule 未包含运行时状态，实现迟滞/持续时间时可扩展
 *       结构体或在 .c 内维护与规则一一对应的状态数组（推荐后者，保持头文件
 *       契约不变）。本骨架的规则节点来自静态池，避免运行期 malloc。
 */
#include "alarm_engine.h"

#include <string.h>

/** @brief 静态规则池容量 */
#define ALARM_RULE_CAP 64U

/** @brief 静态规则节点池（单实例场景；alarm_init 复位） */
static AlarmRule s_rule_pool[ALARM_RULE_CAP];

/** @brief 静态规则池已用数量 */
static uint16_t s_rule_used;

void alarm_init(AlarmEngine *e)
{
    if (e == NULL) {
        return;
    }
    (void)memset(e, 0, sizeof(*e));
    (void)memset(s_rule_pool, 0, sizeof(s_rule_pool));
    s_rule_used = 0U;
}

bool alarm_add_rule(AlarmEngine *e, const AlarmRule *rule)
{
    AlarmRule *node;

    if (e == NULL || rule == NULL) {
        return false;
    }
    if (s_rule_used >= (uint16_t)ALARM_RULE_CAP) {
        return false;
    }

    node = &s_rule_pool[s_rule_used];
    s_rule_used++;

    /* 深拷贝规则内容，next 指针由链表维护 */
    *node = *rule;
    node->next = e->rules;
    e->rules = node;
    return true;
}

void alarm_feed(AlarmEngine *e, uint16_t key, float value, uint32_t ts_ms)
{
    if (e == NULL) {
        return;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 按 key 遍历规则链表匹配规则（允许一个 key 多条规则）；
     *   2. 迟滞判定：当前未告警时 value > hi 或 value < lo 进入告警；
     *      当前已告警时需 value < hi - hysteresis（上侧）或
     *      value > lo + hysteresis（下侧）才解除，避免阈值附近抖动；
     *   3. 持续时间：维护“越限起始时间”，持续 ≥ min_duration_ms 才生成
     *      AlarmRecord（写入 records 环形存储、total_generated++、填 text）；
     *   4. 维护规则运行时状态（active / since_ms），供 alarm_active 统计。
     * 当前骨架：参数校验后为空操作（安全值，不产生假告警）。
     */
    (void)key;
    (void)value;
    (void)ts_ms;
}

uint16_t alarm_drain(AlarmEngine *e, AlarmRecord *out, uint16_t max)
{
    if (e == NULL || out == NULL || max == 0U) {
        return 0U;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 把 records 中已有记录复制到临时数组；
     *   2. 插入排序：主键 level 降序（CRITICAL → WARN → INFO），
     *      次键 ts_ms 升序（同一等级按时间先后）；
     *   3. 按排序结果写入 out，最多 max 条，返回条数。
     *   n ≤ 512，插入排序 O(n²) 但常数小、稳定，适合该规模。
     * 当前骨架：参数校验后返回 0（安全值）。
     */
    return 0U;
}

uint16_t alarm_active(const AlarmEngine *e)
{
    if (e == NULL) {
        return 0U;
    }

    /*
     * @todo 待实现（答辩前必须完成）：统计规则链中当前处于告警态
     *       （active == true）的规则数量。当前骨架返回 0（安全值）。
     */
    return 0U;
}
