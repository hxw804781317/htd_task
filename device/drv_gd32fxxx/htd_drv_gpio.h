// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DRV_GPIO_H_
#define _HTD_DRV_GPIO_H_

#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "app_board.h"
#include "htd_dev_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif


#ifndef EXTI5_IRQn
    #define EXTI5_IRQn                      EXTI5_9_IRQn
#endif
#ifndef EXTI6_IRQn
    #define EXTI6_IRQn                      EXTI5_9_IRQn
#endif
#ifndef EXTI7_IRQn
    #define EXTI7_IRQn                      EXTI5_9_IRQn
#endif
#ifndef EXTI8_IRQn
    #define EXTI8_IRQn                      EXTI5_9_IRQn
#endif
#ifndef EXTI9_IRQn
    #define EXTI9_IRQn                      EXTI5_9_IRQn
#endif
#ifndef EXTI10_IRQn
    #define EXTI10_IRQn                     EXTI10_15_IRQn
#endif
#ifndef EXTI11_IRQn
    #define EXTI11_IRQn                     EXTI10_15_IRQn
#endif
#ifndef EXTI12_IRQn
    #define EXTI12_IRQn                     EXTI10_15_IRQn
#endif
#ifndef EXTI13_IRQn
    #define EXTI13_IRQn                     EXTI10_15_IRQn
#endif
#ifndef EXTI14_IRQn
    #define EXTI14_IRQn                     EXTI10_15_IRQn
#endif
#ifndef EXTI15_IRQn
    #define EXTI15_IRQn                     EXTI10_15_IRQn
#endif



// @brief 引脚复用为 uart0
int32_t drv_pin_af_uart0(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart1
int32_t drv_pin_af_uart1(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart2
int32_t drv_pin_af_uart2(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart3
int32_t drv_pin_af_uart3(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart4
int32_t drv_pin_af_uart4(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart5
int32_t drv_pin_af_uart5(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart6
int32_t drv_pin_af_uart6(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart7
int32_t drv_pin_af_uart7(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart8
int32_t drv_pin_af_uart8(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart9
int32_t drv_pin_af_uart9(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);
// @brief 引脚复用为 uart10
int32_t drv_pin_af_uart10(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts);


// @brief 引脚复用为 SPI0
int32_t drv_pin_af_spi0(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI1
int32_t drv_pin_af_spi1(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI2
int32_t drv_pin_af_spi2(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI3
int32_t drv_pin_af_spi3(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI4
int32_t drv_pin_af_spi4(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI5
int32_t drv_pin_af_spi5(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);
// @brief 引脚复用为 SPI6
int32_t drv_pin_af_spi6(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso);


// @brief 引脚复用为 I2C0
int32_t drv_pin_af_i2c0(pin_num_t pin_scl, pin_num_t pin_sda);
// @brief 引脚复用为 I2C1
int32_t drv_pin_af_i2c1(pin_num_t pin_scl, pin_num_t pin_sda);
// @brief 引脚复用为 I2C2
int32_t drv_pin_af_i2c2(pin_num_t pin_scl, pin_num_t pin_sda);
// @brief 引脚复用为 I2C3
int32_t drv_pin_af_i2c3(pin_num_t pin_scl, pin_num_t pin_sda);


// @brief 引脚复用为 PWM 输出（polarity: 0 先高, 1 先低；GD32 的极性由 PWM 模式决定，引脚层忽略）
int32_t drv_pin_af_pwm(pin_num_t pin_num, uint32_t af_pwm, uint8_t polarity);
// @brief 引脚复用为单脉冲输出
int32_t drv_pin_af_occ(pin_num_t pin_num, uint32_t af_occ, uint8_t polarity);
// @brief 引脚复用为 SDIO（d1..d3 传 PIN_NUM_INVALID 表示单线模式）
int32_t drv_pin_af_sdio(pin_num_t pin_cmd, pin_num_t pin_clk, pin_num_t pin_d0,
                        pin_num_t pin_d1, pin_num_t pin_d2, pin_num_t pin_d3);

#ifdef __cplusplus
extern "C" {
#endif
#endif /*_HTD_DRV_GPIO_H_*/

