/**
 * @file    app.h
 * @brief   应用层 —— 应用上下文组装、回放/模拟运行、统计打印与资源释放
 *
 * app 是唯一同时持有全部模块实例的“组合根”（composition root）：
 *   - app_init()：初始化各模块（静态内存，不分配堆内存）、打开日志/回放、
 *     注册告警规则、把解帧回调指向 dispatch；
 *   - app_run_replay()：把回放字节灌入环形缓冲并驱动解帧与 tick；
 *   - app_run_generate()：内置模拟源，按消息类型合成帧并走同一条链路；
 *   - app_tick()：推进时间、指令出队并组帧下发；
 *   - app_print_stats()：打印帧/错误/历史/日志/告警/统计摘要；
 *   - app_shutdown()：刷新索引、关闭日志与数据源。
 *
 * 分层约束：数据管理层只消费 parser 回调，不直接读环形缓冲；
 * app 只做组装与编排，不包含协议/数据结构算法细节。
 */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

#include "alarm_engine.h"
#include "command_queue.h"
#include "device_registry.h"
#include "dispatch.h"
#include "log_store.h"
#include "mem_pool.h"
#include "parser.h"
#include "ringbuf.h"
#include "sim_source.h"
#include "stats.h"
#include "telemetry_history.h"

/**
 * @brief 应用上下文（唯一全局对象，按契约字段顺序定义）
 */
typedef struct AppCtx {
    RingBuffer rx_rb;           /**< 接收环形缓冲（1024B） */
    Parser parser;              /**< 解帧状态机 */
    DeviceRegistry reg;         /**< 设备注册表（哈希表） */
    TelemetryHistory hist;      /**< 遥测历史（4096 条） */
    WindowedStats stats;        /**< 滑动窗口统计（256 样本） */
    AlarmEngine alarm;          /**< 告警引擎 */
    CommandQueue cmdq;          /**< 指令队列（FIFO + 优先级堆） */
    LogStore log;               /**< 二进制日志 */
    MemPool pool;               /**< 内存池（512B × 64 块） */
    SimSource sim;              /**< 回放数据源 */
    uint32_t now_ms;            /**< 当前时间戳（ms） */
    uint32_t frames_total;      /**< 累计解析帧数 */
    uint32_t bytes_total;       /**< 累计灌入字节数 */
    bool running;               /**< 运行标志 */
} AppCtx;

/**
 * @brief 初始化应用（组合根）
 * @param app         应用上下文（不可为 NULL，内部清零）
 * @param replay_path 回放文件路径；NULL 表示不打开文件（内置模拟源模式）
 * @param log_path    二进制日志路径；NULL 表示禁用日志
 * @return true 成功；false 参数非法、回放文件或日志打开失败
 */
bool app_init(AppCtx *app, const char *replay_path, const char *log_path);

/**
 * @brief 主循环单步：推进时间、指令出队下发
 * @param app 应用上下文（不可为 NULL）
 * @return true 应用仍在运行；false 参数非法或已停止
 */
bool app_tick(AppCtx *app);

/**
 * @brief 关闭应用：刷新索引入口、回写日志头、关闭文件
 * @param app 应用上下文（可为 NULL）
 */
void app_shutdown(AppCtx *app);

/**
 * @brief 打印统计摘要（帧/错误/历史/日志/告警/队列/窗口统计）
 * @param app 应用上下文（不可为 NULL）
 */
void app_print_stats(const AppCtx *app);

/**
 * @brief 回放模式主循环：从 sim 读取字节 → ringbuf → parser → tick
 * @param app 应用上下文（已 app_init 且打开了回放文件）
 * @return 实际灌入的总字节数；参数非法或未打开回放文件返回 0
 */
uint32_t app_run_replay(AppCtx *app);

/**
 * @brief 内置模拟源模式：按消息类型合成帧并走同一条解帧/分发链路
 * @param app    应用上下文（已 app_init）
 * @param frames 生成帧数
 * @param seed   随机种子（固定种子可复现）
 * @return 实际生成的字节数；参数非法返回 0
 */
uint32_t app_run_generate(AppCtx *app, uint32_t frames, uint32_t seed);

#endif /* APP_H */
