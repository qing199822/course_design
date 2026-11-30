/**
 * @file    sim_source.c
 * @brief   链路层实现 —— 回放文件数据源
 *
 * 按块读取 tools/gen_replay.py 生成的 replay.bin，并累计读取字节数/批次，
 * 供 app_run_replay() 灌入环形缓冲区。数据源与解帧器解耦，便于替换为
 * 真实串口或网络字节流（NFR3）。
 */
#include "sim_source.h"

#include <string.h>

bool sim_open(SimSource *s, const char *path)
{
    if (s == NULL) {
        return false;
    }

    (void)memset(s, 0, sizeof(*s));
    if (path == NULL || path[0] == '\0') {
        return false;
    }

    s->fp = (FILE *)fopen(path, "rb");
    if (s->fp == NULL) {
        return false;
    }
    return true;
}

uint16_t sim_read(SimSource *s, uint8_t *buf, uint16_t max)
{
    size_t got;

    if (s == NULL || s->fp == NULL || buf == NULL || max == 0U) {
        return 0U;
    }

    got = fread(buf, 1U, (size_t)max, s->fp);
    if (got == 0U) {
        return 0U;
    }

    s->bytes_read += (uint32_t)got;
    s->frames++;
    return (uint16_t)got;
}

void sim_close(SimSource *s)
{
    if (s == NULL) {
        return;
    }
    if (s->fp != NULL) {
        (void)fclose(s->fp);
        s->fp = NULL;
    }
}
