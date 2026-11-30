/**
 * @file    stats.h
 * @brief   数据管理层 —— 滑动窗口统计（256 样本）
 *
 * 维护最近 STATS_WINDOW 个样本，给出 min/max/avg/方差/中位数/p95：
 *   - min/max：单调队列，均摊 O(1)；
 *   - avg/方差：维护 sum/sum_sq 增量计算（O(1)，注意数值稳定性）；
 *   - 中位数：双堆（大顶堆 + 小顶堆）+ 惰性删除，O(log n)；
 *   - p95：窗口内排序或双堆扩展，O(n log n) / O(log n)。
 *
 * 实现状态（本骨架）：
 *   - 已实现：stats_init / stats_push（窗口写入 + sum/sum_sq 维护）/
 *             stats_avg / stats_variance / stats_reset
 *   - TODO  ：stats_push 中单调队列维护、stats_min/stats_max、
 *             stats_median、stats_percentile。
 *             见 code/README.md「待实现清单」第 3 组，答辩前必须完成。
 */
#ifndef STATS_H
#define STATS_H

#include <stdbool.h>
#include <stdint.h>

/** @brief 统计窗口样本容量 */
#define STATS_WINDOW 256U

/** @brief 滑动窗口统计上下文 */
typedef struct {
    float samples[STATS_WINDOW]; /**< 样本环形数组 */
    uint16_t head;               /**< 下一个写入位置 */
    uint16_t count;              /**< 当前样本数（≤ STATS_WINDOW） */
    uint16_t minq[STATS_WINDOW]; /**< 最小值单调队列（存 samples 下标） */
    uint16_t maxq[STATS_WINDOW]; /**< 最大值单调队列（存 samples 下标） */
    uint16_t minq_head;          /**< 最小队列头 */
    uint16_t minq_tail;          /**< 最小队列尾 */
    uint16_t maxq_head;          /**< 最大队列头 */
    uint16_t maxq_tail;          /**< 最大队列尾 */
    double sum;                  /**< 窗口内样本和 */
    double sum_sq;               /**< 窗口内样本平方和 */
} WindowedStats;

/**
 * @brief 初始化统计上下文（清零）
 * @param s 统计上下文（NULL 时直接返回）
 */
void stats_init(WindowedStats *s);

/**
 * @brief 推入一个样本（窗口满时覆盖最旧样本）
 *
 * @todo 待实现（答辩前必须完成）：在完成窗口/sum/sum_sq 维护的基础上，
 *       同步维护 minq/maxq 单调队列（入队弹出尾部劣于新值的下标，
 *       窗口满时弹出过期队首），供 stats_min/stats_max O(1) 取值。
 *
 * @param s 统计上下文（不可为 NULL）
 * @param v 样本值
 */
void stats_push(WindowedStats *s, float v);

/**
 * @brief 取窗口最小值（单调队列队首，O(1)）
 *
 * @todo 待实现（答辩前必须完成）：依赖 stats_push 维护的 minq。
 *       当前骨架返回 0.0f（安全值）。
 *
 * @param s 统计上下文（不可为 NULL）
 * @return 窗口最小值；无样本或未实现返回 0.0f
 */
float stats_min(const WindowedStats *s);

/**
 * @brief 取窗口最大值（单调队列队首，O(1)）
 *
 * @todo 待实现（答辩前必须完成）。当前骨架返回 0.0f（安全值）。
 *
 * @param s 统计上下文（不可为 NULL）
 * @return 窗口最大值；无样本或未实现返回 0.0f
 */
float stats_max(const WindowedStats *s);

/**
 * @brief 取窗口平均值
 * @param s 统计上下文（NULL 或空窗口返回 0.0f）
 * @return 平均值
 */
float stats_avg(const WindowedStats *s);

/**
 * @brief 取窗口方差（总体方差 E[x²]-E[x]²，结果钳制为非负）
 *
 * 数值稳定性：用 double 累加，并在结果接近 0 时钳制为 0，
 * 避免浮点误差导致微小负数。
 *
 * @param s 统计上下文（NULL 或空窗口返回 0.0f）
 * @return 方差
 */
float stats_variance(const WindowedStats *s);

/**
 * @brief 取窗口中位数（双堆 + 惰性删除）
 *
 * @todo 待实现（答辩前必须完成）：双堆结构（左大顶堆存 ≤ 中位数元素、
 *       右小顶堆存 ≥ 中位数元素），窗口滑动用版本号/计数做惰性删除。
 *       当前骨架仅做参数校验并返回 false。
 *
 * @param s   统计上下文（不可为 NULL）
 * @param out 输出中位数（不可为 NULL）
 * @return true 成功；false 参数非法/无样本/未实现
 */
bool stats_median(const WindowedStats *s, float *out);

/**
 * @brief 取窗口百分位数（如 p95）
 *
 * @todo 待实现（答辩前必须完成）：p∈(0,1)，对窗口内 count 个样本取
 *       第 ceil(p*count) 小值（或插值），可用排序或双堆扩展。
 *       当前骨架仅做参数校验并返回 false。
 *
 * @param s   统计上下文（不可为 NULL）
 * @param p   百分位（必须满足 0 < p < 1）
 * @param out 输出百分位数（不可为 NULL）
 * @return true 成功；false 参数非法/无样本/未实现
 */
bool stats_percentile(const WindowedStats *s, float p, float *out);

/**
 * @brief 重置统计窗口（清零样本、队列与累加和）
 * @param s 统计上下文（NULL 时直接返回）
 */
void stats_reset(WindowedStats *s);

#endif /* STATS_H */
