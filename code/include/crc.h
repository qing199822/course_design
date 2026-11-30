/**
 * @file    crc.h
 * @brief   协议层 —— CRC-8（SHT75）与 CRC-16/IBM（Modbus）查表校验
 *
 * 复用来源：本地真实项目 docs/mcu_reference/crc8.c、crc16.c，
 * 已与上位机 serial_def_sdk/uart/ 交叉验证。移植时仅拆分/重命名为本模块接口，
 * 查表内容与初值完全保持与原实现一致，保证与 MCU 固件双向互通。
 *
 * 算法说明：
 *   - CRC-8：多项式 0x31（x^8 + x^5 + x^4 + 1），非反射，初值 0x00；
 *     校验帧头 3 字节（Header + Len 低/高字节），用于快速排除伪帧头。
 *   - CRC-16：多项式 0xA001（CRC-16/IBM，又称 CRC-16-ANSI/Modbus），
 *     反射算法，初值 0xFFFF；校验整帧（不含最后 2 字节 CRC 本身）。
 *
 * 验证向量（-std=c11 下由 tests/test_main.c 断言，均为真实计算值）：
 *   - crc_8({0xA5,0x19,0x00}) == 0x6E；
 *   - crc_16("123456789")     == 0x4B37（初值 0xFFFF，标准 MODBUS 校验值）；
 *   - 用 update_crc_16 从初值 0 起算 "123456789" == 0xBB3D
 *     （即规格 §6.2 引用的标准 CRC-16/IBM 向量，对应初值 0x0000）。
 */
#ifndef CRC_H
#define CRC_H

#include <stdint.h>

/** @brief CRC-8 初值（SHT75 算法） */
#define CRC_START_8 0x00U

/** @brief CRC-16 初值（CRC-16/IBM，与本地实现一致） */
#define CRC_START_16 0xFFFFU

/** @brief CRC-16 生成多项式（反射形式） */
#define CRC_POLY_16 0xA001U

/**
 * @brief 计算 CRC-8（SHT75 查表算法）
 * @param data 待校验数据（NULL 时返回初值）
 * @param len  数据字节数
 * @return 8 位校验值
 */
uint8_t crc_8(const uint8_t *data, uint16_t len);

/**
 * @brief 计算 CRC-16/IBM（Modbus 查表算法）
 * @param data 待校验数据（NULL 时返回初值）
 * @param len  数据字节数
 * @return 16 位校验值
 */
uint16_t crc_16(const uint8_t *data, uint16_t len);

/**
 * @brief 增量计算 CRC-16：对已有 crc 继续追加一个字节
 * @param crc 当前 CRC 值（首字节传 CRC_START_16）
 * @param c   新追加的字节
 * @return 更新后的 CRC 值
 */
uint16_t update_crc_16(uint16_t crc, uint8_t c);

#endif /* CRC_H */
