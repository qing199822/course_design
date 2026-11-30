/**
 * @file    sim_source.h
 * @brief   链路层 —— 回放文件数据源（将 replay.bin 字节流灌入链路层）
 *
 * 与 tools/gen_replay.py 配合：脚本生成固定种子的混合回放数据
 * （正常帧 + 坏 CRC + 粘包 + 半包 + 噪声），本模块按块读出。
 *
 * @note 题目 FR1 的“内置模拟源”在 app_run_generate() 中实现（按消息类型
 *       合成帧并通过组帧函数灌入同一链路），与文件回放共用解帧路径，
 *       保证两条数据源的可复现性与可测试性。
 */
#ifndef SIM_SOURCE_H
#define SIM_SOURCE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/** @brief 回放数据源 */
typedef struct {
    FILE *fp;             /**< 打开的回放文件句柄 */
    uint32_t bytes_read;  /**< 累计读取字节数 */
    uint32_t frames;      /**< 累计读取批次（供诊断） */
} SimSource;

/**
 * @brief 打开回放文件
 * @param s    数据源（不可为 NULL，内部清零）
 * @param path 文件路径（不可为 NULL）
 * @return true 成功；false 参数非法或文件打不开
 */
bool sim_open(SimSource *s, const char *path);

/**
 * @brief 从回放文件读取一块字节
 * @param s   数据源（已 sim_open，不可为 NULL）
 * @param buf 输出缓冲区（不可为 NULL）
 * @param max 最多读取字节数
 * @return 实际读取字节数；0 表示文件结束或参数非法
 */
uint16_t sim_read(SimSource *s, uint8_t *buf, uint16_t max);

/**
 * @brief 关闭回放文件
 * @param s 数据源（可为 NULL；未打开时直接返回）
 */
void sim_close(SimSource *s);

#endif /* SIM_SOURCE_H */
