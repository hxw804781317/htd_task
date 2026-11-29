// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.rng"
#include "htd_drv_common.h"
#include "htd_device.h"


#if defined(BSP_USING_RNG) && defined(TRNG)
//////////////////////////////////////////////////////////////////////
// @brief 获取随机值
uint32_t gd32_rng_data_get(void)
{
    uint32_t timeout = 0;
    do {
        if (SET == trng_flag_get(TRNG_FLAG_DRDY)) {
            return trng_get_true_random_data();
        }
        timeout++;
    } while (timeout < 0xffff);

    FlagStatus trng_flag = RESET;
    trng_flag = trng_flag_get(TRNG_FLAG_CECS);
    print_debug("Clock error current status: %d", trng_flag);
    trng_flag = trng_flag_get(TRNG_FLAG_SECS);
    print_debug("Seed error current status: %d, 0x%08x", trng_flag, trng_get_true_random_data());
    return 0;
}


// @brief 获取随机种子，返回0
// @return 返回0说明没有获取到对应的随机值
uint32_t htd_dev_rng_data_get(void)
{
    static uint8_t is_busy = 0;
    if (is_busy) {
        return 0;
    }
    is_busy = 0xa5;
    
    // 使能时钟
    rcu_periph_clock_enable(RCU_TRNG);
    // 复位随机值生成器
    trng_deinit();
    // 使能
    trng_enable();

    uint32_t random_number;
    for (uint32_t i=0; i<3; ++i) {
        random_number = gd32_rng_data_get();
        if (random_number) {
            break;
        }
    }
    
    trng_disable();
    rcu_periph_clock_disable(RCU_TRNG);
    is_busy = 0;
    print_debug("rng seed: 0x%08x", random_number);
    return random_number;
}

#endif /*defined(BSP_USING_RNG)*/

