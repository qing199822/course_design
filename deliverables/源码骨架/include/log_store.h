/**
 * @file    log_store.h
 * @brief   数据管理层 —— 二进制遥测日志（头部 + 定长记录 + 索引 + CSV 导出）
 *
 * 文件布局（小端序，图8）：
 * @code
 *   +-----------------+---------------------------+-------------------+
 *   | LogHeader (12B) | LogRecord × N (72B/条)    | 索引区（每64条8B）|
 *   +-----------------+---------------------------+-------------------+
 *   LogHeader : magic(4) + version(2) + record_size(2) + record_count(4)
 *   LogRecord : ts_ms(4) + msg_id(2) + payload_len(2) + payload(64) = 72B
 *   IndexEntry: offset(4) + ts_ms(4) = 8B
 * @endcode
 *
 * 实现状态：
 *   - 已实现：log_open / log_append / log_close
 *   - TODO  ：log_flush_index（每 64 条刷新索引）、log_query_range（时间二分
 *             查询）、log_export_csv（CSV 导出）。
 *             见 code/README.md「待实现清单」第 6 组，答辩前必须完成。
 */
#ifndef LOG_STORE_H
#define LOG_STORE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/** @brief 日志文件魔数 "SKTL" */
#define LOG_MAGIC 0x534B544CU

/** @brief 日志格式版本 */
#define LOG_VERSION 1U

/** @brief 日志文件头（12 字节） */
typedef struct {
    uint32_t magic;        /**< 魔数 LOG_MAGIC */
    uint16_t version;      /**< 版本号 LOG_VERSION */
    uint16_t record_size;  /**< 单条记录字节数（72） */
    uint32_t record_count; /**< 已写入记录数 */
} LogHeader;

/** @brief 定长日志记录（72 字节） */
typedef struct {
    uint32_t ts_ms;      /**< 时间戳（ms） */
    uint16_t msg_id;     /**< 消息类型 */
    uint16_t payload_len;/**< 载荷长度（≤ 64） */
    uint8_t payload[64]; /**< 原始载荷（最多 64 字节） */
} LogRecord;

/** @brief 日志索引项（8 字节，每 64 条记录一项） */
typedef struct {
    uint32_t offset; /**< 记录在文件中的字节偏移 */
    uint32_t ts_ms;  /**< 该批首条记录的时间戳 */
} LogIndexEntry;

/** @brief 内存索引容量（1024 项 × 64 条/项 = 65536 条记录可索引） */
#define LOG_INDEX_CAP 1024U

/** @brief 日志存储上下文 */
typedef struct {
    FILE *fp;                            /**< 文件句柄 */
    char path[256];                      /**< 文件路径 */
    LogHeader hdr;                       /**< 文件头 */
    LogIndexEntry index[LOG_INDEX_CAP];  /**< 内存索引（TODO 刷新落盘） */
    uint16_t index_count;                /**< 索引项数 */
    uint32_t write_offset;               /**< 下一条记录的写入偏移 */
} LogStore;

/**
 * @brief 打开日志文件
 * @param ls     日志上下文（不可为 NULL）
 * @param path   文件路径（长度 < sizeof(ls->path)）
 * @param create true=创建/截断并写文件头；false=打开已有文件并读头部校验
 * @return true 成功；false 参数非法、路径过长或文件格式错误
 */
bool log_open(LogStore *ls, const char *path, bool create);

/**
 * @brief 追加一条定长记录（同时维护内存中的文件头计数）
 * @param ls  日志上下文（已成功 log_open，不可为 NULL）
 * @param rec 记录（不可为 NULL，payload_len 必须 ≤ 64）
 * @return true 写入成功；false 参数非法或写文件失败
 */
bool log_append(LogStore *ls, const LogRecord *rec);

/**
 * @brief 刷新日志索引（每 64 条记录生成一个偏移项）
 *
 * @todo 待实现（答辩前必须完成）：遍历记录区，每 64 条登记
 *       {offset, ts_ms} 到 index[] 并落盘到文件尾索引区。
 *       当前骨架完成参数校验后返回 false（安全值）。
 *
 * @param ls 日志上下文（不可为 NULL）
 * @return true 成功；false 参数非法/未实现
 */
bool log_flush_index(LogStore *ls);

/**
 * @brief 按时间区间 [t0, t1] 查询记录（索引二分 + 顺序读）
 *
 * @todo 待实现（答辩前必须完成）：在索引上二分定位 t0 所在批次，
 *       再顺序读取记录过滤 ts_ms∈[t0,t1]，最多输出 max 条。
 *       当前骨架完成参数校验后返回 false（安全值）。
 *
 * @param ls  日志上下文（不可为 NULL）
 * @param t0  起始时间戳（含）
 * @param t1  结束时间戳（含）
 * @param out 输出数组（不可为 NULL）
 * @param max 输出容量
 * @return true 查询成功；false 参数非法/未实现
 */
bool log_query_range(LogStore *ls, uint32_t t0, uint32_t t1, LogRecord *out, uint16_t max);

/**
 * @brief 导出 CSV（表头 ts_ms,msg_id,payload_hex）
 *
 * @todo 待实现（答辩前必须完成）：遍历文件记录区，写出 CSV。
 *       当前骨架完成参数校验后返回 false（安全值）。
 *
 * @param ls       日志上下文（不可为 NULL）
 * @param csv_path 输出 CSV 路径（不可为 NULL）
 * @return true 导出成功；false 参数非法/未实现
 */
bool log_export_csv(LogStore *ls, const char *csv_path);

/**
 * @brief 关闭日志文件（回写最终文件头并 flush）
 * @param ls 日志上下文（可为 NULL；fp 为 NULL 时直接返回）
 */
void log_close(LogStore *ls);

#endif /* LOG_STORE_H */
