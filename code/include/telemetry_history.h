/**
 * @file    telemetry_history.h
 * @brief   数据管理层 —— 遥测定长环形历史（最近 HISTORY_CAP 条记录）
 *
 * 记录时间戳、消息类型与数值，覆盖写；记录时间戳单调不减，
 * 因此可按时间区间用二分查找定位起点（O(log n + k)）。
 *
 * 实现状态：
 *   - 已实现：hist_init / hist_push / hist_get_at
 *   - TODO  ：hist_range_by_time（二分 lower_bound 区间查询），
 *             见 code/README.md「待实现清单」第 2 组，答辩前必须完成。
 */
#ifndef TELEMETRY_HISTORY_H
#define TELEMETRY_HISTORY_H

#include <stdbool.h>
#include <stdint.h>

/** @brief 历史记录容量（条） */
#define HISTORY_CAP 4096U

/** @brief 单条遥测记录（12 字节） */
typedef struct {
    uint32_t ts_ms;  /**< 时间戳（ms） */
    uint16_t msg_id; /**< 消息类型（SeaskyMsgId） */
    float value;     /**< 主指标数值 */
} TelemetryRecord;

/** @brief 定长环形历史 */
typedef struct {
    TelemetryRecord recs[HISTORY_CAP]; /**< 记录数组 */
    uint16_t head;                     /**< 下一个写入位置 */
    uint16_t count;                    /**< 当前有效记录数（≤ HISTORY_CAP） */
    uint32_t total;                    /**< 累计写入条数（含被覆盖的） */
} TelemetryHistory;

/**
 * @brief 初始化历史（清空）
 * @param h 历史对象（NULL 时直接返回）
 */
void hist_init(TelemetryHistory *h);

/**
 * @brief 追加一条记录（满则覆盖最旧记录）
 * @param h   历史对象（不可为 NULL）
 * @param rec 记录（不可为 NULL）
 * @return true 成功；false 参数非法
 */
bool hist_push(TelemetryHistory *h, const TelemetryRecord *rec);

/**
 * @brief 按逻辑下标取记录（0 = 最旧，count-1 = 最新）
 * @param h   历史对象（不可为 NULL）
 * @param idx 逻辑下标（必须 < count）
 * @param out 输出记录（不可为 NULL）
 * @return true 成功；false 参数非法或越界
 */
bool hist_get_at(const TelemetryHistory *h, uint16_t idx, TelemetryRecord *out);

/**
 * @brief 按时间区间 [t0, t1] 查询记录（二分定位起点）
 *
 * @todo 待实现（答辩前必须完成）：先 lower_bound 找到首个 ts_ms ≥ t0 的
 *       逻辑下标，再顺序拷贝到 out（最多 max 条），返回拷贝条数。
 *       当前骨架完成参数校验后返回 0（安全值）。
 *
 * @param h   历史对象（不可为 NULL）
 * @param t0  起始时间戳（含）
 * @param t1  结束时间戳（含；t1 < t0 时返回 0）
 * @param out 输出数组（不可为 NULL）
 * @param max 输出数组容量
 * @return 实际拷贝条数（骨架恒为 0）
 */
uint16_t hist_range_by_time(const TelemetryHistory *h, uint32_t t0, uint32_t t1,
                            TelemetryRecord *out, uint16_t max);

#endif /* TELEMETRY_HISTORY_H */
