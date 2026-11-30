from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    return LaunchDescription([
        DeclareLaunchArgument('replay_path', default_value=[
            FindPackageShare('safety_monitor_gateway'), '/config/replay.bin']),
        DeclareLaunchArgument('log_path', default_value='/tmp/safety_monitor.log'),
        DeclareLaunchArgument('run_once', default_value='true'),
        Node(
            package='safety_monitor_gateway',
            executable='safety_monitor_node',
            name='safety_monitor_gateway',
            output='screen',
            parameters=[{
                'replay_path': LaunchConfiguration('replay_path'),
                'log_path': LaunchConfiguration('log_path'),
                'run_once': LaunchConfiguration('run_once'),
            }],
        ),
    ])
