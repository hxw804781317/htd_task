// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.clock"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_device.h"


// @brief 使能dma时钟
void drv_clock_dma_enable(uint32_t intance, bool is_enable)
{
#if defined(DMA0)
    if (intance == DMA0) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_DMA0);
        } else {
            rcu_periph_clock_disable(RCU_DMA0);
        }
        return;
    }
#endif
#if defined(DMA1)
    if (intance == DMA1) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_DMA1);
        } else {
            rcu_periph_clock_disable(RCU_DMA1);
        }
        return;
    }
#endif
}

// @brief 使能串口时钟
void drv_clock_uart_enable(uint32_t instance, bool is_enable)
{
#if defined(USART0)
    if (instance == USART0) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_USART0);
        } else {
            rcu_periph_clock_disable(RCU_USART0);
        }
        return;
    }
#endif
#if defined(USART1)
    if (instance == USART1) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_USART1);
        } else {
            rcu_periph_clock_disable(RCU_USART1);
        }
        return;
    }
#endif
#if defined(USART2)
    if (instance == USART2) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_USART2);
        } else {
            rcu_periph_clock_disable(RCU_USART2);
        }
        return;
    }
#endif
#if defined(UART3)
    if (instance == UART3) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_UART3);
        } else {
            rcu_periph_clock_disable(RCU_UART3);
        }
        return;
    }
#endif
#if defined(UART4)
    if (instance == UART4) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_UART4);
        } else {
            rcu_periph_clock_disable(RCU_UART4);
        }
        return;
    }
#endif
}

// @brief 使能 SPI 时钟
void drv_clock_spi_enable(uint32_t instance, bool is_enable)
{
#if defined(SPI0)
    if (instance == SPI0) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_SPI0);
        } else {
            rcu_periph_clock_disable(RCU_SPI0);
        }
        return;
    }
#endif
#if defined(SPI1)
    if (instance == SPI1) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_SPI1);
        } else {
            rcu_periph_clock_disable(RCU_SPI1);
        }
        return;
    }
#endif
#if defined(SPI2)
    if (instance == SPI2) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_SPI2);
        } else {
            rcu_periph_clock_disable(RCU_SPI2);
        }
        return;
    }
#endif
}

// @brief 使能 i2c 时钟
void drv_clock_i2c_enable(uint32_t instance, bool is_enable)
{
#if defined(I2C0)
    if (instance == I2C0) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_I2C0);
        } else {
            rcu_periph_clock_disable(RCU_I2C0);
        }
        return;
    }
#endif
#if defined(I2C1)
    if (instance == I2C1) {
        if (is_enable) {
            rcu_periph_clock_enable(RCU_I2C1);
        } else {
            rcu_periph_clock_disable(RCU_I2C1);
        }
        return;
    }
#endif
}


