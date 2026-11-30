/**
 * @file    main.c
 * @brief   应用层 —— 命令行入口（replay / generate / stats / export / selftest / help）
 *
 * 子命令约定：
 *   replay   [replay.bin] [telemetry.log]  回放文件并打印统计（默认 data/ 下路径）
 *   generate [frames] [seed]               内置模拟源生成并解析后打印统计
 *   stats                                  回放并输出统计摘要（含 TODO 提示）
 *   export                                 把已有日志导出 CSV（TODO：当前打印提示）
 *   selftest                               进程内快速自检（CRC/组帧/解帧）
 *   help                                   打印帮助
 *
 * 返回码：0 成功；1 参数/文件/运行错误；selftest 有失败项返回 1。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "app.h"
#include "common.h"
#include "crc.h"
#include "protocol.h"

/** @brief 默认回放文件路径 */
#define DEFAULT_REPLAY_PATH "data/replay.bin"

/** @brief 默认二进制日志路径 */
#define DEFAULT_LOG_PATH "data/telemetry.log"

/** @brief 默认 CSV 导出路径 */
#define DEFAULT_CSV_PATH "data/export.csv"

/**
 * @brief 打印命令行帮助
 * @param prog 程序名（argv[0]）
 */
static void print_usage(const char *prog)
{
    printf("%s v%s —— 机器人下位机串口协议解析与遥测数据管理\n", APP_NAME, APP_VERSION);
    printf("用法:\n");
    printf("  %s replay   [replay.bin] [telemetry.log]  回放字节流并打印统计\n", prog);
    printf("  %s generate [frames] [seed]               内置模拟源生成并解析\n", prog);
    printf("  %s stats                                  回放并输出统计摘要\n", prog);
    printf("  %s export                                 导出 CSV（TODO 待实现）\n", prog);
    printf("  %s selftest                               进程内快速自检\n", prog);
    printf("  %s help                                   显示本帮助\n", prog);
    printf("\n默认路径: 回放=%s 日志=%s CSV=%s\n", DEFAULT_REPLAY_PATH,
           DEFAULT_LOG_PATH, DEFAULT_CSV_PATH);
}

/**
 * @brief 打印文件大小（字节）
 * @param path 文件路径
 */
static void print_file_size(const char *path)
{
    struct stat st;

    if (path == NULL) {
        return;
    }
    if (stat(path, &st) == 0) {
        printf("日志文件        : %s（磁盘大小 %ld B）\n", path, (long)st.st_size);
    } else {
        printf("日志文件        : %s（stat 失败，可能未创建）\n", path);
    }
}

/**
 * @brief 执行回放/统计子命令
 * @param replay_path 回放文件路径
 * @param log_path    日志路径
 * @param extra_todo  是否额外打印 TODO 查询提示（stats 子命令）
 * @return 进程返回码
 */
static int run_replay(const char *replay_path, const char *log_path, bool extra_todo)
{
    AppCtx app;
    TelemetryRecord rec;

    if (!app_init(&app, replay_path, log_path)) {
        LOG_ERR("初始化失败（回放文件: %s，日志: %s）", replay_path, log_path);
        return 1;
    }

    LOG_INFO("开始回放: %s", replay_path);
    (void)app_run_replay(&app);
    app_print_stats(&app);

    if (extra_todo) {
        uint16_t found = hist_range_by_time(&app.hist, 0U, 0xFFFFFFFFU, &rec, 1U);
        printf("历史区间查询    : 返回 %u 条（[TODO] 二分区间查询待实现）\n",
               (unsigned)found);
    }

    app_shutdown(&app);
    print_file_size(log_path);
    LOG_INFO("回放结束，统计与日志已输出");
    return 0;
}

/**
 * @brief 执行内置模拟源子命令
 * @param frames 生成帧数
 * @param seed   随机种子
 * @return 进程返回码
 */
static int run_generate(uint32_t frames, uint32_t seed)
{
    AppCtx app;
    uint32_t bytes;

    if (!app_init(&app, NULL, DEFAULT_LOG_PATH)) {
        LOG_ERR("初始化失败（日志路径: %s，请确认 data/ 目录存在）",
                DEFAULT_LOG_PATH);
        return 1;
    }

    LOG_INFO("内置模拟源: 生成 %u 帧（种子 %u）", (unsigned)frames, (unsigned)seed);
    bytes = app_run_generate(&app, frames, seed);
    printf("模拟源生成字节数: %u B\n", (unsigned)bytes);
    app_print_stats(&app);

    app_shutdown(&app);
    print_file_size(DEFAULT_LOG_PATH);
    return 0;
}

/**
 * @brief 执行 CSV 导出子命令（TODO 路径：打印提示，不产生假数据）
 * @return 进程返回码
 */
static int run_export(void)
{
    LogStore ls;
    bool ok;

    if (!log_open(&ls, DEFAULT_LOG_PATH, false)) {
        LOG_ERR("无法打开日志: %s（请先运行 make demo 或 replay）", DEFAULT_LOG_PATH);
        return 1;
    }

    ok = log_export_csv(&ls, DEFAULT_CSV_PATH);
    log_close(&ls);

    if (!ok) {
        printf("[TODO] CSV 导出尚未实现（答辩前完成 log_export_csv，见 README 待实现清单）\n");
        return 0;
    }
    printf("CSV 已导出: %s\n", DEFAULT_CSV_PATH);
    return 0;
}

/** @brief selftest 捕获上下文 */
typedef struct {
    uint16_t count;   /**< 收到的帧数 */
    uint16_t msg_id;  /**< 最后一帧消息 ID */
    float value;      /**< 最后一帧主指标 */
} SelfTestCapture;

/**
 * @brief selftest 帧回调：统计帧数并记录 yaw 值
 * @param user    捕获上下文
 * @param msg_id  消息 ID
 * @param flags   帧标志
 * @param payload 载荷
 * @param len     载荷长度
 */
static void selftest_on_frame(void *user, uint16_t msg_id, uint16_t flags,
                              const uint8_t *payload, uint16_t len)
{
    SelfTestCapture *cap = (SelfTestCapture *)user;

    (void)flags;
    if (cap == NULL) {
        return;
    }
    cap->count++;
    cap->msg_id = msg_id;
    if (msg_id == (uint16_t)MSG_YAW) {
        YawData yd;
        if (seasky_unpack_yaw(&yd, payload, len)) {
            cap->value = yd.yaw;
        }
    }
}

/**
 * @brief 进程内快速自检（CRC 向量 + 组帧 + 解帧往返）
 * @return 0 全部通过；1 存在失败项
 */
static int run_selftest(void)
{
    int pass = 0;
    int fail = 0;

    /* 1) CRC-8 向量与本地实现一致 */
    {
        const uint8_t v[3] = {0xA5U, 0x19U, 0x00U};
        uint8_t got = crc_8(v, 3U);
        if (got == 0x6EU) {
            pass++;
            printf("[PASS] CRC-8 向量 {0xA5,0x19,0x00} = 0x6E\n");
        } else {
            fail++;
            printf("[FAIL] CRC-8 向量: 期望 0x6E，实际 0x%02X\n", (unsigned)got);
        }
    }

    /* 2) CRC-16 向量（初值 0xFFFF，标准 MODBUS 校验值） */
    {
        const uint8_t *s = (const uint8_t *)"123456789";
        uint16_t got = crc_16(s, 9U);
        if (got == 0x4B37U) {
            pass++;
            printf("[PASS] CRC-16(\"123456789\") = 0x4B37（初值 0xFFFF）\n");
        } else {
            fail++;
            printf("[FAIL] CRC-16 向量: 期望 0x4B37，实际 0x%04X\n", (unsigned)got);
        }
    }

    /* 3) 组帧 + 解帧往返：yaw 消息经 build_frame → parser 还原 */
    {
        RingBuffer rb;
        Parser parser;
        SelfTestCapture cap;
        uint8_t payload[WIRE_LEN_YAW];
        uint8_t frame[SEASKY_TX_BUF_SIZE];
        YawData yd;
        YawData out;
        uint16_t frame_len;
        bool delivered = false;

        (void)memset(&cap, 0, sizeof(cap));
        yd.yaw = 1.25f;
        (void)seasky_pack_yaw(payload, &yd);
        frame_len = seasky_build_frame(frame, (uint16_t)MSG_YAW, payload,
                                       (uint16_t)WIRE_LEN_YAW);

        ring_buf_init(&rb);
        parser_init(&parser, &rb, selftest_on_frame, &cap);
        for (uint16_t i = 0U; i < frame_len; i++) {
            delivered = parser_feed_byte(&parser, frame[i], 10U) || delivered;
        }

        (void)memset(&out, 0, sizeof(out));
        (void)seasky_unpack_yaw(&out, payload, (uint16_t)WIRE_LEN_YAW);
        if (delivered && cap.count == 1U && cap.value == 1.25f) {
            pass++;
            printf("[PASS] 组帧/解帧往返：1 帧，yaw=%.2f\n", (double)cap.value);
        } else {
            fail++;
            printf("[FAIL] 组帧/解帧往返：帧数 %u，yaw=%.2f\n", (unsigned)cap.count,
                   (double)cap.value);
        }
    }

    printf("selftest: %d PASS, %d FAIL\n", pass, fail);
    return (fail == 0) ? 0 : 1;
}

int main(int argc, char **argv)
{
    const char *cmd = (argc > 1) ? argv[1] : "help";

    if (strcmp(cmd, "replay") == 0) {
        const char *replay_path = (argc > 2) ? argv[2] : DEFAULT_REPLAY_PATH;
        const char *log_path = (argc > 3) ? argv[3] : DEFAULT_LOG_PATH;
        return run_replay(replay_path, log_path, false);
    }
    if (strcmp(cmd, "stats") == 0) {
        return run_replay(DEFAULT_REPLAY_PATH, DEFAULT_LOG_PATH, true);
    }
    if (strcmp(cmd, "generate") == 0) {
        uint32_t frames = 2000U;
        uint32_t seed = 12345U;
        if (argc > 2) {
            frames = (uint32_t)strtoul(argv[2], NULL, 10);
        }
        if (argc > 3) {
            seed = (uint32_t)strtoul(argv[3], NULL, 10);
        }
        if (frames == 0U) {
            LOG_ERR("frames 必须大于 0");
            return 1;
        }
        return run_generate(frames, seed);
    }
    if (strcmp(cmd, "export") == 0) {
        return run_export();
    }
    if (strcmp(cmd, "selftest") == 0) {
        return run_selftest();
    }
    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0 ||
        strcmp(cmd, "-h") == 0) {
        print_usage(argv[0]);
        return 0;
    }

    LOG_ERR("未知子命令: %s", cmd);
    print_usage(argv[0]);
    return 1;
}
