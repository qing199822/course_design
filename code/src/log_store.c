/**
 * @file    log_store.c
 * @brief   数据管理层实现 —— 二进制遥测日志（头部 + 72B 定长记录 + 索引）
 *
 * 已实现：log_open（创建/打开并校验文件头）、log_append（追加记录并
 *        维护记录计数与写偏移）、log_close（回写最终文件头并关闭）。
 * TODO  ：log_flush_index（每 64 条刷新 8B 索引项）、log_query_range
 *         （索引二分 + 顺序过滤）、log_export_csv。
 *         见 code/README.md「待实现清单」第 6 组，答辩前必须完成。
 *
 * 文件布局：LogHeader(12B) + LogRecord×N(72B) + 索引区(每 64 条 8B)。
 * 骨架阶段索引区尚未落盘，log_open(create=false) 通过文件大小反推记录数，
 * 因此重新打开已有日志仍能正确追加。
 */
#include "log_store.h"

#include <string.h>

static bool log_read_at(LogStore *ls, uint32_t index, LogRecord *rec)
{
    long offset;
    if (ls == NULL || ls->fp == NULL || rec == NULL || index >= ls->hdr.record_count) return false;
    offset = (long)sizeof(LogHeader) + (long)index * (long)sizeof(LogRecord);
    if (fseek(ls->fp, offset, SEEK_SET) != 0) return false;
    return fread(rec, sizeof(*rec), 1U, ls->fp) == 1U;
}

/* 编译期锁定文件格式尺寸（文档图8/第四章） */
_Static_assert(sizeof(LogHeader) == 12U, "LogHeader 必须为 12 字节");
_Static_assert(sizeof(LogRecord) == 72U, "LogRecord 必须为 72 字节");
_Static_assert(sizeof(LogIndexEntry) == 8U, "LogIndexEntry 必须为 8 字节");
_Static_assert(LOG_INDEX_CAP * 64U == 65536U, "索引容量应覆盖 65536 条记录");

bool log_open(LogStore *ls, const char *path, bool create)
{
    if (ls == NULL || path == NULL || path[0] == '\0') {
        return false;
    }
    if (strlen(path) >= sizeof(ls->path)) {
        return false;
    }

    (void)memset(ls, 0, sizeof(*ls));
    (void)strncpy(ls->path, path, sizeof(ls->path) - 1U);
    ls->path[sizeof(ls->path) - 1U] = '\0';

    if (create) {
        ls->fp = (FILE *)fopen(path, "wb+");
        if (ls->fp == NULL) {
            ls->path[0] = '\0';
            return false;
        }
        ls->hdr.magic = LOG_MAGIC;
        ls->hdr.version = (uint16_t)LOG_VERSION;
        ls->hdr.record_size = (uint16_t)sizeof(LogRecord);
        ls->hdr.record_count = 0U;
        if (fwrite(&ls->hdr, sizeof(ls->hdr), 1U, ls->fp) != 1U) {
            (void)fclose(ls->fp);
            ls->fp = NULL;
            ls->path[0] = '\0';
            return false;
        }
        ls->write_offset = (uint32_t)sizeof(LogHeader);
        return true;
    }

    /* 打开已有日志：读头校验魔数/版本/记录尺寸 */
    ls->fp = (FILE *)fopen(path, "rb+");
    if (ls->fp == NULL) {
        ls->path[0] = '\0';
        return false;
    }
    if (fread(&ls->hdr, sizeof(ls->hdr), 1U, ls->fp) != 1U) {
        (void)fclose(ls->fp);
        ls->fp = NULL;
        return false;
    }
    if (ls->hdr.magic != LOG_MAGIC || ls->hdr.version != (uint16_t)LOG_VERSION ||
        ls->hdr.record_size != (uint16_t)sizeof(LogRecord)) {
        (void)fclose(ls->fp);
        ls->fp = NULL;
        return false;
    }

    {
        long file_size;
        uint32_t records;

        if (fseek(ls->fp, 0L, SEEK_END) != 0) {
            (void)fclose(ls->fp);
            ls->fp = NULL;
            return false;
        }
        file_size = ftell(ls->fp);
        if (file_size < (long)sizeof(LogHeader)) {
            (void)fclose(ls->fp);
            ls->fp = NULL;
            return false;
        }
        records = (uint32_t)(((long)file_size - (long)sizeof(LogHeader)) /
                             (long)sizeof(LogRecord));
        ls->hdr.record_count = records;
        ls->write_offset = (uint32_t)((long)sizeof(LogHeader) +
                                      (long)records * (long)sizeof(LogRecord));
    }
    return true;
}

bool log_append(LogStore *ls, const LogRecord *rec)
{
    if (ls == NULL || ls->fp == NULL || rec == NULL) {
        return false;
    }
    if (rec->payload_len > (uint16_t)sizeof(rec->payload)) {
        return false;
    }
    if (fseek(ls->fp, (long)ls->write_offset, SEEK_SET) != 0) {
        return false;
    }
    if (fwrite(rec, sizeof(LogRecord), 1U, ls->fp) != 1U) {
        return false;
    }

    ls->write_offset += (uint32_t)sizeof(LogRecord);
    ls->hdr.record_count++;
    ls->index_count = 0U;
    return true;
}

bool log_flush_index_legacy(LogStore *ls)
{
    if (ls == NULL || ls->fp == NULL) {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 每 64 条记录登记一项 {offset = 12 + i*72, ts_ms = 该批首条时间}；
     *   2. 索引写入文件尾（或独立索引区），并更新 hdr.record_count；
     *   3. 超过 LOG_INDEX_CAP 项时按约定策略截断/扩展。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

bool log_query_range_legacy(LogStore *ls, uint32_t t0, uint32_t t1, LogRecord *out, uint16_t max)
{
    if (ls == NULL || ls->fp == NULL || out == NULL || max == 0U || t1 < t0) {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 在 index[] 上二分找到首个 ts_ms >= t0 的批次；
     *   2. 从该批偏移顺序读取记录，过滤 ts_ms ∈ [t0, t1]，最多输出 max 条；
     *   3. 返回 true；无匹配也返回 true（out 中 0 条）。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

bool log_export_csv_legacy(LogStore *ls, const char *csv_path)
{
    if (ls == NULL || ls->fp == NULL || csv_path == NULL || csv_path[0] == '\0') {
        return false;
    }

    /*
     * @todo 待实现（答辩前必须完成）：
     *   1. 打开 csv_path 写文件，先写表头 "ts_ms,msg_id,payload_hex"；
     *   2. 顺序读取记录区，每条输出一行（payload 转十六进制）；
     *   3. 成功返回 true。
     * 当前骨架：参数校验后返回 false（安全值）。
     */
    return false;
}

void log_close(LogStore *ls)
{
    if (ls == NULL || ls->fp == NULL) {
        return;
    }

    /* 回写最终文件头（含真实记录数），保证下次 log_open(false) 可续写 */
    if (fseek(ls->fp, 0L, SEEK_SET) == 0) {
        (void)fwrite(&ls->hdr, sizeof(ls->hdr), 1U, ls->fp);
    }
    (void)fflush(ls->fp);
    (void)fclose(ls->fp);
    ls->fp = NULL;
}

bool log_flush_index(LogStore *ls)
{
    uint32_t i;
    if (ls == NULL || ls->fp == NULL) return false;
    ls->index_count = 0U;
    for (i = 0U; i < ls->hdr.record_count && ls->index_count < LOG_INDEX_CAP; i += 64U) {
        LogRecord rec;
        if (!log_read_at(ls, i, &rec)) return false;
        ls->index[ls->index_count].offset = (uint32_t)sizeof(LogHeader) + i * (uint32_t)sizeof(LogRecord);
        ls->index[ls->index_count].ts_ms = rec.ts_ms;
        ls->index_count++;
    }
    return true;
}

bool log_query_range(LogStore *ls, uint32_t t0, uint32_t t1, LogRecord *out, uint16_t max)
{
    uint16_t lo = 0U, hi, batch = 0U, n = 0U;
    uint32_t start;
    if (ls == NULL || ls->fp == NULL || out == NULL || max == 0U || t1 < t0) return false;
    if (ls->index_count == 0U && !log_flush_index(ls)) return false;
    hi = ls->index_count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + (hi - lo) / 2U);
        if (ls->index[mid].ts_ms <= t0) { batch = mid; lo = (uint16_t)(mid + 1U); }
        else hi = mid;
    }
    start = ls->index_count == 0U ? 0U :
        (ls->index[batch].offset - (uint32_t)sizeof(LogHeader)) / (uint32_t)sizeof(LogRecord);
    for (; start < ls->hdr.record_count && n < max; start++) {
        LogRecord rec;
        if (!log_read_at(ls, start, &rec)) return false;
        if (rec.ts_ms > t1) break;
        if (rec.ts_ms >= t0) out[n++] = rec;
    }
    return true;
}

bool log_export_csv(LogStore *ls, const char *csv_path)
{
    FILE *out;
    uint32_t i;
    if (ls == NULL || ls->fp == NULL || csv_path == NULL || csv_path[0] == '\0') return false;
    out = fopen(csv_path, "w");
    if (out == NULL) return false;
    if (fprintf(out, "ts_ms,msg_id,payload_hex\n") < 0) { fclose(out); return false; }
    for (i = 0U; i < ls->hdr.record_count; i++) {
        LogRecord rec;
        uint16_t j;
        if (!log_read_at(ls, i, &rec) || rec.payload_len > sizeof(rec.payload)) { fclose(out); return false; }
        if (fprintf(out, "%u,%u,", (unsigned)rec.ts_ms, (unsigned)rec.msg_id) < 0) { fclose(out); return false; }
        for (j = 0U; j < rec.payload_len; j++)
            if (fprintf(out, "%02X", (unsigned)rec.payload[j]) < 0) { fclose(out); return false; }
        if (fputc('\n', out) == EOF) { fclose(out); return false; }
    }
    return fclose(out) == 0;
}
