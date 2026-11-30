/**
 * @file    common.c
 * @brief   基础设施层实现 —— 小端序读写与日志输出
 *
 * @note float 与 uint32_t 之间的转换统一使用 memcpy，保证在
 *       -O2 严格别名（strict aliasing）优化下行为确定，不依赖
 *       编译器扩展或联合体（union）读写未激活成员的未定义行为。
 */
#include "common.h"

#include <stdarg.h>
#include <string.h>

uint16_t rd_u16_le(const uint8_t *p)
{
    if (p == NULL) {
        return 0U;
    }
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t rd_u32_le(const uint8_t *p)
{
    if (p == NULL) {
        return 0U;
    }
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

float rd_f32_le(const uint8_t *p)
{
    uint32_t bits;
    float value = 0.0f;

    if (p == NULL) {
        return 0.0f;
    }
    bits = rd_u32_le(p);
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void wr_u16_le(uint8_t *p, uint16_t v)
{
    if (p == NULL) {
        return;
    }
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

void wr_u32_le(uint8_t *p, uint32_t v)
{
    if (p == NULL) {
        return;
    }
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

void wr_f32_le(uint8_t *p, float v)
{
    uint32_t bits;

    if (p == NULL) {
        return;
    }
    memcpy(&bits, &v, sizeof(bits));
    wr_u32_le(p, bits);
}

void log_emit(FILE *stream, const char *level, const char *fmt, ...)
{
    va_list ap;

    if (stream == NULL || level == NULL || fmt == NULL) {
        return;
    }

    (void)fprintf(stream, "[%s] ", level);
    va_start(ap, fmt);
    (void)vfprintf(stream, fmt, ap);
    va_end(ap);
    (void)fputc('\n', stream);
    (void)fflush(stream);
}
