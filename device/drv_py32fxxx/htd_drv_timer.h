// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_TIMER_H_
#define _HTD_DRV_TIMER_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

const static uint32_t py32_tim_channel_table[] = {LL_TIM_CHANNEL_CH1, LL_TIM_CHANNEL_CH2, LL_TIM_CHANNEL_CH3, LL_TIM_CHANNEL_CH4};

// @brief 获取时钟频率
uint32_t py32_timer_clock_get(TIM_TypeDef *instance);

#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_TIMER_H_*/

