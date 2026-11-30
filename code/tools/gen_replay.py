#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
@file    gen_replay.py
@brief   生成 Seasky 协议混合回放数据 data/replay.bin（固定随机种子，可复现）

组成（NFR5 可复现）：
  - 1000 条正常帧：8 类 MCU→上位机消息轮转，字段按确定性规律变化；
  - 10 条坏 CRC-8 帧：帧头 CRC-8 字节被翻转，触发 rx_crc8_err + 重同步；
  - 10 条坏 CRC-16 帧：载荷被翻转，触发 rx_crc16_err + 重同步；
  - 5 组“半包”：一帧只发前 5 字节后紧接下一帧，模拟断帧/粘包恢复；
  - 2 个超长长度域帧（Len=0xA5A5，CRC-8 合法）触发 rx_oversize；
  - 3 段随机噪声（含 0xA5 字节）与 16 字节连续 0xA5 噪声；
  - 文件末尾半帧（触发半帧 100ms 超时复位）。

用法：python3 tools/gen_replay.py [输出路径，默认 data/replay.bin]
"""

import math
import os
import random
import struct
import sys

SEED = 20261119
HEADER = 0xA5
MAX_PAYLOAD = 200

# 与 crc.c 完全一致的算法（位运算参考实现，独立于 MCU 查表版）
def crc8(data: bytes) -> int:
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x31) & 0xFF if (crc & 0x80) else ((crc << 1) & 0xFF)
    return crc


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if (crc & 1) else (crc >> 1)
    return crc


def build_frame(msg_id: int, payload: bytes, flags: int = 0) -> bytes:
    """按 Seasky 帧格式组帧：A5 + Len(2) + CRC8 + MsgID(2) + Flags(2) + Payload + CRC16。"""
    assert len(payload) <= MAX_PAYLOAD
    head = bytes([HEADER, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF])
    frame = head + bytes([crc8(head)])
    frame += struct.pack("<HH", msg_id, flags)
    frame += payload
    frame += struct.pack("<H", crc16(frame))
    return frame


def normal_frame(i: int) -> bytes:
    """生成宿舍/实验室安全监测节点的确定性回放帧。"""
    kind = i % 8
    if kind == 0:  # heartbeat (0x01, 5B)
        payload = struct.pack("<HBBB", i & 0xFFFF, 1, 1, 0)
        return build_frame(0x01, payload)
    if kind == 1:  # environment: temperature/humidity
        temperature = 20.0 + (i % 12)
        if 120 <= i < 150 or 420 <= i < 450:
            temperature = 38.0
        payload = struct.pack("<ff", temperature, 45.0 + (i % 20))
        return build_frame(0x02, payload)
    if kind == 2:  # additional (0x04, 5B)
        payload = struct.pack("<BBBBB", 1, 1, 100 - (i % 100), i % 100, 0)
        return build_frame(0x04, payload)
    if kind == 3:  # air quality: CO2 in ppm
        co2 = 500.0 + (i % 250)
        if 600 <= i < 640:
            co2 = 1500.0
        payload = struct.pack(
            "<6f",
            co2,
            0.0,
            0.0,
            0.0,
            0.0,
            9.8,
        )
        return build_frame(0x06, payload)
    if kind == 4:  # smoke density
        smoke = 0.05 + (i % 20) / 1000.0
        if 760 <= i < 800:
            smoke = 0.85
        payload = struct.pack("<f", smoke)
        return build_frame(0x07, payload)
    if kind == 5:  # door status: 0=closed, 1=open
        payload = struct.pack("<HB", 1 if 500 <= i < 560 else 0, 0)
        return build_frame(0x08, payload)
    if kind == 6:  # power meter: current in A
        current = 1.0 + (i % 30) / 10.0
        if 500 <= i < 560:
            current = 9.5
        payload = struct.pack(
            "<3f", current, 0.0, 0.0
        )
        return build_frame(0x10, payload)
    # sentry_state (0x20, 20B)
    payload = struct.pack(
        "<5f", 100 - (i % 80), 200 + (i % 100), 1.0, i % 500, 0.0
    )
    return build_frame(0x20, payload)


def corrupt_crc8(frame: bytes) -> bytes:
    """翻转帧头 CRC-8 字节（下标 3）→ 触发 rx_crc8_err。"""
    buf = bytearray(frame)
    buf[3] ^= 0xFF
    return bytes(buf)


def corrupt_crc16(frame: bytes) -> bytes:
    """翻转帧尾 CRC-16 高字节 → 触发 rx_crc16_err。"""
    buf = bytearray(frame)
    buf[-1] ^= 0xFF
    return bytes(buf)


def oversize_frame() -> bytes:
    """长度域为 0xA5A5（>200）但 CRC-8 合法的伪帧 → 触发 rx_oversize。"""
    head = bytes([HEADER, 0xA5, 0xA5])
    return head + bytes([crc8(head)])


def main() -> int:
    out_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join("data", "replay.bin")
    out_dir = os.path.dirname(out_path)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    rng = random.Random(SEED)
    chunks = []
    normal_count = 0

    def emit_normals(n: int) -> None:
        nonlocal normal_count
        for _ in range(n):
            chunks.append(normal_frame(normal_count))
            normal_count += 1

    emit_normals(740)

    # 噪声段（含 0xA5 字节）+ 粘包 3 帧
    chunks.append(bytes(rng.randrange(256) for _ in range(40)))
    emit_normals(3)

    # 坏 CRC-8 帧与正常帧交错
    for k in range(10):
        chunks.append(corrupt_crc8(normal_frame(1000 + k)))
        emit_normals(5)

    emit_normals(100)

    # 坏 CRC-16 帧与正常帧交错
    for k in range(10):
        chunks.append(corrupt_crc16(normal_frame(2000 + k)))
        emit_normals(5)

    emit_normals(50)

    # 半包：一帧只发前 5 字节，紧接下一帧（解析器需 CRC-16 失败后重同步恢复）
    for k in range(5):
        half = normal_frame(3000 + k)[:5]
        chunks.append(half)
        emit_normals(1)

    # 超长长度域伪帧
    for _ in range(2):
        chunks.append(oversize_frame())
        emit_normals(1)

    # 纯噪声段 + 连续 0xA5 噪声
    chunks.append(bytes(rng.randrange(256) for _ in range(60)))
    chunks.append(bytes([0xA5]) * 16)

    # 补足 1000 条正常帧
    remaining = 1000 - normal_count
    if remaining > 0:
        emit_normals(remaining)

    # 文件末尾半帧（EOF 后 parser_process 用 +101ms 触发超时复位）
    chunks.append(normal_frame(9999)[:6])

    data = b"".join(chunks)
    with open(out_path, "wb") as fp:
        fp.write(data)

    print("gen_replay.py: 固定种子 %d" % SEED)
    print("  正常帧      : %d" % normal_count)
    print("  坏 CRC-8    : 10")
    print("  坏 CRC-16   : 10")
    print("  半包        : 5 组 + 文件末尾半帧")
    print("  超长伪帧    : 2")
    print("  噪声段      : 3 段（随机 40/60 字节 + 连续 0xA5 × 16）")
    print("  总字节数    : %d" % len(data))
    print("  输出文件    : %s" % out_path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
