# 运行结果记录（RESULTS.md，真实输出）

> 本文件记录代码骨架在 **2026-11-19** 于本机的真实构建/测试/演示输出，供设计报告
> 附录B“调试与测试记录”引用。所有命令均在 `course_design/code/` 目录执行，
> 输出未经任何修改；TODO 项如实标注，未伪造任何数据。
>
> 代码骨架版本：`APP_VERSION "0.9"`；回放数据固定种子 `20261119`（可复现）。
> 本地真实项目 `/home/wangtao/ZZZL_nav2_real-world_application/` 仅作只读参考，未修改。

## 1. 测试环境

```text
Linux wangtao-System-Product-Name 6.8.0-134-generic #134~22.04.1-Ubuntu SMP PREEMPT_DYNAMIC Tue Jun 30 14:05:04 UTC  x86_64 x86_64 x86_64 GNU/Linux
gcc (Ubuntu 11.4.0-1ubuntu1~22.04.3) 11.4.0
GNU Make 4.3
Python 3.10.12
```

## 2. 构建：`make clean && make`（零警告）

**编译选项：`-std=c11 -Wall -Wextra -O2`；本输出中 `warning:` 行数 = 0（零警告）。**

```text
$ make clean && make
rm -rf build data
mkdir -p build/obj
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/alarm_engine.c -o build/obj/alarm_engine.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/app.c -o build/obj/app.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/command_queue.c -o build/obj/command_queue.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/common.c -o build/obj/common.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/crc.c -o build/obj/crc.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/device_registry.c -o build/obj/device_registry.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/dispatch.c -o build/obj/dispatch.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/hal_host.c -o build/obj/hal_host.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/log_store.c -o build/obj/log_store.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/mem_pool.c -o build/obj/mem_pool.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/parser.c -o build/obj/parser.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/protocol.c -o build/obj/protocol.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/ringbuf.c -o build/obj/ringbuf.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/sim_source.c -o build/obj/sim_source.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/stats.c -o build/obj/stats.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/telemetry_history.c -o build/obj/telemetry_history.o
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c src/main.c -o build/obj/main.o
cc -std=c11 -Wall -Wextra -O2 build/obj/alarm_engine.o build/obj/app.o build/obj/command_queue.o build/obj/common.o build/obj/crc.o build/obj/device_registry.o build/obj/dispatch.o build/obj/hal_host.o build/obj/log_store.o build/obj/mem_pool.o build/obj/parser.o build/obj/protocol.o build/obj/ringbuf.o build/obj/sim_source.o build/obj/stats.o build/obj/telemetry_history.o build/obj/main.o -o build/telemetry
[exit code: 0]
```

## 3. 单元测试：`make test`

```text
$ make test
cc -Iinclude -std=c11 -Wall -Wextra -O2 -MMD -MP -c tests/test_main.c -o build/obj/test_main.o
cc -std=c11 -Wall -Wextra -O2 build/obj/alarm_engine.o build/obj/app.o build/obj/command_queue.o build/obj/common.o build/obj/crc.o build/obj/device_registry.o build/obj/dispatch.o build/obj/hal_host.o build/obj/log_store.o build/obj/mem_pool.o build/obj/parser.o build/obj/protocol.o build/obj/ringbuf.o build/obj/sim_source.o build/obj/stats.o build/obj/telemetry_history.o build/obj/test_main.o -o build/run_tests
=== make test: 运行单元测试 ===
./build/run_tests
========== Seasky 遥测数据管理 单元测试 ==========
-- 基础设施层 --
[PASS] common 小端读写/NULL 安全（13 项断言）
[PASS] crc8 查表 vs 位运算 + 向量 0x6E（261 项断言）
[PASS] crc16 查表 vs 位运算 + 向量 0x4B37/0xBB3D（261 项断言）
[PASS] ringbuf 空/满/回绕/溢出/批量读（3098 项断言）
[PASS] mem_pool 分配/释放/耗尽/非法参数（19 项断言）
[PASS] hal_host tick 单调/发送统计（5 项断言）
-- 协议层 --
[PASS] protocol 12 组 pack/unpack 往返（73 项断言）
[PASS] protocol 线格式布局/组帧/消息名（22 项断言）
[PASS] parser 单帧（9 项断言）
[PASS] parser 粘包 3 帧（5 项断言）
[PASS] parser 半包两段（6 项断言）
[PASS] parser CRC-8 错重同步（4 项断言）
[PASS] parser CRC-16 错重同步（4 项断言）
[PASS] parser 长度超限（4 项断言）
[PASS] parser 纯噪声（4 项断言）
[PASS] parser 连续 0xA5（7 项断言）
[PASS] parser 半帧 100ms 超时（6 项断言）
[PASS] parser 环形缓冲批量处理/溢出快照（19 项断言）
-- 数据管理层 --
[PASS] dispatch 表驱动分发/长度校验/钩子绑定（20 项断言）
[PASS] registry 插入/更新/查找/节点上限（17 项断言）
[PASS] registry 遍历（5 项断言）
[PASS] history 覆盖写/逻辑下标（4109 项断言）
[PASS] stats 均值/方差（11 项断言）
[PASS] cmd 队列 FIFO（22 项断言）
[PASS] log 创建/追加/重开/尺寸（117 项断言）
[PASS] sim 回放数据源（12 项断言）
    集成结果: 回放 700 字节 → 解析 50 帧，历史 50 条，日志 50 条
[PASS] app 集成（50 帧回放）（64 项断言）
[PASS] TODO 函数参数校验/安全返回值（34 项断言）
-- TODO 用例（待本人实现后启用） --
[SKIP (TODO)] registry 删除/再散列（TODO）
[SKIP (TODO)] history 二分区间查询（TODO）
[SKIP (TODO)] stats 单调队列 min/max（TODO）
[SKIP (TODO)] stats 双堆中位数/p95（TODO）
[SKIP (TODO)] alarm 迟滞+持续时间评估（TODO）
[SKIP (TODO)] alarm 按等级/时间排序输出（TODO）
[SKIP (TODO)] cmd 紧急指令优先级堆（TODO）
[SKIP (TODO)] log 索引刷新（TODO）
[SKIP (TODO)] log 时间二分查询（TODO）
[SKIP (TODO)] log CSV 导出（TODO）

总计: PASS 28, SKIP (TODO) 10, FAIL 0，断言 8231 项
结果: ALL PASS（存在 TODO 跳过项）
[exit code: 0]
```

测试结论：**PASS 28 / SKIP (TODO) 10 / FAIL 0，断言 8231 项，退出码 0**。
10 个 SKIP 用例对应 README「待实现清单」中的 TODO 模块；无 FAIL，故退出码为 0。

## 4. 演示：`make demo`

`tools/gen_replay.py`（固定种子）生成 `data/replay.bin`，程序解析后打印统计。
TODO 模块打印提示而非崩溃/假数据。

```text
$ make demo
=== make demo: 回放 data/replay.bin ===
./build/telemetry replay
[INFO] 开始回放: data/replay.bin

==================== 遥测数据管理统计 ====================
字节总数        : 20668 B
解析成功帧数    : 999
CRC-8 错误      : 10
CRC-16 错误     : 14
超长帧          : 24
重同步次数      : 47
环形缓冲溢出    : 0 字节（容量 1024 B，可用 1023 B）
设备注册表条目  : 8
遥测历史条数    : 999（容量 4096，累计写入 999）
----------------------------------------------------------
滑动窗口统计    : 样本 256 / 容量 256，均值 149.3519，方差 82423.6875
                  [TODO] 单调队列 min/max、双堆中位数、p95 待实现
告警引擎        : 规则 3 条，活动告警 0 条，记录 0 条，累计生成 0
                  [TODO] 迟滞+持续时间判定、按等级/时间排序输出待实现
二进制日志      : data/telemetry.log（已写 999 条 / 71940 B，头 12 B，记录 72 B）
                  [TODO] 索引刷新、时间二分查询、CSV 导出待实现
指令队列        : 入队 3，出队 3，待处理 0，平均下发延迟 1.00 ms
                  [TODO] 紧急指令优先级堆待实现（当前堆元素 0）
HAL 发送统计    : 3 帧 / 67 B（主机端仅统计，不输出串口）
----------------------------------------------------------
消息类型统计（按设备注册表）:
  0x07 yaw            帧数    125，最近值       0.569，最近时间 2 ms
  0x08 game_status    帧数    124，最近值     271.000，最近时间 2 ms
  0x10 chassis        帧数    125，最近值       0.087，最近时间 2 ms
  0x02 gimbal         帧数    125，最近值      -0.577，最近时间 2 ms
  0x01 heartbeat      帧数    125，最近值     992.000，最近时间 2 ms
  0x04 additional     帧数    125，最近值       6.000，最近时间 2 ms
  0x20 sentry_state   帧数    125，最近值      61.000，最近时间 2 ms
  0x06 imu2           帧数    125，最近值       0.999，最近时间 2 ms
==========================================================
日志文件        : data/telemetry.log（磁盘大小 71940 B）
[INFO] 回放结束，统计与日志已输出
--- 运行产物 ---
-rw-rw-r-- 1 wangtao wangtao 20668 11月 19 21:09 data/replay.bin
-rw-rw-r-- 1 wangtao wangtao 71940 11月 19 21:09 data/telemetry.log
[exit code: 0]
```

### 4.1 demo 关键数字摘要

| 指标 | 真实值 | 说明 |
|---|---:|---|
| 回放文件字节数 | 20668 B | `data/replay.bin` |
| 解析成功帧数 | 999 | 1000 条正常帧中因半包恢复消耗 1 帧（真实行为） |
| CRC-8 错误 | 10 | 注入的 10 条坏帧头 CRC-8，全部检出 |
| CRC-16 错误 | 14 | 10 条注入坏帧 + 4 次半包导致的整帧校验失败 |
| 超长帧 | 24 | 2 个超长伪帧 + 连续 0xA5 噪声触发 |
| 重同步次数 | 47 | 坏帧/噪声后恢复的次数 |
| 环形缓冲溢出 | 0 字节 | 1024B 缓冲，逐块灌入未溢出（容量 1023B 可用） |
| 遥测历史条数 | 999（容量 4096） | 与解析帧数一致 |
| 二进制日志 | 71940 B（999 条 × 72B + 12B 头） | `data/telemetry.log` |
| 设备注册表条目 | 8 | 8 类上行消息各一条 |
| 指令队列 | 入队 3 / 出队 3 / 待处理 0 | FIFO 路径（优先级堆为 TODO） |
| HAL 发送统计 | 3 帧 / 67 B | 指令组帧下发 |

### 4.2 环境/退出码

```text
$ ls -l data/
总计 96
-rw-rw-r-- 1 wangtao wangtao 20668 11月 19 21:09 replay.bin
-rw-rw-r-- 1 wangtao wangtao 71940 11月 19 21:09 telemetry.log

```

## 5. 进程内自检：`./build/telemetry selftest`

```text
$ ./build/telemetry selftest
[PASS] CRC-8 向量 {0xA5,0x19,0x00} = 0x6E
[PASS] CRC-16("123456789") = 0x4B37（初值 0xFFFF）
[PASS] 组帧/解帧往返：1 帧，yaw=1.25
selftest: 3 PASS, 0 FAIL
[exit code: 0]
```

## 6. 补充性能测量（NFR1：回放 10 万帧吞吐 ≥ 20 万帧/秒）

```text
$ /usr/bin/time -f "耗时 %e s，最大常驻内存 %M KB" ./build/telemetry generate 100000 1
字节总数        : 2012500 B
解析成功帧数    : 100000
CRC-8 错误      : 0
环形缓冲溢出    : 0 字节（容量 1024 B，可用 1023 B）
耗时 0.18 s，最大常驻内存 1792 KB
```

解读：内置模拟源生成并解析 **100000 帧 / 2012500 字节** 用时 **0.18 s**，
约 **55.6 万帧/秒**（`-O2`、单线程），满足 NFR1 的 ≥20 万帧/秒指标；
解帧均摊 O(1)/字节，环形缓冲无溢出。该命令会覆盖 `data/telemetry.log`，
测量后已重新执行 `make demo` 恢复演示状态（本文件第 4 节为最终状态输出）。

## 7. TODO 清单状态（与 README 一致）

`make test` 中 10 个 TODO 用例打印 `SKIP (TODO)`：

1. `registry` 删除/再散列（`reg_remove` / `reg_rehash`）
2. `history` 二分区间查询（`hist_range_by_time`）
3. `stats` 单调队列 min/max（`stats_push` 队列维护 + `stats_min` / `stats_max`）
4. `stats` 双堆中位数/p95（`stats_median` / `stats_percentile`）
5. `alarm` 迟滞+持续时间评估（`alarm_feed`）
6. `alarm` 按等级/时间排序输出（`alarm_drain`）
7. `cmd` 紧急指令优先级堆（`cmd_push` / `cmd_pop` 堆路径）
8. `log` 索引刷新（`log_flush_index`）
9. `log` 时间二分查询（`log_query_range`）
10. `log` CSV 导出（`log_export_csv`）

共 **6 组 / 15 个 TODO 函数与扩展点**（详见 `README.md` 第 6 节）。
所有 TODO 函数当前均：可编译、参数校验、返回安全值（false / 0 / 0.0f / 空操作），
且由“TODO 函数参数校验/安全返回值”用例验证不崩溃。

## 8. 与规格/本地项目的一致性说明（差异记录）

1. **CRC-8 向量**：`crc_8({0xA5,0x19,0x00}) == 0x6E`（以本地 `crc8.c` 的 SHT75 表
   实际计算为准，并由测试内位运算参考实现与 Python 独立复算交叉确认）。
   本地 `crc16.h` 注释中的 `0x95` 系笔误，已在测试注释中说明，未采用。
2. **CRC-16 向量**：本实现按 §4.3 契约初值 `0xFFFF`（与本地 `crc16.c` 一致），
   `crc_16("123456789") == 0x4B37`（标准 CRC-16/MODBUS 校验值）。
   规格 §6.2 原先引用的标准 CRC-16/IBM(ARC) 向量 `0xBB3D` 对应初值 `0x0000`，
   测试中用 `update_crc_16` 从 0 起算独立验证；Lead 已确认以初值 0xFFFF 为准，
   并将 §6.2/附录B 标签改为 `0x4B37`（两种初值的向量同时保留说明）。
3. **编译期布局断言**（文档第二章难点二“用 _Static_assert 确认关键线长”）：
   - `protocol.h`：`WIRE_LEN_FIX_CONTROL == 25`、`WIRE_LEN_HEARTBEAT_HOST == 7`、
     `WIRE_LEN_HEARTBEAT_MCU == 5`、…、`SEASKY_TX_BUF_SIZE == 210`、
     `SEASKY_FRAME_OVERHEAD == 10`；
   - 全 float/uint8 结构体 `sizeof` 等于线格式（ChassisSpeed 12、SentryState 20、
     ImuData 24、YawData 4、GimbalRecv 8、AdditionalData 5）；
   - float/uint8 混排结构体断言 `sizeof >= WIRE_LEN_*`（FixControlData ≥25 等），
     说明 padding 存在，必须走 pack/unpack 而非 memcpy；
   - `crc.c`：`sizeof(CRC-8 表) == 256B`、`sizeof(CRC-16 表) == 512B`（合计 768B）；
   - `log_store.c`：`sizeof(LogHeader) == 12`、`sizeof(LogRecord) == 72`、
     `sizeof(LogIndexEntry) == 8`、索引容量 `1024 × 64 = 65536` 条。
4. **静态内存**：全部模块运行期不使用 malloc（内存池 512B×64 块、注册表 256 节点
   静态池、告警规则 64 节点静态池、队列节点走内存池、历史 4096 条定长数组、
   统计窗口 256 样本、日志索引 1024 项），符合 NFR1/NFR3。
5. **本地项目复用与适配**：CRC 两表、环形缓冲 SPSC 逻辑、解帧 FSM/重同步/超时、
   帧格式与线长常量均来自 `docs/mcu_reference/`；适配点详见 `README.md` 第 5 节与
   `src/parser.c`、`src/ringbuf.c`、`src/hal_host.c` 文件头注释。

## 9. 结果文件清单

```text
$ ls -l build/ data/ | sed -n "1,20p"
build/:
总计 152
drwxrwxr-x 2 wangtao wangtao   4096 11月 19 21:09 obj
-rwxrwxr-x 1 wangtao wangtao 102296 11月 19 21:09 run_tests
-rwxrwxr-x 1 wangtao wangtao  47664 11月 19 21:09 telemetry

data/:
总计 96
-rw-rw-r-- 1 wangtao wangtao 20668 11月 19 21:09 replay.bin
-rw-rw-r-- 1 wangtao wangtao 71940 11月 19 21:09 telemetry.log
```

**结论**：`make clean && make && make test && make demo` 全部成功（退出码 0），
编译零警告，单元测试无 FAIL（TODO 用例按约定 SKIP），演示输出真实可复现。
