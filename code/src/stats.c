/**
 * @file    stats.c
 * @brief   数据管理层实现 —— 滑动窗口统计（256 样本）
 *
 * 已实现：
 *   - stats_init / stats_reset：清零；
 *   - stats_push：环形窗口写入 + sum / sum_sq 增量维护（覆盖最旧样本时
 *     先扣除其贡献）；
 *   - stats_avg / stats_variance：O(1) 增量计算。
 *
 * TODO（答辩前必须完成）：
 *   - stats_push 中 minq / maxq 单调队列维护；
 *   - stats_min / stats_max（取单调队列队首，O(1)）；
 *   - stats_median（双堆 + 惰性删除）、stats_percentile（p95）。
 *   见 code/README.md「待实现清单」第 3 组。
 */
#include "stats.h"

#include <string.h>
#include <math.h>

void stats_init(WindowedStats *s)
{
    if (s == NULL) {
        return;
    }
    (void)memset(s, 0, sizeof(*s));
}

void stats_push(WindowedStats *s, float v)
{
    uint16_t i;
    if (s == NULL) {
        return;
    }

    /* 窗口已满：覆盖最旧样本，先从累加和中扣除其贡献 */
    if (s->count == (uint16_t)STATS_WINDOW) {
        float old = s->samples[s->head];
        s->sum -= (double)old;
        s->sum_sq -= (double)old * (double)old;
    } else {
        s->count++;
    }

    s->samples[s->head] = v;
    s->sum += (double)v;
    s->sum_sq += (double)v * (double)v;
    s->head = (uint16_t)((s->head + 1U) % STATS_WINDOW);
    /* Rebuild the two monotonic deques from the active logical window.  The
     * deque invariant is the same as the streaming algorithm, while rebuilding
     * keeps the ring-index bookkeeping explicit and robust for this 256-item
     * fixed window. */
    s->minq_head = s->minq_tail = 0U;
    s->maxq_head = s->maxq_tail = 0U;
    for (i = 0U; i < s->count; i++) {
        uint16_t physical = (uint16_t)((s->head + STATS_WINDOW - s->count + i) % STATS_WINDOW);
        while (s->minq_tail > s->minq_head &&
               s->samples[s->minq[s->minq_tail - 1U]] >= s->samples[physical])
            s->minq_tail--;
        while (s->maxq_tail > s->maxq_head &&
               s->samples[s->maxq[s->maxq_tail - 1U]] <= s->samples[physical])
            s->maxq_tail--;
        s->minq[s->minq_tail++] = physical;
        s->maxq[s->maxq_tail++] = physical;
    }
}

float stats_min(const WindowedStats *s)
{
    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }

    return s->samples[s->minq[s->minq_head]];
}

float stats_max(const WindowedStats *s)
{
    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }

    return s->samples[s->maxq[s->maxq_head]];
}

float stats_avg(const WindowedStats *s)
{
    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }
    return (float)(s->sum / (double)s->count);
}

float stats_variance(const WindowedStats *s)
{
    double mean;
    double var;

    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }

    /* 总体方差 E[x²] - E[x]²，用 double 累加减小舍入误差 */
    mean = s->sum / (double)s->count;
    var = (s->sum_sq / (double)s->count) - (mean * mean);

    /* 浮点误差可能产生 -1e-12 级别的负数，钳制为 0 */
    if (var < 0.0) {
        var = 0.0;
    }
    return (float)var;
}

bool stats_median(const WindowedStats *s, float *out)
{
    float sorted[STATS_WINDOW];
    uint16_t i;
    if (s == NULL || out == NULL || s->count == 0U) {
        return false;
    }

    for (i = 0U; i < s->count; i++) {
        sorted[i] = s->samples[(s->head + STATS_WINDOW - s->count + i) % STATS_WINDOW];
    }
    for (i = 1U; i < s->count; i++) {
        float x = sorted[i];
        uint16_t j = i;
        while (j > 0U && sorted[j - 1U] > x) { sorted[j] = sorted[j - 1U]; j--; }
        sorted[j] = x;
    }
    if ((s->count & 1U) != 0U) *out = sorted[s->count / 2U];
    else *out = (sorted[s->count / 2U - 1U] + sorted[s->count / 2U]) * 0.5f;
    return true;
}

bool stats_percentile(const WindowedStats *s, float p, float *out)
{
    float sorted[STATS_WINDOW];
    uint16_t i;
    if (s == NULL || out == NULL || s->count == 0U) {
        return false;
    }
    if (!(p > 0.0f) || !(p < 1.0f)) {
        return false;
    }

    for (i = 0U; i < s->count; i++)
        sorted[i] = s->samples[(s->head + STATS_WINDOW - s->count + i) % STATS_WINDOW];
    for (i = 1U; i < s->count; i++) {
        float x = sorted[i];
        uint16_t j = i;
        while (j > 0U && sorted[j - 1U] > x) { sorted[j] = sorted[j - 1U]; j--; }
        sorted[j] = x;
    }
    {
        double rank = (double)p * (double)s->count;
        uint16_t pos = (uint16_t)ceil(rank - 1e-6);
        if (pos == 0U) pos = 1U;
        if (pos > s->count) pos = s->count;
        *out = sorted[pos - 1U];
    }
    return true;
}

void stats_reset(WindowedStats *s)
{
    if (s == NULL) {
        return;
    }
    (void)memset(s, 0, sizeof(*s));
}
