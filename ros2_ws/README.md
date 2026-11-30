# safety_monitor_gateway ROS 2 包

这是宿舍/实验室多传感器安全监测项目的 ROS 2 部署版本。核心算法仍使用 C11 实现，ROS 2 节点负责启动参数和发布摘要。

## 支持环境

- ROS 2 Humble（已在本机 `/opt/ros/humble` 编译验证）
- ROS 2 Jazzy 理论兼容
- Ubuntu 22.04/24.04，CMake、colcon、gcc

## 构建

```bash
source /opt/ros/$ROS_DISTRO/setup.bash
cd ros2_ws
rosdep install --from-paths src --ignore-src -r -y
colcon build --symlink-install --packages-select safety_monitor_gateway
source install/setup.bash
```

## 运行回放

```bash
ros2 launch safety_monitor_gateway safety_monitor.launch.py
```

指定回放文件和日志位置：

```bash
ros2 launch safety_monitor_gateway safety_monitor.launch.py \
  replay_path:=/absolute/path/replay.bin \
  log_path:=/tmp/safety_monitor.log
```

节点发布 `safety_monitor/summary`，消息类型为 `std_msgs/msg/String`，内容类似：

```text
frames=999;bytes=20668;alarms=0;active=1
```

查看话题：

```bash
ros2 topic echo /safety_monitor/summary
```

真实串口接入时，保留 `safety_monitor_core` 和 ROS 节点接口，只需把回放数据源替换成串口 HAL；当前包默认使用可复现的 `config/replay.bin`，便于课程答辩和离线测试。

## GitHub

本目录可以直接作为 GitHub 仓库内容上传。建议不要提交 `build/`、`install/`、`log/` 和运行时日志；这些目录已在 `.gitignore` 中排除。
