/**
 * @file    dispatch.h
 * @brief   数据管理层 —— 表驱动消息分发（MsgID → 解析/入库处理函数）
 *
 * 设计思想：把“消息 ID → 线格式长度 → 处理函数”做成 static const 表，
 * 新增消息类型只需在表中增加一行，避免长 switch-case，符合开闭原则。
 *
 * 分发成功后依次完成：
 *   ① 更新设备注册表（最近值/最近时间/累计帧数）
 *   ② 追加遥测历史（时间戳/消息类型/数值）
 *   ③ 推送滑动窗口统计
 *   ④ 评估告警规则
 *   ⑤ 追加二进制日志
 *
 * @note dispatch 只消费 parser 回调交付的完整帧，不直接读环形缓冲，
 *       保持“数据管理层不反向依赖链路层”的分层约束。
 */
#ifndef DISPATCH_H
#define DISPATCH_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief 应用上下文（定义见 app.h）
 *
 * 这里只前置声明，避免 dispatch.h 与 app.h 循环包含。
 */
typedef struct AppCtx AppCtx;

/**
 * @brief 分发一帧已通过 CRC 校验的完整帧
 * @param app     应用上下文（不可为 NULL，可通过 dispatch_register_hooks 预绑定）
 * @param msg_id  消息 ID
 * @param flags   帧标志（预留，当前忽略）
 * @param payload 载荷数据（不可为 NULL，除非长度为 0）
 * @param len     载荷长度（必须等于该消息类型的线格式长度）
 * @return true 已成功解析并写入数据管理模块；false 参数非法、未知消息或长度不符
 */
bool dispatch_frame(AppCtx *app, uint16_t msg_id, uint16_t flags,
                    const uint8_t *payload, uint16_t len);

/**
 * @brief 绑定分发器运行时上下文（由 app_init 调用）
 *
 * AppCtx 已聚合 registry/history/stats/alarm/log 等模块指针，
 * 绑定后 dispatch_frame(app=NULL, ...) 也可工作，便于单元测试注入替身上下文。
 *
 * @param app 应用上下文（可为 NULL，表示解绑）
 */
void dispatch_register_hooks(AppCtx *app);

#endif /* DISPATCH_H */
