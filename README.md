# 宿舍与实验室多传感器安全监测系统

本项目用于课程设计参考，解决宿舍/实验室中电器过热、持续高负载、烟雾、空气质量恶化、门磁异常和传感器离线的监测与追溯问题。

## 项目内容

- `code/`：独立运行的 C11 核心程序，包含串口帧解析、CRC、环形缓冲、滑动统计、告警、日志和回放。
- `ros2_ws/`：ROS 2 `ament_cmake` 部署包，提供 `safety_monitor_gateway` 节点。
- `宿舍实验室安全监测课程设计参考.md/.docx`：设计文档参考。
- `content/`、`figures/`、`deliverables/`：课程设计正文、图示和交付材料。

## C11 版本验证

```bash
cd code
python3 tools/gen_replay.py data/replay.bin
make clean && make test
make demo
```

已验证 29 组测试、8501 项断言全部通过。

## ROS 2 部署

```bash
source /opt/ros/$ROS_DISTRO/setup.bash
cd ros2_ws
rosdep install --from-paths src --ignore-src -r -y
colcon build --symlink-install --packages-select safety_monitor_gateway
source install/setup.bash
ros2 launch safety_monitor_gateway safety_monitor.launch.py
```

查看摘要话题：

```bash
ros2 topic echo /safety_monitor/summary
```

指定回放文件和日志位置：

```bash
ros2 launch safety_monitor_gateway safety_monitor.launch.py \
  replay_path:=/absolute/path/replay.bin \
  log_path:=/tmp/safety_monitor.log
```

真实串口部署时，保留 ROS 节点和算法层，将回放数据源替换为 USB-UART/RS485 HAL。当前 ROS 包用于可复现的离线演示和课程验收。

## 说明

本仓库包含 AI 辅助生成的参考实现。提交课程作业前，请根据自己的理解、运行记录和答辩要求改写文档并确认能够解释代码。
