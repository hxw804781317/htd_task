// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.hash"
#include "htd_drv_common.h"
#include "htd_device.h"


#if defined(BSP_USING_HASH) && defined(BSP_SUPPORT_HAU) 
//////////////////////////////////////////////////////////////////////
// @brief 开始
static void gd32_hash_start(uint32_t algo)
{
    // 使能时钟
    rcu_periph_clock_enable(RCU_HAU);
    // 去初始化
    hau_deinit();
    // 初始化配置
    hau_init_parameter_struct init_para;
    init_para.algo = algo;
    init_para.mode = HAU_MODE_HASH;
    init_para.datatype = HAU_SWAPPING_8BIT;
    hau_init(&init_para);
    //hau_last_word_validbits_num_config(0);
}

// @brief 喂数据
static uint32_t gd32_hash_data_feed(uint8_t* p_cache, uint32_t cache_len, const uint8_t* p_data, uint32_t data_len)
{
    uint32_t len;
    if (cache_len) {
        len = 4 - cache_len;
        if (len > data_len) {
            len = data_len;
        }
        memcpy(&p_cache[cache_len], p_data, len);
        p_data += len;
        data_len -= len;
        cache_len += len;
        if (cache_len == 4) {
            hau_data_write(*(uint32_t*)p_cache);
            cache_len = 0;
        }
    }
    if (data_len == 0) {
        return cache_len;
    }
    
    len = data_len >> 2;
    while (len--) {
        hau_data_write(*(uint32_t*)p_data);
        p_data += 4U;
    }

    len = data_len & 0x03;
    if (len) {
        memcpy(p_cache, p_data, len);
        cache_len = len;
    }
    return cache_len;
}

// @brief 获取结果
static uint32_t gd32_hash_out_data_get(uint8_t *output, uint32_t output_len)
{
    ASSERT(output_len && (output_len & 0x03 == 0));
    uint32_t counter = 0U;
    uint32_t busystatus = 0U;
    
    // 开始计算结果
    hau_digest_calculation_enable();
    // 等待计算完成
    do {
        busystatus = hau_flag_get(HAU_FLAG_BUSY);
        if (RESET == busystatus) {
            break;
        }
        counter++;
    } while (counter <= 0x00010000U);
    if (RESET != busystatus) {
        print_error("hash calculate failed.");
        return 0;
    } 

    uint32_t i = 0;
    uint32_t* outputaddr = (uint32_t*)output;
    hau_digest_parameter_struct digest_para;
    hau_digest_read(&digest_para);
    while (output_len) {
        *(outputaddr++) = gcc_rev32(digest_para.out[i++]);
        output_len -= 4;
    }
    return i * 4;
}


//////////////////////////////////////////////////////////////////////
static volatile uintptr_t m_hash_busy_flag = 0;


// @brief 初始化
int32_t htd_dev_sha256_init(htd_sha256_ctx_t *p_ctx)
{
    if (m_hash_busy_flag != 0) {
        return -ERROR_CODE_BUSY;
    }
    m_hash_busy_flag = 0xa54f8899;

    gd32_hash_start(HAU_ALGO_SHA256);
    memset(p_ctx, 0, sizeof(htd_sha256_ctx_t));
    return ERROR_CODE_SUCCESS;
}
// @brief 更新 sha256
void htd_dev_sha256_update(htd_sha256_ctx_t *p_ctx, const uint8_t* p_data, uint32_t data_len)
{
    p_ctx->datalen = gd32_hash_data_feed(p_ctx->data, p_ctx->datalen, p_data, data_len);
}
// @brief 获取 sha256 结果
void htd_dev_sha256_final(htd_sha256_ctx_t *p_ctx, uint8_t output[32])
{
    // 喂剩余的数据
    uint32_t num_last_valid;
    if (p_ctx->datalen) {
        num_last_valid = 8U * (p_ctx->datalen % 4U);
        hau_last_word_validbits_num_config(num_last_valid);
        hau_data_write(*(uint32_t*)p_ctx->data);
        p_ctx->datalen = 0;
    }
    // 获取计算结果
    if (32 != gd32_hash_out_data_get(output, 32)) {
        ASSERT(0);
    }
    // 关闭
    hau_deinit();
    rcu_periph_clock_disable(RCU_HAU);
    m_hash_busy_flag = 0;
}


//////////////////////////////////////////////////////////////////////
// @brief 初始化
int32_t htd_dev_sha1_init(htd_sha1_ctx_t *p_ctx)
{
    if (m_hash_busy_flag != 0) {
        return -ERROR_CODE_BUSY;
    }
    m_hash_busy_flag = 0xa54f88aa;
    
    gd32_hash_start(HAU_ALGO_SHA1);
    memset(p_ctx, 0, sizeof(htd_sha1_ctx_t));
    return ERROR_CODE_SUCCESS;
}
// @brief 更新 sha1 
void htd_dev_sha1_update(htd_sha1_ctx_t *p_ctx, const uint8_t* p_data, uint32_t data_len)
{
    p_ctx->state[0] = gd32_hash_data_feed(p_ctx->buffer, p_ctx->state[0], p_data, data_len);
}
// @brief 获取 sha1 结果
void htd_dev_sha1_final(htd_sha1_ctx_t *p_ctx, uint8_t output[20])
{
    // 喂剩余的数据
    uint32_t num_last_valid;
    if (p_ctx->state[0]) {
        num_last_valid = 8U * (p_ctx->state[0] % 4U);
        hau_last_word_validbits_num_config(num_last_valid);
        hau_data_write(*(uint32_t*)p_ctx->buffer);
        p_ctx->state[0] = 0;
    }
    // 获取计算结果
    if (20 != gd32_hash_out_data_get(output, 20)) {
        ASSERT(0);
    }
    // 关闭
    hau_deinit();
    rcu_periph_clock_disable(RCU_HAU);
    m_hash_busy_flag = 0;
}


//////////////////////////////////////////////////////////////////////
// @brief 初始化
int32_t htd_dev_md5_init(htd_md5_ctx_t *p_ctx)
{
    if (m_hash_busy_flag != 0) {
        return -ERROR_CODE_BUSY;
    }
    m_hash_busy_flag = 0xa54f88bb;
    
    gd32_hash_start(HAU_ALGO_MD5);
    memset(p_ctx, 0, sizeof(htd_md5_ctx_t));
    return ERROR_CODE_SUCCESS;
}
// @brief 更新 md5
void htd_dev_md5_update(htd_md5_ctx_t *p_ctx, const uint8_t* p_data, uint32_t data_len)
{
    p_ctx->state[0] = gd32_hash_data_feed(p_ctx->buffer, p_ctx->state[0], p_data, data_len);
}
// @brief 获取 md5 结果
void htd_dev_md5_final(htd_md5_ctx_t *p_ctx, uint8_t output[16])
{
    // 喂剩余的数据
    uint32_t num_last_valid;
    if (p_ctx->state[0]) {
        num_last_valid = 8U * (p_ctx->state[0] % 4U);
        hau_last_word_validbits_num_config(num_last_valid);
        hau_data_write(*(uint32_t*)p_ctx->buffer);
        p_ctx->state[0] = 0;
    }
    // 获取计算结果
    if (16 != gd32_hash_out_data_get(output, 16)) {
        ASSERT(0);
    }
    // 关闭
    hau_deinit();
    rcu_periph_clock_disable(RCU_HAU);
    m_hash_busy_flag = 0;
}
#endif /*defined(BSP_USING_HASH)*/

