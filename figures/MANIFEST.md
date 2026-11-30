# figures/MANIFEST — 《高级语言课程设计文档》插图清单

> 生成方式：Graphviz `dot`（dpi=200，白底）；源文件见 `figures/src/*.dot`，可复现：
> `cd course_design && dot -Tpng -Gdpi=200 figures/src/figN_xxx.dot -o figures/figN_xxx.png`
> 字体：中文 `Noto Sans CJK SC`，西文 `DejaVu Sans`；图内模块名/常量均取自 `spec/设计规格说明.md` §4–§6。

| 文件名 | 文档图号 + 标题 | 建议 docx 宽度 (cm) | 内容说明 |
|---|---|---|---|
| `fig1_arch.png` | 图1 系统分层架构图 | 14.0 | 自下而上 5 层（基础设施层/链路层/协议层/数据管理层/应用层），层内列模块；向下箭头为调用方向；右侧虚线框标注复用本地项目（协议栈 / CRC-8、CRC-16 查表 / SPSC 环形缓冲）。1450×1655 px |
| `fig2_module_deps.png` | 图2 模块组成与调用关系图 | 14.0 | 15 个模块 + tests 的依赖图，左→右 5 列：main→app→数据管理/解帧/HAL→注册表·历史·protocol·crc·ringbuf·mem_pool→common；虚线为帧回调与 tests 直接调用；含 unpack 依赖。1248×1117 px |
| `fig3_dataflow.png` | 图3 遥测数据流图 | 14.0 | 从左到右：下位机字节流（回放/模拟源，115200 8N1）→ ringbuf(RING_BUF_SIZE=1024) → parser 解帧 FSM → dispatch 按 MsgID 分发 → ①注册表 ②历史 ③窗口统计 ④告警 ⑤写日志（→telemetry.log）→ 终端摘要 / CSV 导出 / 告警输出；parser 下方虚线旁注错误计数回环。1255×586 px |
| `fig4_main_flow.png` | 图4 主程序流程图 | 14.0 | 自上而下：开始→解析子命令→app_init→“数据来源？”→replay 批量灌入 / generate 节拍生成→parser_process→app_tick→“回放结束？或 ctrl-c？”（否→继续下一轮；是→app_shutdown→结束）；右侧虚线旁注初始化失败处理与退出条件。1256×1691 px |
| `fig5_parser_fsm.png` | 图5 帧解析状态机 | 14.0 | 三状态 IDLE / GOT_HEADER / GOT_CRC8；转移条件：收到 0xA5、累计 4B 且 CRC-8 通过（Len≤200）、帧体到齐且 CRC-16 通过投递帧、CRC 错→重同步、非 0xA5 丢弃自环、SEASKY_RX_TIMEOUT_MS=100ms 超时复位。1316×488 px |
| `fig6_ringbuf.png` | 图6 环形缓冲区读写示意 | 14.0 | 环形数组 8 格示意 head/tail：(a) 空 head==tail、(b) 满(留一空槽) (head+1)&1023==tail、(c) 回绕；图例与位掩码取模公式 idx=i&(RING_BUF_SIZE−1)=i&1023，RING_BUF_SIZE=1024。1299×1113 px |
| `fig7_median_heap.png` | 图7 滑动窗口中位数双堆结构 | 14.5 | 左大顶堆(≤中位数)/右小顶堆(≥中位数)，示例窗口 {3,5,7,9\|12,15,20,24}→中位数 10.5；取中位数规则、平衡规则 \|size(L)−size(R)\|≤1、STATS_WINDOW=256、窗口滑动惰性删除说明。1588×963 px |
| `fig8_log_format.png` | 图8 日志文件与索引格式 | 14.0 | 文件布局：LogHeader(12B，magic 0x534B544C/version/record_size/record_count) + LogRecord×N(72B，ts_ms/msg_id/payload_len/payload[64]) + 索引区(8B/项，offset/ts_ms)；标注字节偏移 0/4/6/8/12/84/12+k×72、小端序与每 64 条刷新索引。1556×1416 px |

## 备注

- 全部 PNG 为 200 dpi、白底、宽度（fig1 1450、fig2 1248、fig3 1255、fig4 1256、fig5 1316、fig6 1299、fig7 1588、fig8 1556 px）；按 A4 正文宽 14.1cm 排版时图2/图3 有效最小字号约 8.0pt（自然宽 15.9cm，缩放约 0.89）。
- 渲染后已用 `read_image` 逐张自检两轮：中文无方框乱码、无文字裁剪/重叠、箭头方向正确。
- 建议正文按表中宽度插入；图注置于图下（图1～图8），与 `content/03_functions_structure.md`、`content/04_data_structures_algorithms.md` 的引用编号一致。
