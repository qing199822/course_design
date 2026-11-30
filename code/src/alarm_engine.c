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
#include <stdio.h>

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
    node->active = false;
    node->generated = false;
    node->since_ms = 0U;
    node->next = e->rules;
    e->rules = node;
    return true;
}

void alarm_feed(AlarmEngine *e, uint16_t key, float value, uint32_t ts_ms)
{
    AlarmRule *rule;
    if (e == NULL) {
        return;
    }
    for (rule = e->rules; rule != NULL; rule = rule->next) {
        bool exceeded;
        if (rule->key != key) continue;
        exceeded = value > rule->hi || value < rule->lo;
        if (!rule->active) {
            if (!exceeded) continue;
            rule->active = true;
            rule->generated = false;
            rule->since_ms = ts_ms;
        } else if (value <= rule->hi - rule->hysteresis &&
                   value >= rule->lo + rule->hysteresis) {
            rule->active = false;
            rule->generated = false;
            continue;
        }
        if (!rule->generated && ts_ms - rule->since_ms >= rule->min_duration_ms) {
            AlarmRecord *rec = &e->records[e->head];
            rec->ts_ms = ts_ms; rec->key = key; rec->level = rule->level; rec->value = value;
            (void)snprintf(rec->text, sizeof(rec->text), "key %u value %.3f out of range",
                           (unsigned)key, (double)value);
            e->head = (uint16_t)((e->head + 1U) % ALARM_RECORD_CAP);
            if (e->count < ALARM_RECORD_CAP) e->count++;
            e->total_generated++;
            rule->generated = true;
        }
    }
}

uint16_t alarm_drain(AlarmEngine *e, AlarmRecord *out, uint16_t max)
{
    AlarmRecord sorted[ALARM_RECORD_CAP];
    uint16_t i;
    if (e == NULL || out == NULL || max == 0U) {
        return 0U;
    }

    for (i = 0U; i < e->count; i++) {
        uint16_t physical = (uint16_t)((e->head + ALARM_RECORD_CAP - e->count + i) % ALARM_RECORD_CAP);
        sorted[i] = e->records[physical];
    }
    for (i = 1U; i < e->count; i++) {
        AlarmRecord x = sorted[i];
        uint16_t j = i;
        while (j > 0U && (sorted[j - 1U].level < x.level ||
               (sorted[j - 1U].level == x.level && sorted[j - 1U].ts_ms > x.ts_ms))) {
            sorted[j] = sorted[j - 1U]; j--;
        }
        sorted[j] = x;
    }
    if (max > e->count) max = e->count;
    for (i = 0U; i < max; i++) out[i] = sorted[i];
    return max;
}

uint16_t alarm_active(const AlarmEngine *e)
{
    const AlarmRule *rule;
    uint16_t n = 0U;
    if (e == NULL) {
        return 0U;
    }

    for (rule = e->rules; rule != NULL; rule = rule->next)
        if (rule->active) n++;
    return n;
}
