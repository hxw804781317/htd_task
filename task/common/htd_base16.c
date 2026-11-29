// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4
#define DEBUG_TAG       "base16"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "htd_task.h"
#include "htd_base16.h"


// @brief base16 编码, 将16进制数据编码成可视字符；每4个bit编一个字节；0x01->"01", 0xab->"ab"
// @return 成功返回编码后的长度，失败返回0
int htd_base16_encode(const uint8_t* p_in, uint32_t in_len, uint8_t* p_out, uint32_t out_size)
{
    const static unsigned char base16_encode_table[] = {
        '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
    };
    int offset = 0;
    uint8_t temp;

    ASSERT(p_in && p_out && in_len > 0);
    ASSERT(out_size >= (in_len * 2));
    
    while (in_len--) {
        temp = *p_in++;
        p_out[offset++] = base16_encode_table[(temp >> 4) & 0x0F];
        p_out[offset++] = base16_encode_table[temp & 0x0F];
    }
    return offset;
}

// @brief 单个字符转半字节, 非法字符返回0xff
static uint8_t base16_nibble_get(uint8_t ch)
{
    if (ch >= '0' && ch <= '9') {
        return (uint8_t)(ch - '0');
    } else if (ch >= 'A' && ch <= 'F') {
        return (uint8_t)(ch - 'A' + 10);
    } else if (ch >= 'a' && ch <= 'f') {
        return (uint8_t)(ch - 'a' + 10);
    }
    return 0xff;
}

// @brief base16 解码；"01ab"->0x01ab
// @return 成功返回编码后的长度，失败返回0
int htd_base16_decode(const uint8_t* p_in, uint32_t in_len, uint8_t* p_out, uint32_t out_size)
{
    uint8_t hi, lo;
    uint32_t i;

    ASSERT(p_in && p_out && in_len > 0);
    ASSERT(out_size >= (in_len / 2));

    in_len >>= 1;
    for (i=0; i<in_len; ++i) {
        hi = base16_nibble_get(*p_in++);
        lo = base16_nibble_get(*p_in++);
        if (hi > 0x0f || lo > 0x0f) {
            print_error("base16 decode failed. invalid char at index %d", i * 2);
            return 0;
        }
        *p_out++ = (uint8_t)((hi << 4) | lo);
    }
    return in_len;
}


