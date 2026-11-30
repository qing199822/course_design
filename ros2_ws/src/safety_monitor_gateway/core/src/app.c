/**
 * @file    app.c
 * @brief   应用层实现 —— 组合根：组装模块、回放/模拟运行、统计打印与关闭
 *
 * 职责边界：
 *   - 唯一持有全部模块实例（AppCtx），负责初始化顺序与依赖注入；
 *   - 把 parser 的帧回调接到 dispatch，形成“解帧 → 分发 → 数据管理”数据流；
 *   - 提供回放（文件）与内置模拟源两种运行方式，共用同一条链路；
 *   - 不实现协议/数据结构算法细节（那些在各模块内）。
 *
 * 内存：全部模块使用静态存储（内存池、静态节点池、定长数组），
 *      运行期不依赖 malloc，符合 NFR1。
 */
#include "app.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "hal_host.h"
#include "protocol.h"

/** @brief 应用级静态内存池区（512B × 64 块，8 字节对齐） */
static _Alignas(8) uint8_t s_app_pool_area[(size_t)POOL_BLOCK_SIZE * POOL_BLOCK_COUNT];

/** @brief 指令下发延迟累计（ms） */
static uint32_t s_cmd_latency_sum_ms;

/** @brief 指令下发延迟样本数 */
static uint32_t s_cmd_latency_count;

/** @brief 回放/模拟灌入块大小（字节） */
#define APP_READ_CHUNK 512U

/**
 * @brief parser 帧回调：调用分发表并把帧计入总帧数
 * @param user    应用上下文（app_init 时注入）
 * @param msg_id  消息 ID
 * @param flags   帧标志
 * @param payload 载荷
 * @param len     载荷长度
 */
static void app_on_frame(void *user, uint16_t msg_id, uint16_t flags,
                         const uint8_t *payload, uint16_t len)
{
    AppCtx *app = (AppCtx *)user;

    if (app == NULL) {
        return;
    }
    app->frames_total++;
    (void)dispatch_frame(app, msg_id, flags, payload, len);
}

/**
 * @brief 注册宿舍/实验室安全告警规则
 * @param app 应用上下文
 */
static void app_register_alarm_rules(AppCtx *app)
{
    AlarmRule rule;

    (void)memset(&rule, 0, sizeof(rule));
    rule.key = (uint16_t)MSG_ENVIRONMENT;
    rule.hi = 35.0f;
    rule.lo = 5.0f;
    rule.hysteresis = 1.0f;
    rule.min_duration_ms = 500U;
    rule.level = ALARM_WARN;
    (void)alarm_add_rule(&app->alarm, &rule);

    (void)memset(&rule, 0, sizeof(rule));
    rule.key = (uint16_t)MSG_SMOKE_DENSITY;
    rule.hi = 0.70f;
    rule.lo = -0.01f;
    rule.hysteresis = 0.10f;
    rule.min_duration_ms = 200U;
    rule.level = ALARM_CRITICAL;
    (void)alarm_add_rule(&app->alarm, &rule);

    (void)memset(&rule, 0, sizeof(rule));
    rule.key = (uint16_t)MSG_POWER_METER;
    rule.hi = 8.0f;
    rule.lo = -0.01f;
    rule.hysteresis = 0.5f;
    rule.min_duration_ms = 1000U;
    rule.level = ALARM_WARN;
    (void)alarm_add_rule(&app->alarm, &rule);

    (void)memset(&rule, 0, sizeof(rule));
    rule.key = (uint16_t)MSG_AIR_QUALITY;
    rule.hi = 1200.0f;
    rule.lo = 0.0f;
    rule.hysteresis = 80.0f;
    rule.min_duration_ms = 1000U;
    rule.level = ALARM_WARN;
    (void)alarm_add_rule(&app->alarm, &rule);
}

/**
 * @brief 入队 3 条演示用下行指令（FIFO 普通优先级）
 *
 * 用途：验证 pack → 组帧 → hal_send 的下行链路与队列计数；
 * 紧急优先级堆路径为 TODO（cmd_push 对 priority>0 返回 false）。
 *
 * @param app 应用上下文
 */
static void app_enqueue_demo_commands(AppCtx *app)
{
    CmdNode node;
    uint8_t payload[CMD_PAYLOAD_MAX];
    uint16_t n;

    /* 1) 心跳（上位机→MCU，7B） */
    {
        HeartbeatHostToMcu hb;
        (void)memset(&hb, 0, sizeof(hb));
        hb.timestamp = 100U;
        hb.battery = 80U;
        hb.life = 3U;
        hb.color = 1U;
        hb.bullet = 200U;
        n = seasky_pack_heartbeat_host(payload, &hb);
        (void)memset(&node, 0, sizeof(node));
        node.msg_id = (uint16_t)MSG_HEARTBEAT;
        (void)memcpy(node.payload, payload, (size_t)n);
        node.len = n;
        node.priority = 0U;
        node.enqueue_ms = app->now_ms;
        (void)cmd_push(&app->cmdq, &node);
    }

    /* 2) 视觉控制（上位机→MCU，5B） */
    {
        ControlData cd;
        (void)memset(&cd, 0, sizeof(cd));
        cd.velocity_top = 15.0f;
        cd.shoot = 0U;
        n = seasky_pack_control(payload, &cd);
        (void)memset(&node, 0, sizeof(node));
        node.msg_id = (uint16_t)MSG_CONTROL;
        (void)memcpy(node.payload, payload, (size_t)n);
        node.len = n;
        node.priority = 0U;
        node.enqueue_ms = app->now_ms;
        (void)cmd_push(&app->cmdq, &node);
    }

    /* 3) 导航+云台合并包（上位机→MCU，25B） */
    {
        FixControlData fc;
        (void)memset(&fc, 0, sizeof(fc));
        fc.yaw = 0.5f;
        fc.pitch = 0.1f;
        fc.fire = 0U;
        fc.vx = 1.2f;
        fc.vy = 0.3f;
        fc.vz = 0.0f;
        fc.spin = 2.0f;
        n = seasky_pack_fix_control(payload, &fc);
        (void)memset(&node, 0, sizeof(node));
        node.msg_id = (uint16_t)MSG_FIX_CONTROL;
        (void)memcpy(node.payload, payload, (size_t)n);
        node.len = n;
        node.priority = 0U;
        node.enqueue_ms = app->now_ms;
        (void)cmd_push(&app->cmdq, &node);
    }
}

bool app_init(AppCtx *app, const char *replay_path, const char *log_path)
{
    if (app == NULL) {
        return false;
    }

    (void)memset(app, 0, sizeof(*app));

    /* 1) 基础设施与链路层 */
    hal_init();
    app->now_ms = hal_get_tick_ms();
    app->running = true;
    s_cmd_latency_sum_ms = 0U;
    s_cmd_latency_count = 0U;

    ring_buf_init(&app->rx_rb);
    pool_init(&app->pool, s_app_pool_area, (uint16_t)POOL_BLOCK_SIZE,
              (uint16_t)POOL_BLOCK_COUNT);

    /* 2) 协议层：parser 回调指向 dispatch（通过 app 上下文注入） */
    parser_init(&app->parser, &app->rx_rb, app_on_frame, app);

    /* 3) 数据管理层 */
    reg_init(&app->reg);
    hist_init(&app->hist);
    stats_init(&app->stats);
    alarm_init(&app->alarm);
    cmd_init(&app->cmdq);
    dispatch_register_hooks(app);

    /* 4) 业务装配：告警规则 + 演示指令 */
    app_register_alarm_rules(app);
    app_enqueue_demo_commands(app);

    /* 5) 持久化：二进制日志（NULL 表示禁用） */
    if (log_path != NULL) {
        if (!log_open(&app->log, log_path, true)) {
            LOG_ERR("无法创建日志文件: %s", log_path);
            app->running = false;
            return false;
        }
    }

    /* 6) 数据源：回放文件（NULL 表示使用内置模拟源） */
    if (replay_path != NULL) {
        if (!sim_open(&app->sim, replay_path)) {
            LOG_ERR("无法打开回放文件: %s（请先运行 python3 tools/gen_replay.py）",
                    replay_path);
            app_shutdown(app);
            return false;
        }
    }

    return true;
}

bool app_tick(AppCtx *app)
{
    CmdNode node;
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint16_t frame_len;

    if (app == NULL || !app->running) {
        return false;
    }

    app->now_ms = hal_get_tick_ms();

    /* 每 tick 最多下发 1 条指令：先堆后 FIFO，避免长阻塞 */
    if (cmd_pop(&app->cmdq, &node)) {
        frame_len = seasky_build_frame(frame, node.msg_id, node.payload, node.len);
        if (frame_len > 0U) {
            hal_send(frame, frame_len);
            s_cmd_latency_sum_ms += (uint32_t)(app->now_ms - node.enqueue_ms);
            s_cmd_latency_count++;
        }
    }
    return true;
}

uint32_t app_run_replay(AppCtx *app)
{
    uint8_t chunk[APP_READ_CHUNK];
    uint16_t got;
    uint32_t total = 0U;

    if (app == NULL || app->sim.fp == NULL) {
        return 0U;
    }

    while ((got = sim_read(&app->sim, chunk, (uint16_t)sizeof(chunk))) > 0U) {
        uint16_t i;
        for (i = 0U; i < got; i++) {
            /* 溢出时 ring_buf_put 会累计 overflow_count，不阻断回放 */
            (void)ring_buf_put(&app->rx_rb, chunk[i]);
        }
        app->bytes_total += (uint32_t)got;
        total += (uint32_t)got;

        app->now_ms = hal_get_tick_ms();
        (void)parser_process(&app->parser, app->now_ms);
        (void)app_tick(app);
    }

    /* 文件结束：清空剩余字节，并用 +101ms 触发半帧超时复位 */
    app->now_ms = hal_get_tick_ms();
    (void)parser_process(&app->parser, app->now_ms);
    (void)parser_process(&app->parser, (uint32_t)(app->now_ms + SEASKY_RX_TIMEOUT_MS + 1U));
    (void)app_tick(app);
    return total;
}

/** @brief 线性同余伪随机数（固定种子可复现） */
static uint32_t app_lcg_next(uint32_t *state)
{
    *state = (*state * 1664525U) + 1013904223U;
    return *state;
}

uint32_t app_run_generate(AppCtx *app, uint32_t frames, uint32_t seed)
{
    uint8_t payload[SEASKY_MAX_PAYLOAD];
    uint8_t frame[SEASKY_TX_BUF_SIZE];
    uint32_t rng = seed;
    uint32_t total = 0U;
    uint32_t i;

    if (app == NULL || frames == 0U) {
        return 0U;
    }

    for (i = 0U; i < frames; i++) {
        uint32_t r = app_lcg_next(&rng);
        uint16_t msg_id;
        uint16_t payload_len = 0U;
        uint16_t frame_len;
        uint16_t k;

        switch (i % 8U) {
        case 0U: {
            /* 心跳（MCU→上位机，5B） */
            HeartbeatMcuToHost hb;
            (void)memset(&hb, 0, sizeof(hb));
            hb.timestamp = (uint16_t)(i & 0xFFFFU);
            hb.set_launch = (uint8_t)(r & 1U);
            hb.set_arm = (uint8_t)((r >> 1) & 1U);
            hb.fault_flag = 0U;
            payload_len = seasky_pack_heartbeat_mcu(payload, &hb);
            msg_id = (uint16_t)MSG_HEARTBEAT;
            break;
        }
        case 1U: {
            /* 温度/湿度节点：yaw=温度，pitch=湿度 */
            GimbalRecv gr;
            gr.yaw = 18.0f + (float)(i % 20U);
            if ((i > 120U && i < 150U) || (i > 420U && i < 450U)) gr.yaw = 38.0f;
            gr.pitch = 45.0f + (float)((r >> 8) % 300U) / 10.0f;
            payload_len = seasky_pack_gimbal_recv(payload, &gr);
            msg_id = (uint16_t)MSG_GIMBAL;
            break;
        }
        case 2U: {
            /* 附加状态（MCU→上位机，5B） */
            AdditionalData ad;
            ad.launch = 1U;
            ad.arm = 1U;
            ad.base_hp_our = (uint8_t)(100U - (i % 100U));
            ad.base_hp_enemy = (uint8_t)(i % 100U);
            ad.judge_warning = 0U;
            payload_len = seasky_pack_additional(payload, &ad);
            msg_id = (uint16_t)MSG_ADDITIONAL;
            break;
        }
        case 3U: {
            /* 空气质量节点：vx=CO2 ppm */
            ImuData imu;
            imu.vx = 500.0f + (float)(r % 250U);
            if (i > 600U && i < 640U) imu.vx = 1500.0f;
            imu.vy = 0.0f;
            imu.vz = 0.0f;
            imu.ax = 0.0f;
            imu.ay = 0.0f;
            imu.az = 9.8f;
            payload_len = seasky_pack_imu(payload, &imu);
            msg_id = (uint16_t)MSG_IMU2;
            break;
        }
        case 4U: {
            /* 烟雾浓度：夜间制造一段连续高浓度事件 */
            YawData yd;
            yd.yaw = 0.05f + (float)(r % 20U) / 1000.0f;
            if (i > 760U && i < 800U) yd.yaw = 0.85f;
            payload_len = seasky_pack_yaw(payload, &yd);
            msg_id = (uint16_t)MSG_YAW;
            break;
        }
        case 5U: {
            /* 门磁状态：0=关闭，1=打开 */
            GameStatus gs;
            gs.stage_remain_time = (uint16_t)((i > 500U && i < 560U) ? 1U : 0U);
            gs.game_progress = 0U;
            payload_len = seasky_pack_game_status(payload, &gs);
            msg_id = (uint16_t)MSG_GAME_STATUS;
            break;
        }
        case 6U: {
            /* 电流计量：vx=安培，夜间持续高负载 */
            ChassisSpeed cs;
            cs.vx = 1.0f + (float)(r % 30U) / 10.0f;
            if (i > 500U && i < 560U) cs.vx = 9.5f;
            cs.vy = 0.0f;
            cs.vz = 0.0f;
            payload_len = seasky_pack_chassis(payload, &cs);
            msg_id = (uint16_t)MSG_CHASSIS;
            break;
        }
        default: {
            /* 哨兵状态（MCU→上位机，20B） */
            SentryState ss;
            ss.battery = (float)(100U - (i % 80U));
            ss.life = (float)(200U + (i % 100U));
            ss.color = 1.0f;
            ss.bullet = (float)(i % 500U);
            ss.fault_flag = 0.0f;
            payload_len = seasky_pack_sentry_state(payload, &ss);
            msg_id = (uint16_t)MSG_SENTRY_STATE;
            break;
        }
        }

        frame_len = seasky_build_frame(frame, msg_id, payload, payload_len);
        for (k = 0U; k < frame_len; k++) {
            (void)ring_buf_put(&app->rx_rb, frame[k]);
        }
        app->bytes_total += (uint32_t)frame_len;
        total += (uint32_t)frame_len;

        /* 模拟毫秒节拍时间戳，保证历史记录时间单调 */
        app->now_ms = hal_get_tick_ms() + i;
        (void)parser_process(&app->parser, app->now_ms);
        if ((i % 64U) == 0U) {
            (void)app_tick(app);
        }
    }

    app->now_ms = hal_get_tick_ms() + frames;
    (void)parser_process(&app->parser, app->now_ms);
    (void)parser_process(&app->parser, (uint32_t)(app->now_ms + SEASKY_RX_TIMEOUT_MS + 1U));
    (void)app_tick(app);
    return total;
}

/**
 * @brief reg_foreach 回调：打印一行设备/消息统计
 * @param entry 注册表条目
 * @param user  未使用
 */
static void app_print_reg_entry(const DeviceEntry *entry, void *user)
{
    (void)user;
    if (entry == NULL) {
        return;
    }
    printf("  0x%02X %-14s 帧数 %6u，最近值 %11.3f，最近时间 %u ms\n",
           (unsigned)entry->key, msg_id_name(entry->key),
           (unsigned)entry->frame_count, (double)entry->last_value,
           (unsigned)entry->last_ts_ms);
}

void app_print_stats(const AppCtx *app)
{
    uint32_t tx_frames = 0U;
    uint32_t tx_bytes = 0U;
    const AlarmRule *rule;
    uint16_t rule_count = 0U;
    uint16_t heap_note;
    float median = 0.0f;
    float p95 = 0.0f;
    bool have_median;
    bool have_p95;

    if (app == NULL) {
        return;
    }

    hal_get_tx_stats(&tx_frames, &tx_bytes);
    for (rule = app->alarm.rules; rule != NULL; rule = rule->next) {
        rule_count++;
    }
    heap_note = app->cmdq.heap_size;
    have_median = stats_median(&app->stats, &median);
    have_p95 = stats_percentile(&app->stats, 0.95f, &p95);

    printf("\n");
    printf("================ 宿舍/实验室安全监测统计 ================\n");
    printf("字节总数        : %u B\n", (unsigned)app->bytes_total);
    printf("解析成功帧数    : %u\n", (unsigned)app->frames_total);
    printf("CRC-8 错误      : %u\n", (unsigned)app->parser.stats.rx_crc8_err);
    printf("CRC-16 错误     : %u\n", (unsigned)app->parser.stats.rx_crc16_err);
    printf("超长帧          : %u\n", (unsigned)app->parser.stats.rx_oversize);
    printf("重同步次数      : %u\n", (unsigned)app->parser.stats.rx_resync);
    printf("环形缓冲溢出    : %u 字节（容量 %u B，可用 %u B）\n",
           (unsigned)app->parser.stats.rx_overflow, (unsigned)RING_BUF_SIZE,
           (unsigned)(RING_BUF_SIZE - 1U));
    printf("设备注册表条目  : %u\n", (unsigned)reg_count(&app->reg));
    printf("安全事件历史    : %u（容量 %u，累计写入 %u）\n",
           (unsigned)app->hist.count, (unsigned)HISTORY_CAP, (unsigned)app->hist.total);

    printf("----------------------------------------------------------\n");
    printf("滑动窗口统计    : 样本 %u / 容量 %u，均值 %.4f，方差 %.4f，最小 %.4f，最大 %.4f\n",
           (unsigned)app->stats.count, (unsigned)STATS_WINDOW,
           (double)stats_avg(&app->stats), (double)stats_variance(&app->stats),
           (double)stats_min(&app->stats), (double)stats_max(&app->stats));
    printf("                  中位数 %.4f，p95 %.4f\n",
           have_median ? (double)median : 0.0, have_p95 ? (double)p95 : 0.0);

    printf("告警引擎        : 规则 %u 条，活动告警 %u 条，记录 %u 条，累计生成 %u\n",
           (unsigned)rule_count, (unsigned)alarm_active(&app->alarm),
           (unsigned)app->alarm.count, (unsigned)app->alarm.total_generated);

    if (app->log.fp != NULL) {
        printf("二进制日志      : %s（已写 %u 条 / %u B，头 %u B，记录 %u B）\n",
               app->log.path, (unsigned)app->log.hdr.record_count,
               (unsigned)app->log.write_offset, (unsigned)sizeof(LogHeader),
               (unsigned)sizeof(LogRecord));
        printf("                  内存索引项：%u（每 64 条记录一项）\n",
               (unsigned)app->log.index_count);
    } else {
        printf("二进制日志      : 未启用\n");
    }

    printf("指令队列        : 入队 %u，出队 %u，待处理 %u，平均下发延迟 %.2f ms\n",
           (unsigned)app->cmdq.enqueued, (unsigned)app->cmdq.dequeued,
           (unsigned)cmd_pending(&app->cmdq),
           (s_cmd_latency_count > 0U)
               ? ((double)s_cmd_latency_sum_ms / (double)s_cmd_latency_count)
               : 0.0);
    printf("                  优先级堆元素：%u\n", (unsigned)heap_note);
    printf("HAL 发送统计    : %u 帧 / %u B（主机端仅统计，不输出串口）\n",
           (unsigned)tx_frames, (unsigned)tx_bytes);

    printf("----------------------------------------------------------\n");
    printf("消息类型统计（按设备注册表）:\n");
    reg_foreach(&app->reg, app_print_reg_entry, NULL);

    printf("==========================================================\n");
}

void app_shutdown(AppCtx *app)
{
    if (app == NULL) {
        return;
    }
    app->running = false;

    if (app->log.fp != NULL) {
        (void)log_flush_index(&app->log);
        log_close(&app->log);
    }
    sim_close(&app->sim);
}
