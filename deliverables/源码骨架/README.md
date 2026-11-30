# 机器人下位机串口协议解析与遥测数据管理程序设计 —— 代码骨架

> 《程序设计综合课程设计》设计作品（代码骨架 + 单元测试 + 演示程序）。
> 唯一事实源：`../spec/设计规格说明.md`（§4 接口契约、§5/§6 数据结构与算法、§10 交付要求）。
>
> **诚信说明**：本目录是“设计阶段的代码骨架”。链路层/协议层/基础设施层/分发与应用组装
> 已完整实现并真实编译、测试、演示通过；数据管理层的核心算法按要求只保留
> **骨架 + TODO**，由作者本人完成、调试与答辩解释。所有测试/演示输出均为真实运行结果，
> 见 `RESULTS.md`，未做任何伪造。

---

## 1. 环境与构建

- 平台：GNU/Linux x86_64（Ubuntu 22.04，内核 6.8）
- 编译器：gcc 11.4.0；构建：GNU Make 4.3；演示数据生成：Python 3.10
- 编译选项：`-std=c11 -Wall -Wextra -O2`（**零警告**是验收硬指标）

```bash
cd code
make clean && make        # 编译，生成 build/telemetry
make test                 # 编译并运行单元测试（无 FAIL 时退出码 0）
make demo                 # 生成 data/replay.bin 并回放，打印统计
make run ARGS="generate 2000 12345"   # 其它子命令
```

| 目标 | 作用 | 产物 |
|---|---|---|
| `make` | 编译全部模块 + 主程序 | `build/telemetry` |
| `make test` | 编译并运行单元测试 | `build/run_tests`、控制台 PASS/SKIP/FAIL |
| `make demo` | 用固定种子生成混合回放数据并解析 | `data/replay.bin`、`data/telemetry.log` |
| `make clean` | 清理构建与运行产物 | — |

命令行子命令：

```text
replay   [replay.bin] [telemetry.log]   回放字节流并打印统计
generate [frames] [seed]                内置模拟源生成并解析
stats                                   回放并输出统计摘要（含 TODO 提示）
export                                  导出 CSV（当前打印 TODO 提示）
selftest                                进程内快速自检（CRC/组帧/解帧）
help                                    帮助
```

---

## 2. 目录结构

```text
code/
├── Makefile                 # all / test / demo / clean，-std=c11 -Wall -Wextra -O2
├── README.md                # 本文件（构建、模块、待实现清单）
├── include/                 # 16 个契约头文件（spec §4 逐一落地）
├── src/                     # 15 个模块实现 + main.c
├── tests/test_main.c        # 轻量断言框架 + 28 个已实现用例 + 10 个 TODO 占位用例
├── tools/gen_replay.py      # 固定种子生成混合回放数据（正常/坏CRC/粘包/半包/噪声）
├── data/                    # 运行时生成：replay.bin / telemetry.log
└── build/                   # 编译产物（make clean 删除）
```

> 说明：spec §3.5 写“13 个模块头文件”，但 §4 契约实际列出 16 个头文件
> （common / ringbuf / crc / protocol / parser / dispatch / mem_pool /
> device_registry / telemetry_history / stats / alarm_engine / command_queue /
> log_store / sim_source / hal_host / app）。本实现以 §4 为准，逐一落地为 16 个头文件。

---

## 3. 模块与职责

| 层 | 模块（文件） | 职责 |
|---|---|---|
| 基础设施 | `common.h/.c` | 小端读写（16/32/float）、日志宏（[INFO]/[WARN]/[ERR]）、断言宏 |
| 基础设施 | `hal_host.h/.c` | 主机 HAL：`clock_gettime(CLOCK_MONOTONIC)` 毫秒时基、发送统计、空临界区 |
| 基础设施 | `mem_pool.h/.c` | 定长块内存池（512B × 64 块，空闲链表，O(1) 分配/释放） |
| 链路层 | `ringbuf.h/.c` | SPSC 环形字节缓冲（1024B、2 的幂、位掩码取模、留一空槽判满、溢出计数） |
| 链路层 | `sim_source.h/.c` | 回放文件数据源（按块读取并计数） |
| 协议层 | `crc.h/.c` | CRC-8（SHT75 表 256B）+ CRC-16/IBM（表 512B）查表实现，两表合计 768B |
| 协议层 | `protocol.h/.c` | 帧常量、MsgID、12 组语义结构体、pack/unpack、`seasky_build_frame`、消息名表 |
| 协议层 | `parser.h/.c` | 三态解帧 FSM + 重同步 + 半帧 100ms 超时 + 错误计数 |
| 数据管理 | `dispatch.h/.c` | 表驱动分发（MsgID → 线长校验 → 处理函数 → 注册表/历史/统计/告警/日志） |
| 数据管理 | `device_registry.h/.c` | 64 桶哈希表（FNV-1a + 链地址法），设备最近值/时间/帧数 |
| 数据管理 | `telemetry_history.h/.c` | 4096 条定长环形历史，覆盖写、逻辑下标读取 |
| 数据管理 | `stats.h/.c` | 256 样本滑动窗口，avg/方差已实现；min/max/中位数/p95 为 TODO |
| 数据管理 | `alarm_engine.h/.c` | 规则链 + 512 条记录环；规则回插已实现，迟滞/持续时间/排序为 TODO |
| 数据管理 | `command_queue.h/.c` | 普通指令 FIFO（内存池节点）已实现；紧急优先级堆为 TODO |
| 数据管理 | `log_store.h/.c` | 二进制日志（12B 头 + 72B 记录），打开/追加/关闭已实现；索引/查询/CSV 为 TODO |
| 应用层 | `app.h/.c` | 组合根：模块初始化、回放/内置模拟源、指令下发、统计打印、关闭 |
| 应用层 | `main.c` | 命令行子命令解析与返回码 |

依赖方向（与 spec §3.2 一致）：
`main → app → {dispatch, command_queue, log_store, stats, alarm_engine} →
{device_registry, telemetry_history} → parser → {protocol, crc, ringbuf} →
{hal_host, mem_pool, common}`；tests 直接调用各模块接口。

---

## 4. 协议帧格式（与本地项目/MCU 固件一致）

```text
+------+--------+--------+-------+--------+--------+---------+--------+
| 0xA5 | Len_L  | Len_H  | CRC8  | MsgID  | Flags  | Payload | CRC16  |
+------+--------+--------+-------+--------+--------+---------+--------+
   1       2        3       4       2        2       Len        2
总帧长 = 10 + Len（SEASKY_FRAME_OVERHEAD + payload_len）
CRC8  = crc_8(字节 0..2)；CRC16 = crc_16(整帧除末尾 2 字节)
```

10 类消息：heartbeat(0x01)、gimbal(0x02)、control(0x03)、additional(0x04)、
fix_control(0x05)、imu2(0x06)、yaw(0x07)、game_status(0x08)、chassis(0x10)、
sentry_state(0x20)。长度上限 200B，组帧缓冲 210B，半帧超时 100ms。

**CRC 初值与向量（真实值）**：本实现按 §4.3 契约初值 `0xFFFF`（与本地项目
`docs/mcu_reference/crc16.c` 一致），因此 `crc_16("123456789") == 0x4B37`
（标准 CRC-16/MODBUS 校验值）；spec §6.2 的标准 CRC-16/IBM(ARC) 向量
`0xBB3D` 对应初值 `0x0000`，测试中用 `update_crc_16` 从 0 起算独立验证。
`crc_8({0xA5,0x19,0x00}) == 0x6E`（本地 `crc16.h` 注释中的 0x95 系笔误，
已用位运算参考实现与 Python 独立复算）。

---

## 5. 与本地真实项目的复用关系及适配点

复用来源：`/home/wangtao/ZZZL_nav2_real-world_application/docs/mcu_reference/`
（只读参考，未修改其中任何文件）。

| 复用内容 | 本地文件 | 适配点 |
|---|---|---|
| CRC-8/CRC-16 查表、初值、多项式 | `crc8.c/h`、`crc16.c/h` | 拆为 `crc.c/h`，表内容不变；补充位运算交叉验证测试 |
| 环形缓冲 SPSC 逻辑 | `ring_buffer.c/h` | `ring_buf_put_isr()` → `ring_buf_put()`；`hal_uart.h` 临界区在主机端退化为空操作 |
| 解帧 FSM、重同步、超时 | `seasky_protocol.c` 的 `seasky_process()` | 单字节推进抽象为 `parser_feed_byte()`；`now_ms` 改为参数以便测试；修正参考实现 `for` 内 `continue` 作用域问题（详见 `parser.c` 文件头注释）；新增 oversize/resync 计数 |
| 帧格式、线长常量、pack/unpack 布局 | `seasky_protocol.h/.c` | 补齐 10 类消息双向 pack+unpack；增加编译期 `_Static_assert` 锁定线长/结构体尺寸 |
| HAL 接口形态（init/send/tick/critical） | `hal_uart.h` | 主机实现：单调时钟 + 发送统计 + 空临界区（`hal_host.c`） |

---

## 6. 待实现清单（**答辩前必须完成**）

> 本骨架只保留 TODO，不实现下列核心算法；函数已能编译、完成参数校验并返回安全值
> （false / 0 / 0.0f / 空操作），`make test` 中对应用例打印 `SKIP (TODO)`。
> 完成后请把对应 `SKIP` 用例改为真实断言。

| # | 文件 | 函数 / 扩展点 | 目标算法与验收标准 |
|---|---|---|---|
| 1 | `src/device_registry.c` | `reg_remove` | 桶链前驱摘链、静态节点回收、`count--`；删除后 `reg_find` 返回 NULL |
| 2 | `src/device_registry.c` | `reg_rehash` | 负载因子 > 0.75 时扩容/重排；键分布均匀、查找仍正确 |
| 3 | `src/telemetry_history.c` | `hist_range_by_time` | 时间戳单调 → `lower_bound(t0)` 二分定位起点，顺序输出 `[t0,t1]`，O(log n + k) |
| 4 | `src/stats.c` | `stats_push` 的单调队列维护 + `stats_min` / `stats_max` | 双端数组存下标，入队弹尾部劣值、窗口满弹过期队首；min/max 取队首 O(1)，均摊 O(1) |
| 5 | `src/stats.c` | `stats_median` | 双堆（左大顶堆 ≤ 中位数、右小顶堆 ≥ 中位数）+ 惰性删除处理滑出窗口样本；O(log n) |
| 6 | `src/stats.c` | `stats_percentile` | 0<p<1，窗口内第 ceil(p·count) 小值（或插值）；p95 正确、参数非法返回 false |
| 7 | `src/alarm_engine.c` | `alarm_feed` | 迟滞判定（进入用 hi/lo，解除用 hi−hysteresis / lo+hysteresis）+ 最短持续时间；生成记录并写 text、`total_generated++` |
| 8 | `src/alarm_engine.c` | `alarm_drain` | 记录按（等级降序，时间升序）插入排序输出（n≤512，稳定） |
| 9 | `src/alarm_engine.c` | `alarm_active` | 维护规则运行时状态（active/since_ms），返回活动告警数 |
| 10 | `src/command_queue.c` | `cmd_push` 堆路径 | priority>0 从内存池取节点入大顶堆（尾部插入 + 上浮），O(log n) |
| 11 | `src/command_queue.c` | `cmd_pop` 堆路径 | 堆非空时弹出堆顶（堆尾换顶 + 下沉），先堆后 FIFO，O(log n) |
| 12 | `src/log_store.c` | `log_flush_index` | 每 64 条记录登记 `{offset, ts_ms}` 索引项并落盘（8B/项） |
| 13 | `src/log_store.c` | `log_query_range` | 索引上二分定位 t0 批次 → 顺序读过滤 `[t0,t1]`，最多 max 条 |
| 14 | `src/log_store.c` | `log_export_csv` | 表头 `ts_ms,msg_id,payload_hex`，逐条导出 |
| 15 | `src/stats.c` | （`stats_push` 内 TODO 注释） | 单调队列入队/过期弹出；与 min/max 同组完成 |

共 **6 组 / 15 个 TODO 函数与扩展点**（registry 2、history 1、stats 4、alarm 3、
cmd 2、log 3）。测试中对应 **10 个 SKIP 用例**（同组内合并），全部 PASS 后
`make test` 仍应保持“无 FAIL、退出码 0”。

---

## 7. 测试与演示说明

### 7.1 单元测试（`make test`）

- 轻量断言宏 `CHECK` / `CHECK_NEAR`，失败打印 `文件:行号: 表达式`；
- 已实现用例 28 个：common、crc（查表 vs 位运算交叉验证 + 真实向量）、
  ringbuf（空/满/回绕/溢出/批量读）、mem_pool、protocol（12 组 pack/unpack +
  线格式字节级布局 + 组帧）、parser（正常/粘包/半包/CRC8 错/CRC16 错/超长/
  噪声/连续 0xA5/超时/环形缓冲批量+溢出快照）、dispatch、registry（插入/更新/
  查找/遍历/节点上限）、history（覆盖写/逻辑下标）、stats（avg/方差）、
  cmd FIFO、log（创建/追加/重开/文件尺寸）、sim、hal、app 集成、
  “TODO 函数参数校验与安全返回值”；
- TODO 用例 10 个打印 `SKIP (TODO)`，不参与 PASS/FAIL；
- **退出码 0 当且仅当 FAIL 数为 0**；当前结果：PASS 28 / SKIP 10 / FAIL 0。

### 7.2 演示（`make demo`）

`tools/gen_replay.py` 用固定种子 `20261119` 生成 `data/replay.bin`：
1000 条正常帧 + 10 条坏 CRC-8 + 10 条坏 CRC-16 + 5 组半包 + 2 个超长伪帧 +
噪声段（含连续 0xA5）+ 文件末尾半帧。程序解析后打印字节数、解析帧数、
CRC8/CRC16 错、超长、重同步、溢出、历史条数、日志大小/路径、消息类型统计，
TODO 模块打印 `[TODO] ... 待实现` 提示（不崩溃、不产生假数据）。
真实输出见 `RESULTS.md`。

### 7.3 一致性约束

- 代码中的接口名/结构体字段/常量值与 `spec/设计规格说明.md` §4 一致；
- `protocol.h` 用 `_Static_assert` 在编译期锁定线格式长度
  （如 `WIRE_LEN_FIX_CONTROL == 25`）与全 float 结构体尺寸，
  并对 float/uint8 混排结构体断言 `sizeof >= 线格式长度`，说明 padding 问题；
- `crc.c` 用 `_Static_assert` 锁定两表尺寸 256B + 512B = 768B；
- `log_store.c` 用 `_Static_assert` 锁定 12B 头 / 72B 记录 / 8B 索引项；
- `README`、`RESULTS.md`、`SOURCE_LIST.md` 的数值均来自真实运行/统计。

---

## 8. 运行产物与清理

- `data/replay.bin`：回放输入（`make demo` 生成，可随时重新生成，结果确定）；
- `data/telemetry.log`：二进制日志（12B 头 + 999 条 × 72B 记录，演示运行生成）；
- `data/export.csv`：CSV 导出（TODO 实现后生成）；
- `make clean` 删除 `build/` 与 `data/`，随后 `make demo` 可完全重建。
