/**
 * @file    telemetry_history.c
 * @brief   数据管理层实现 —— 遥测定长环形历史（4096 条，覆盖写）
 *
 * 已实现：初始化、追加（满则覆盖最旧）、按逻辑下标读取。
 * TODO  ：hist_range_by_time（二分区间查询），见 code/README.md 第 2 组。
 *
 * 逻辑下标约定：idx = 0 表示最旧记录，idx = count-1 表示最新记录，
 * 与物理 ring 下标的换算式为 (head - count + idx + HISTORY_CAP) % HISTORY_CAP。
 */
#include "telemetry_history.h"

#include <string.h>

void hist_init(TelemetryHistory *h)
{
    if (h == NULL) {
        return;
    }
    (void)memset(h, 0, sizeof(*h));
}

bool hist_push(TelemetryHistory *h, const TelemetryRecord *rec)
{
    if (h == NULL || rec == NULL) {
        return false;
    }

    h->recs[h->head] = *rec;
    h->head = (uint16_t)((h->head + 1U) % HISTORY_CAP);
    if (h->count < (uint16_t)HISTORY_CAP) {
        h->count++;
    }
    h->total++;
    return true;
}

bool hist_get_at(const TelemetryHistory *h, uint16_t idx, TelemetryRecord *out)
{
    uint16_t physical;

    if (h == NULL || out == NULL || idx >= h->count) {
        return false;
    }

    physical = (uint16_t)((h->head + HISTORY_CAP - h->count + idx) % HISTORY_CAP);
    *out = h->recs[physical];
    return true;
}

uint16_t hist_range_by_time(const TelemetryHistory *h, uint32_t t0, uint32_t t1,
                            TelemetryRecord *out, uint16_t max)
{
    uint16_t lo = 0U;
    uint16_t hi;
    uint16_t n = 0U;
    if (h == NULL || out == NULL || h->count == 0U || max == 0U || t1 < t0) {
        return 0U;
    }

    hi = h->count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + (hi - lo) / 2U);
        TelemetryRecord rec = {0};
        (void)hist_get_at(h, mid, &rec);
        if (rec.ts_ms < t0) lo = (uint16_t)(mid + 1U);
        else hi = mid;
    }
    while (lo < h->count && n < max) {
        TelemetryRecord rec;
        (void)hist_get_at(h, lo, &rec);
        if (rec.ts_ms > t1) break;
        out[n++] = rec;
        lo++;
    }
    return n;
}
