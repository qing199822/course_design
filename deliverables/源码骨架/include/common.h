/**
 * @file    common.h
 * @brief   基础设施层 —— 小端序读写、日志与断言宏
 *
 * 本模块属于分层架构最底层（基础设施层），只依赖 C 标准库。
 * 所有多字节字段在 Seasky 协议中均按小端序（Little-Endian）传输，
 * 因此读/写统一通过本文件提供的函数完成，禁止直接把结构体内存
 * memcpy 到线格式（ARM 上 float/uint8 混排存在 padding）。
 *
 * 设计要点：
 *   1. 读写函数使用 memcpy 做 float <-> uint32 的类型双关
 *      （C 标准中唯一安全的 type-punning 方式，避免 -O2 严格别名优化问题）；
 *   2. 日志按等级输出到不同流：INFO→stdout，WARN/ERR→stderr；
 *   3. APP_ASSERT 只打印诊断信息，不 abort（长期运行程序不应因单帧异常退出）。
 *
 * @note 本文件与本地真实项目 ZZZL_nav2_real-world_application 的
 *       seasky_protocol.h 中 seasky_read_u16_le 等内联函数等价，
 *       这里改为普通函数以便独立编译与单元测试。
 */
#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/** @brief 程序名（用于日志前缀与命令行提示） */
#define APP_NAME "seasky_telemetry"

/** @brief 程序版本号 */
#define APP_VERSION "0.9"

/**
 * @brief 从缓冲区小端读取 16 位无符号整数
 * @param p 指向至少 2 字节的缓冲区（不可为 NULL）
 * @return 读出的 16 位整数
 */
uint16_t rd_u16_le(const uint8_t *p);

/**
 * @brief 从缓冲区小端读取 32 位无符号整数
 * @param p 指向至少 4 字节的缓冲区（不可为 NULL）
 * @return 读出的 32 位整数
 */
uint32_t rd_u32_le(const uint8_t *p);

/**
 * @brief 从缓冲区小端读取 IEEE-754 单精度浮点数
 * @param p 指向至少 4 字节的缓冲区（不可为 NULL）
 * @return 读出的 float 值
 */
float rd_f32_le(const uint8_t *p);

/**
 * @brief 向缓冲区小端写入 16 位无符号整数
 * @param p 指向至少 2 字节的缓冲区（不可为 NULL）
 * @param v 待写入的值
 */
void wr_u16_le(uint8_t *p, uint16_t v);

/**
 * @brief 向缓冲区小端写入 32 位无符号整数
 * @param p 指向至少 4 字节的缓冲区（不可为 NULL）
 * @param v 待写入的值
 */
void wr_u32_le(uint8_t *p, uint32_t v);

/**
 * @brief 向缓冲区小端写入 IEEE-754 单精度浮点数
 * @param p 指向至少 4 字节的缓冲区（不可为 NULL）
 * @param v 待写入的 float 值
 */
void wr_f32_le(uint8_t *p, float v);

/**
 * @brief 通用日志输出（带等级前缀，自动追加换行）
 * @param stream 输出流（stdout/stderr）
 * @param level  等级字符串，如 "INFO" / "WARN" / "ERR"
 * @param fmt    printf 风格格式串
 * @param ...    格式串参数
 */
void log_emit(FILE *stream, const char *level, const char *fmt, ...);

/**
 * @brief 输出 [INFO] 前缀日志到 stdout
 *
 * 用法与 printf 一致：LOG_INFO("解析帧数 %u", n)。
 */
#define LOG_INFO(...) log_emit(stdout, "INFO", __VA_ARGS__)

/**
 * @brief 输出 [WARN] 前缀日志到 stderr
 */
#define LOG_WARN(...) log_emit(stderr, "WARN", __VA_ARGS__)

/**
 * @brief 输出 [ERR] 前缀日志到 stderr
 */
#define LOG_ERR(...) log_emit(stderr, "ERR", __VA_ARGS__)

/**
 * @brief 轻量断言：条件不成立时打印诊断信息（不终止进程）
 *
 * 常用于长期运行的遥测程序：宁可记录一条错误也不能崩溃。
 */
#define APP_ASSERT(cond)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            LOG_ERR("断言失败: %s (%s:%d)", #cond, __FILE__, __LINE__);        \
        }                                                                      \
    } while (0)

#endif /* COMMON_H */
