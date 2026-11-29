// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_CLOCK_H_
#define _HTD_DRV_CLOCK_H_

#include "htd_drv_common.h"
#include "htd_drv_dma.h"

#ifdef __cplusplus
extern "C" {
#endif


// @brief 使能dma时钟
void drv_clock_dma_enable(uint32_t instance, bool is_enable);
// @brief 使能串口时钟
void drv_clock_uart_enable(uint32_t instance, bool is_enable);
// @brief 使能 SPI 时钟
void drv_clock_spi_enable(uint32_t instance, bool is_enable);
// @brief 使能 i2c 时钟
void drv_clock_i2c_enable(uint32_t instance, bool is_enable);



#ifdef __cplusplus
}
#endif
#endif /*_HTD_DRV_CLOCK_H_*/

