## 1、功能需求

程序面向主机侧，输入是下位机上送的 Seasky 字节流（来自回放文件或内置模拟源），输出是终端摘要、二进制日志、CSV 和告警列表。围绕“接得进、解得开、存得住、查得到、看得见”五件事，我把功能需求整理成表 1 中的 12 条。需求编号在后续模块说明和测试用例中直接引用，保证设计与测试对得上。

**表1 功能需求表**

| 编号 | 需求名称 | 说明 |
|---|---|---|
| FR1 | 数据源接入 | 支持回放文件与内置模拟源两种字节流来源，模拟 115200 8N1 串口输出 |
| FR2 | 链路层接收 | 字节写入 1024 字节 SPSC 环形缓冲，统计溢出丢字节数 |
| FR3 | 帧同步与解帧 | 识别完整 Seasky 帧，CRC-8/CRC-16 双重校验，长度上限保护，粘包/半包/噪声重同步，半帧超时复位 |
| FR4 | 消息分发 | 按 MsgID 表驱动分发到解析函数，接入 10 类消息 |
| FR5 | 设备注册表 | 以消息类型或“模块号左移 8 位与设备号组合”的键维护最近值、最近时间和累计帧数 |
| FR6 | 遥测历史 | 环形存储最近 4096 条记录，支持按时间区间检索 |
| FR7 | 滑动窗口统计 | 对指定指标保留最近 256 个样本，给出最值、均值、方差、中位数和 p95 |
| FR8 | 告警引擎 | 按阈值、迟滞、最短持续时间、等级匹配规则，生成告警记录并统计活动告警 |
| FR9 | 指令队列 | 普通指令 FIFO、紧急指令优先级堆，按优先级出队并统计排队延迟 |
| FR10 | 持久化 | 二进制日志追加写（头部+定长记录+索引），按时间二分检索，导出 CSV |
| FR11 | 命令行交互 | 提供 replay、generate、stats、export、selftest、help 六个子命令 |
| FR12 | 可测试性 | 单元测试与回放注入，覆盖正常帧、坏 CRC、粘包、半包、超长、纯噪声、连续 0xA5 |

功能之外还有几条非功能约束贯穿设计：解帧均摊 O(1)/字节，10 万帧回放吞吐目标不低于 20 万帧/秒；任意字节流不越界、不崩溃，错误计数可观测；链路层与协议层不依赖平台，HAL 只有 4 个函数；`-Wall -Wextra` 零警告；回放文件加固定种子保证结果可复现。

## 2、系统总体结构

程序采用五层结构，如图 1 所示。最底下是基础设施层，放小端读写、时间、断言、日志宏、主机 HAL 和定长内存池；往上是链路层，负责字节的进出，包含 SPSC 环形缓冲和回放/模拟数据源；协议层包含协议常量与 pack/unpack、CRC 查表和解帧状态机；数据管理层是本题的主体，包含分发、设备注册表、遥测历史、窗口统计、告警引擎、指令队列和日志存储；最上面是应用层，app 负责组装各模块并驱动主循环，main 负责解析命令行。层间只依赖头文件接口，数据管理层不直接读环形缓冲，只接收 parser 回调交上来的帧。

![图1 系统分层架构图](fig1_arch.png)

图 2 画出了模块间的调用关系。实线箭头表示调用或依赖，虚线箭头表示测试代码直接调用各模块接口。依赖方向严格自上而下：main 调 app，app 调 dispatch、command_queue、log_store、stats 和 alarm_engine，这些模块再调 device_registry 和 telemetry_history，往下是 parser、protocol、crc、ringbuf，最后落到 hal_host、mem_pool 和 common。测试节点与主干之间是虚线，因为 tests 只通过公开接口构造输入，不参与运行时的调用链。

![图2 模块组成与调用关系图](fig2_module_deps.png)

这样分层的直接收益是替换成本低。想要接真实串口，只需在 hal_host 里实现打开和读取，把 sim_source 换成串口读取，parser 以上一行代码都不用改；想要新增一类遥测指标，只需在 dispatch 的表里加一行处理函数、在 stats 里加一个窗口，其他模块不受影响。画图时我特意把“复用本地项目”的范围标成虚线框，只覆盖协议层和链路层，数据管理层全部是新写的，答辩时一眼就能说清哪些是复用、哪些是自己的工作。

## 3、程序组成与主流程

遥测数据流如图 3 所示。字节从下位机（回放文件或模拟源）进入环形缓冲，parser 从缓冲取字节推进状态机，依次完成帧头同步、长度与 CRC-8 校验、帧体收集、CRC-16 校验，凑齐一帧后通过 FrameCallback 交给 dispatch。dispatch 按 MsgID 查表并 unpack 成语义结构体，随后并行更新四个数据管理模块：设备注册表记录最近值和累计帧数，遥测历史追加一条记录，窗口统计推送一个样本，告警引擎评估一次规则；同时日志模块把这条记录追加到二进制文件。终端摘要、CSV 导出和告警列表都从这些模块取数。图右侧还有一条错误计数回环：CRC8 错、CRC16 错、超长、溢出和重同步次数都记在 parser 统计里，供 stats 子命令和退出摘要打印。

![图3 遥测数据流图](fig3_dataflow.png)

主程序流程如图 4 所示。main 先解析子命令，再调用 app_init：依次初始化环形缓冲、parser、注册表、历史、统计、告警、指令队列、内存池和日志，打开回放文件，注册告警规则，最后把 parser 的回调指向 dispatch。之后按子命令分两种驱动方式：replay 模式调用 app_run_replay，批量从回放文件读字节灌入环形缓冲，再驱动 parser_process；generate 模式调用 app_run_generate，用固定种子合成指定帧数，走同一条解帧与分发链路。两种模式每一轮都先调用 parser_process 把缓冲里攒下的字节一次解完，再调用 app_tick：app_tick 取当前毫秒时间，推进 1 Hz 的摘要节拍，打印累计帧数、错误计数和活动告警，最后从指令队列弹出待发指令，组帧后写入发送缓冲，并记录从入队到出队的排队延迟。退出条件有两个：回放读到文件尾，或收到中断/quit 命令。退出后 app_shutdown 刷日志、重建索引、打印最终统计，main 返回退出码。

![图4 主程序流程图](fig4_main_flow.png)

解帧器内部是一个三状态有限状态机：IDLE 等帧头、GOT_HEADER 等长度与 CRC-8、GOT_CRC8 等帧体，转移条件和 CRC 校验失败后的重同步路径如图 5 所示。状态划分直接沿用本地项目的实现，具体算法步骤与复杂度在第四章展开。

![图5 帧解析状态机](fig5_parser_fsm.png)

## 4、模块功能说明

各模块的职责、关键函数和调用关系见表 2。表中入口参数和出口参数只列业务相关的部分，上下文指针、缓冲区长度这类通用参数省略；“调用者”一列说明谁在什么时机调用该函数，便于顺着调用链读源码。

**表2 模块功能说明表**

| 模块 | 文件 | 关键函数 | 入口参数 | 出口参数 | 调用者 |
|---|---|---|---|---|---|
| 公共基础 | common.c | rd_u16_le、wr_u32_le、LOG_INFO | 缓冲区指针、值 | 读出的值/写入字节数 | 所有模块 |
| 硬件抽象 | hal_host.c | hal_init、hal_send、hal_get_tick_ms、hal_enter_critical | 字节指针、长度 | 是否成功、毫秒 tick | app、parser、ringbuf |
| 内存池 | mem_pool.c | pool_init、pool_alloc、pool_free | 静态区域、块大小、块数 | 块指针/是否成功 | app、command_queue |
| 环形缓冲 | ringbuf.c | ring_buf_put、ring_buf_get、ring_buf_get_batch | 字节、输出缓冲、最大长度 | 是否成功、实际字节数 | sim_source、parser |
| 数据源 | sim_source.c | sim_open、sim_read | 文件路径、输出缓冲 | 读取字节数 | app、main |
| 校验 | crc.c | crc_8、crc_16、update_crc_16 | 数据指针、长度、当前 CRC | CRC 值 | parser、protocol |
| 协议 | protocol.c | seasky_build_frame、seasky_unpack_xxx、msg_id_name | 输出缓冲、MsgID、载荷 | 帧长/是否成功/名字 | dispatch、command_queue、parser |
| 解帧 | parser.c | parser_init、parser_process、parser_feed_byte | 环形缓冲、当前时间、字节 | 本次交付帧数/是否成功 | app、tests |
| 分发 | dispatch.c | dispatch_frame、dispatch_register_hooks | AppCtx、MsgID、flags、载荷 | 是否处理成功 | parser 回调 |
| 设备注册表 | device_registry.c | reg_update、reg_find、reg_foreach | 哈希表、键、值、时间 | 是否成功、条目指针 | dispatch、main |
| 遥测历史 | telemetry_history.c | hist_push、hist_get_at、hist_range_by_time | 记录、索引、时间区间 | 是否成功、记录条数 | dispatch、main |
| 窗口统计 | stats.c | stats_push、stats_min、stats_max、stats_median | 窗口、样本、概率 | 统计值/是否成功 | dispatch、main |
| 告警引擎 | alarm_engine.c | alarm_add_rule、alarm_feed、alarm_drain | 规则、键、值、时间 | 是否成功、告警条数 | dispatch、main |
| 指令队列 | command_queue.c | cmd_push、cmd_pop、cmd_pending | 节点、出队节点 | 是否成功、待出队数 | app、main |
| 日志存储 | log_store.c | log_open、log_append、log_query_range、log_export_csv | 路径、记录、时间区间 | 是否成功、记录条数 | app、main |
| 应用组装 | app.c、main.c | app_init、app_run_replay、app_run_generate、app_tick、app_print_stats、app_shutdown、main | 路径、帧数、种子、AppCtx | 是否成功、灌入字节数、退出码 | 操作系统入口 |

## 5、调试与测试

测试分三层。最底层是单元测试，tests/test_main.c 里用一组 ASSERT 宏对每个模块单独构造输入，覆盖 CRC 标准向量、环形缓冲空/满/回绕/溢出计数、10 类消息的 pack→unpack 往返、内存池分配释放与耗尽、注册表插入更新查找、历史覆盖写与区间查询、统计已知序列的各指标、告警迟滞与持续时间、指令优先级出队、日志追加与查询。往上一层是解帧场景测试，利用 parser_feed_byte 精确控制字节到达节奏，构造正常帧、三帧粘包、两段半包、CRC8 错、CRC16 错、超长长度、纯噪声、连续 0xA5 和半帧超时九种输入。最上层是集成与性能测试，用 tools/gen_replay.py 以固定种子生成 10 万帧混合流量，统计解析帧数、各类错误数和吞吐，检查统计结果与注入比例是否对得上。

失败注入的方法是在生成回放数据时故意改坏字段：改长度字节触发超长，改 CRC 字段触发校验失败，删掉半帧制造半包，插入随机字节制造噪声，把几十个 0xA5 排在一起制造重同步压力。每类输入单独跑一遍，观察错误计数是否只落在预期的那一项上，避免“一类错误污染多个计数”的假象。测试用例设计见表 3。

[[PAGEBREAK]]
**表3 调试与测试用例设计表**

| 用例类别 | 构造方法 | 覆盖需求 | 观察点 |
|---|---|---|---|
| CRC 向量 | 输入固定字节序列与标准字符串 | FR3 | 校验值等于查表实现的期望值 |
| 解帧场景 | parser_feed_byte 逐字节注入 | FR3 | 交付帧数、5 类错误计数 |
| 内存与容器 | 单元测试直接调接口 | FR5–FR9 | 插入/查找/覆盖/出队结果 |
| 统计 | 已知序列手工计算对照 | FR7 | 最值、均值、方差、中位数、p95 |
| 告警 | 构造持续越界与抖动输入 | FR8 | 迟滞不重复触发、持续时间生效 |
| 集成回放 | 10 万帧混合流量 | FR1–FR10 | 帧数、错误数、吞吐、CSV 行数 |
| 持久化 | 追加后重开文件查询导出 | FR10 | 找回记录、CSV 表头与行数 |

测试环境为 Ubuntu 22.04 x86_64、gcc 11、`-std=c11 -O2 -Wall -Wextra`，执行 `make test` 和 `make demo` 即可复现。本文不预先填写测试数值，`make test` 的 PASS/FAIL 与耗时、`make demo` 的统计摘要、CSV 前几行和日志文件大小统一记录在附录 B 的测试记录表中，与 code/RESULTS.md 的真实输出一一对应。对骨架中尚未启用的实现，测试程序会以 SKIP 标记并跳过断言，清单同样在附录 B 中说明。

## 6、文件组织与编译运行

代码按头文件、实现、测试、工具目录分开，运行时产生的数据文件统一放在 data 目录，避免污染源码树：

```
code/
├── Makefile                 # all / test / demo / clean
├── README.md                # 构建、运行、模块说明、待实现清单
├── include/                 # 各模块头文件
├── src/                     # 各模块实现文件
├── tests/test_main.c        # 轻量断言框架 + 单元测试用例
├── tools/gen_replay.py      # 生成混合回放数据
└── data/                    # replay.bin / telemetry.log / export.csv
```

编译运行只需要三条命令：`make` 生成可执行文件，`make test` 跑单元测试，`make demo` 用生成的回放数据跑一遍完整流程并打印统计。Makefile 里把编译选项、头文件路径和测试目标都写成变量，换编译器只改一行；`make clean` 清理可执行文件与 data 目录下的运行产物，保证每次交付都从干净状态重新构建。命令行子命令的用法是 `./seasky_telemetry replay data/replay.bin`、`generate --frames 10000 --seed 1234`、`stats`、`export data/export.csv`、`selftest` 和 `help`，其中 selftest 等价于内建的测试入口，便于在没有 Makefile 的环境里单独验证。
