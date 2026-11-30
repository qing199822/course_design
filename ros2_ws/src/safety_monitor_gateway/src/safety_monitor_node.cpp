#include <chrono>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>

#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/string.hpp>

extern "C" {
#ifndef _Static_assert
#define _Static_assert static_assert
#endif
#include "app.h"
}

using namespace std::chrono_literals;

class SafetyMonitorNode final : public rclcpp::Node {
public:
  SafetyMonitorNode() : Node("safety_monitor_gateway"), ran_(false) {
    this->declare_parameter<std::string>("replay_path", "");
    this->declare_parameter<std::string>("log_path", "");
    this->declare_parameter<bool>("run_once", true);
    this->declare_parameter<double>("publish_rate_hz", 1.0);

    const auto replay = this->get_parameter("replay_path").as_string();
    const auto log = this->get_parameter("log_path").as_string();
    if (replay.empty()) {
      RCLCPP_ERROR(get_logger(), "replay_path is required; pass a replay.bin file");
      return;
    }
    if (!std::filesystem::exists(replay)) {
      RCLCPP_ERROR(get_logger(), "replay file does not exist: %s", replay.c_str());
      return;
    }
    if (!app_init(&app_, replay.c_str(), log.empty() ? nullptr : log.c_str())) {
      RCLCPP_ERROR(get_logger(), "failed to initialize safety monitor");
      return;
    }
    initialized_ = true;
    pub_ = create_publisher<std_msgs::msg::String>("safety_monitor/summary", 10);
    const auto hz = std::max(0.1, this->get_parameter("publish_rate_hz").as_double());
    const auto period = std::chrono::milliseconds(static_cast<int>(1000.0 / hz));
    timer_ = create_wall_timer(period,
      std::bind(&SafetyMonitorNode::tick, this));
    RCLCPP_INFO(get_logger(), "safety monitor started; replay=%s", replay.c_str());
  }

  ~SafetyMonitorNode() override {
    if (initialized_) app_shutdown(&app_);
  }

private:
  void tick() {
    if (!initialized_) return;
    if (!ran_ || !get_parameter("run_once").as_bool()) {
      const auto bytes = app_run_replay(&app_);
      ran_ = true;
      RCLCPP_INFO(get_logger(), "replayed %u bytes, %u frames, %u alarms",
                  bytes, app_.frames_total, app_.alarm.total_generated);
    }
    std_msgs::msg::String msg;
    std::ostringstream out;
    out << "frames=" << app_.frames_total
        << ";bytes=" << app_.bytes_total
        << ";alarms=" << app_.alarm.total_generated
        << ";active=" << alarm_active(&app_.alarm);
    msg.data = out.str();
    pub_->publish(msg);
    if (get_parameter("run_once").as_bool()) timer_->cancel();
  }

  AppCtx app_{};
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  bool initialized_{false};
  bool ran_;
};

int main(int argc, char **argv) {
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<SafetyMonitorNode>());
  rclcpp::shutdown();
  return 0;
}
