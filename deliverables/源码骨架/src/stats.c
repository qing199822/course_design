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

void stats_init(WindowedStats *s)
{
    if (s == NULL) {
        return;
    }
    (void)memset(s, 0, sizeof(*s));
}

void stats_push(WindowedStats *s, float v)
{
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

    /*
     * @todo 待实现（答辩前必须完成）：
     *   维护 minq / maxq 单调队列（存 samples 下标）：
     *     - 入队：弹出队尾所有“劣于新值”的下标（min 队列弹 >= 新值，
     *       max 队列弹 <= 新值），再压入新下标；
     *     - 窗口满：队首下标若已滑出窗口（等于被覆盖的旧样本下标）则弹出；
     *     - minq_head/minq_tail 等环形队列指针按数组回绕。
     *   完成后 stats_min/stats_max 只需读队首，O(1)。
     */
}

float stats_min(const WindowedStats *s)
{
    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }

    /*
     * @todo 待实现（答辩前必须完成）：返回 s->samples[s->minq[s->minq_head]]。
     * 当前骨架返回 0.0f（安全值）。
     */
    return 0.0f;
}

float stats_max(const WindowedStats *s)
{
    if (s == NULL || s->count == 0U) {
        return 0.0f;
    }

    /*
     * @todo 待实现（答辩前必须完成）：返回 s->samples[s->maxq[s->maxq_head]]。
     * 当前骨架返回 0.0f（安全值）。
     */
    return 0.0f;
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
    if (s == NULL || out == NULL || s->count == 0U) {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   双堆结构：left 大顶堆存 ≤ 中位数的元素，right 小顶堆存 ≥ 中位数的元素；
     *   插入时按大小分堆并保持 size 差 ≤ 1；奇数取左堆顶，偶数取两堆顶平均。
     *   窗口滑动的过期元素用“惰性删除 + 版本号/计数”处理。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

bool stats_percentile(const WindowedStats *s, float p, float *out)
{
    if (s == NULL || out == NULL || s->count == 0U) {
        return false;
    }
    if (!(p > 0.0f) || !(p < 1.0f)) {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   在窗口 count 个样本上取第 ceil(p * count) 小值（或线性插值），
     *   p95 即 p=0.95。可复制窗口后排序（n=256，O(n log n)）或扩展双堆。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

void stats_reset(WindowedStats *s)
{
    if (s == NULL) {
        return;
    }
    (void)memset(s, 0, sizeof(*s));
}
