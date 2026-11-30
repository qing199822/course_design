cmake_minimum_required(VERSION 3.8)
project(safety_monitor_gateway C CXX)

if(NOT CMAKE_C_STANDARD)
  set(CMAKE_C_STANDARD 11)
endif()
if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS core/src/*.c)
add_library(safety_monitor_core STATIC ${CORE_SOURCES})
target_include_directories(safety_monitor_core PUBLIC core/include)
target_link_libraries(safety_monitor_core m)

add_executable(safety_monitor_node src/safety_monitor_node.cpp)
target_include_directories(safety_monitor_node PRIVATE core/include)
target_link_libraries(safety_monitor_node safety_monitor_core)
ament_target_dependencies(safety_monitor_node rclcpp std_msgs)

install(TARGETS safety_monitor_node DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})
install(PROGRAMS scripts/run_replay.sh DESTINATION lib/${PROJECT_NAME})

ament_package()
