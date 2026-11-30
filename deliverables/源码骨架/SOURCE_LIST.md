# 源程序清单（文件树 + 行数 + 职责）

> 统计命令：`wc -l include/*.h src/*.c tests/test_main.c tools/gen_replay.py Makefile`
> 统计时间：2026-11-19；代码骨架共 **6846 行**（含 README 207 行，不含运行时生成物）。
> 所有文件均位于 `course_design/code/` 下；本地真实项目
> `/home/wangtao/ZZZL_nav2_real-world_application/` 仅作只读参考，未被修改。

## 1. 文件树

```text
course_design/code/
├── Makefile                     73 行
├── README.md                   207 行
├── include/
│   ├── alarm_engine.h          132 行
│   ├── app.h                    99 行
│   ├── command_queue.h          89 行
│   ├── common.h                114 行
│   ├── crc.h                    59 行
│   ├── device_registry.h       106 行
│   ├── dispatch.h               53 行
│   ├── hal_host.h               60 行
│   ├── log_store.h             132 行
│   ├── mem_pool.h               69 行
│   ├── parser.h                115 行
│   ├── protocol.h              448 行
│   ├── ringbuf.h                99 行
│   ├── sim_source.h             49 行
│   ├── stats.h                 132 行
│   └── telemetry_history.h      77 行
├── src/
│   ├── alarm_engine.c          109 行
│   ├── app.c                   513 行
│   ├── command_queue.c         136 行
│   ├── common.c                 89 行
│   ├── crc.c                   110 行
│   ├── device_registry.c       161 行
│   ├── dispatch.c              225 行
│   ├── hal_host.c               88 行
│   ├── log_store.c             181 行
│   ├── main.c                  306 行
│   ├── mem_pool.c              102 行
│   ├── parser.c                249 行
│   ├── protocol.c              399 行
│   ├── ringbuf.c               120 行
│   ├── sim_source.c             58 行
│   ├── stats.c                 154 行
│   └── telemetry_history.c      69 行
├── tests/
│   └── test_main.c            1482 行
├── tools/
│   └── gen_replay.py           196 行
├── data/                       运行时生成：replay.bin、telemetry.log
└── build/                      编译产物：telemetry、run_tests、obj/
```

## 2. 各文件职责（一句话）

| 文件 | 行数 | 职责 |
|---|---:|---|
| `Makefile` | 73 | 构建脚本：`all` / `test` / `demo` / `clean`，C11 + `-Wall -Wextra -O2` |
| `include/common.h` | 114 | 声明小端 16/32/float 读写、日志宏（`LOG_INFO/WARN/ERR`）与断言宏 |
| `src/common.c` | 89 | 实现小端读写（float 用 memcpy 双关）与带等级前缀的日志输出 |
| `include/ringbuf.h` | 99 | SPSC 环形字节缓冲类型与接口（1024B、位掩码、溢出计数） |
| `src/ringbuf.c` | 120 | 实现环形缓冲入队/出队/批量读/可用量/清空，临界区调用主机空实现 |
| `include/crc.h` | 59 | CRC-8（SHT75）与 CRC-16/IBM 常量、接口及真实向量说明 |
| `src/crc.c` | 110 | 256B CRC-8 表 + 512B CRC-16 表查表实现（与本地项目一致，含尺寸静态断言） |
| `include/protocol.h` | 448 | 帧常量、10 类 MsgID、12 组语义结构体、pack/unpack/组帧/消息名声明与编译期布局断言 |
| `src/protocol.c` | 399 | 实现 12 组 pack/unpack、`seasky_build_frame` 组帧（CRC8/CRC16）与消息名表 |
| `include/parser.h` | 115 | 解帧 FSM 状态、统计结构、回调类型与 Parser 上下文声明 |
| `src/parser.c` | 249 | 三态解帧 FSM、迭代式重同步、半帧 100ms 超时、错误计数与批量处理 |
| `include/dispatch.h` | 53 | 表驱动分发接口与运行时上下文绑定声明 |
| `src/dispatch.c` | 225 | 10 类消息处理表、线长校验、unpack 后更新注册表/历史/统计/告警/日志 |
| `include/mem_pool.h` | 69 | 定长块内存池结构体与 O(1) 分配/释放接口（512B × 64 块） |
| `src/mem_pool.c` | 102 | 空闲链表式内存池实现，含地址/对齐校验与非法释放防护 |
| `include/device_registry.h` | 106 | 64 桶哈希表、设备条目结构、增删查改/遍历接口（删除/再散列为 TODO） |
| `src/device_registry.c` | 161 | FNV-1a 哈希 + 链地址法插入/更新/查找/遍历；静态节点池；删除/再散列 TODO 骨架 |
| `include/telemetry_history.h` | 77 | 4096 条定长环形历史结构与 push/get/区间查询接口（区间查询为 TODO） |
| `src/telemetry_history.c` | 69 | 覆盖写环形历史与逻辑下标读取；二分区间查询 TODO 骨架 |
| `include/stats.h` | 132 | 256 样本滑动窗口结构（含单调队列/双堆字段）与统计接口 |
| `src/stats.c` | 154 | 窗口写入与 sum/sum_sq 增量维护、均值/方差；min/max/中位数/p95 TODO 骨架 |
| `include/alarm_engine.h` | 132 | 告警等级、规则链表、512 条记录环与评估/输出接口（核心评估为 TODO） |
| `src/alarm_engine.c` | 109 | 规则静态节点池 + 头插；迟滞/持续时间/排序输出 TODO 骨架 |
| `include/command_queue.h` | 89 | 指令节点、FIFO + 32 容量优先级堆结构与出入队接口 |
| `src/command_queue.c` | 136 | 内存池节点 FIFO 入队/出队/计数；优先级堆入堆/出堆 TODO 骨架 |
| `include/log_store.h` | 132 | 日志头/72B 记录/索引结构与打开、追加、索引、查询、CSV 接口 |
| `src/log_store.c` | 181 | 日志创建/打开校验/追加/回写头/关闭；索引/二分查询/CSV TODO 骨架 |
| `include/sim_source.h` | 49 | 回放文件数据源结构与打开/读块/关闭接口 |
| `src/sim_source.c` | 58 | 回放文件按块读取与字节/批次计数，支持关闭释放 |
| `include/hal_host.h` | 60 | 主机 HAL 接口：初始化/发送/tick/临界区/发送统计 |
| `src/hal_host.c` | 88 | `CLOCK_MONOTONIC` 毫秒时基、发送统计、空临界区（单线程适配） |
| `include/app.h` | 99 | 应用上下文 AppCtx（按契约字段）与初始化/运行/统计/关闭接口 |
| `src/app.c` | 513 | 组合根：模块初始化、告警规则与演示指令装配、回放/内置模拟源、统计打印 |
| `src/main.c` | 306 | 命令行子命令 replay/generate/stats/export/selftest/help 与返回码 |
| `tests/test_main.c` | 1482 | 轻量断言框架 + 28 个已实现用例（PASS）+ 10 个 TODO 占位用例（SKIP） |
| `tools/gen_replay.py` | 196 | 固定种子生成 1000 正常帧 + 坏 CRC + 半包 + 超长 + 噪声的回放数据 |

## 3. 汇总

- 头文件：16 个，合计 1819 行；
- 模块实现（不含 main.c）：16 个，合计 2763 行；`src/main.c` 306 行；
- 单元测试：1482 行（8231 项断言）；
- 工具脚本：196 行；Makefile 73 行；README 207 行；
- **代码骨架总计 6846 行**（含 README；若只计 C/H 源文件与 Makefile/脚本为 6639 行）。

> 行数会随“待实现清单”完成而增加（TODO 实现后预计 +300~500 行）。
