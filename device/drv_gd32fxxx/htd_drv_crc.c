// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.crc"
#include "htd_drv_common.h"
#include "htd_device.h"


#if (defined(BSP_USING_CRC) && defined(CRC))
// @brief 软件模拟 stm32F1/gd32F1 系列的crc32
uint32_t crc32_gd32_hw(uint32_t data)
{
    uint32_t crc = 0xFFFFFFFF; // 初始值
    uint32_t poly = 0x04C11DB7; // 多项式 (MSB first, 不含最高位1)
    // 将32位数据送入计算 (MSB first, 逐位处理)
    for (int bit = 31; bit >= 0; bit--) {
        if (((crc >> 31) & 1) ^ ((data >> bit) & 1)) {
            crc = (crc << 1) ^ poly;
        } else {
            crc = crc << 1;
        }
    }
    return crc;
}

// @brief 开始
int32_t htd_dev_crc32_init(htd_crc32_ctx_t* p_ctx)
{  
    ASSERT(p_ctx);

    // 硬件不支持，返回 ERROR_CODE_BUSY 使用软件进行处理
    if (p_ctx->result != 0xffffffff) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    
    // 判断空闲
    if (crc_free_data_register_read() == 0x55) {
        print_warning("crc is busy.");
        return -ERROR_CODE_BUSY;
    }
    crc_free_data_register_write(0x55);
    
    // 使能时钟
    rcu_periph_clock_enable(RCU_CRC);
    // 重置 CRC
    crc_deinit();
    // 复位CRC计算单元
    crc_data_register_reset();
    return ERROR_CODE_SUCCESS;
}

// @brief 更新
uint32_t drv_crc32_update(const uint8_t* p_data, uint32_t data_len)
{
    uint32_t crcval;
    uint32_t len = data_len >> 2;
    while (len--) {
        crcval = *(uint32_t*)p_data;
        //crcval = __REV(*(uint32_t*)p_data);   // 大小端转换
        crcval = __RBIT(crcval);                  // 反转
        CRC_DATA = crcval;
        p_data += 4;
    }
    crcval = __RBIT(CRC_DATA);                    // 结果反转

    // 剩下部分使用软件实现
    len = data_len & 0x03;
    while (len--) {
        crcval ^= (uint32_t)*p_data++;
        for (uint32_t i=0; i<8; ++i) {
            if (crcval & 0x01) {
                crcval = (crcval >> 1) ^ 0xEDB88320;
            } else {
                crcval >>= 1;
            }
        }
    }
    return ~crcval;
}

// @brief 更新
uint32_t drv_crc32_mpeg2_update(const uint8_t* p_data, uint32_t data_len)
{
    uint32_t crcval;
    uint32_t len = data_len >> 2;
    while (len--) {
        CRC_DATA = __REV(*(uint32_t*)p_data);
        p_data += 4;
    }
    crcval = CRC_DATA;
    
    // 剩下的使用软件计算
    uint32_t i;
    len = data_len & 0x03;
    while (len--) {
        crcval ^= (uint32_t)(*p_data++) << 24;
        for (i=0; i<8; i++) {
            if (crcval & 0x80000000) {
                crcval = (crcval << 1) ^ 0x04C11DB7;
            } else {
                crcval <<= 1;
            }
        }
    }
    return crcval;
}

// @brief 更新
uint32_t htd_dev_crc32_update(htd_crc32_ctx_t* p_ctx, const uint8_t* p_data, uint32_t data_len)
{
    if (p_ctx->crc32_type == HTD_CRC32_GEN) {
        p_ctx->result = drv_crc32_update(p_data, data_len);
    } else {
        p_ctx->result = drv_crc32_mpeg2_update(p_data, data_len);
    }

    // 后续只能采用软件进行计算了
    if (data_len & 0x03) {
        p_ctx->user_hw_flag = 0;
        rcu_periph_clock_disable(RCU_CRC);
        crc_free_data_register_write(0);
    }
    return p_ctx->result;
}

// @brief 结束
int32_t htd_dev_crc32_final(htd_crc32_ctx_t* p_ctx)
{
    rcu_periph_clock_disable(RCU_CRC);
    crc_free_data_register_write(0);
    return 0;
}
#endif /*defined(BSP_USING_CRC) && defined(CRC)*/


