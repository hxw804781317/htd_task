// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_DEV_SPIM_H_
#define _HTD_DEV_SPIM_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
// 控制命令
#define HTD_SPIM_CMD_NONE               0
#define HTD_SPIM_CMD_OPEN               1               // 
#define HTD_SPIM_CMD_CLOSE              2               // 
#define HTD_SPIM_CMD_XFER               3               // 
#define HTD_SPIM_CMD_XFER_LINES         4               // 多线宽事务（命令/地址/数据各自线宽）
typedef uint32_t htd_spim_cmd_t;

// 模式
#define SPIM_MODE_0             0               // CPOL=0, CPHA=0
#define SPIM_MODE_1             1               // CPOL=0, CPHA=1
#define SPIM_MODE_2             2               // CPOL=1, CPHA=0
#define SPIM_MODE_3             3               // CPOL=1, CPHA=1
typedef uint8_t spim_mode_t;

#define SPIM_MSG_FLAG_TX        0x01
#define SPIM_MSG_FLAG_RX        0x02
#define SPIM_MSG_FLAG_BLOCK     0x04
typedef uint16_t spim_msg_flag_t;
typedef struct {
    spim_msg_flag_t flags;
    uint16_t len;
    uint8_t *buff;
} spim_msg_t;

// 数据线宽：单线 / 双线 / 四线
#define SPIM_LINE_SINGLE        1
#define SPIM_LINE_DUAL          2
#define SPIM_LINE_QUAD          4

/*
 * 一次多线宽事务：命令、地址、数据三个阶段各自可以走 1/2/4 根线，
 * 用来表达 SPI NAND/NOR 的 1-1-1 / 1-2-2 / 1-4-4 时序。
 * 命令阶段固定 1 线（器件侧约定），地址和数据阶段按器件命令手册填。
 */
typedef struct {
    uint8_t         command;        /*!< 命令码，单线发出 */
    uint8_t         cmd_lines;      /*!< 命令阶段线宽，目前只支持 1 */
    uint8_t         addr_bytes;     /*!< 地址字节数 0~4，按大端发送 */
    uint8_t         addr_lines;     /*!< 地址阶段线宽 1/2/4 */
    uint8_t         data_lines;     /*!< 数据阶段线宽 1/2/4 */
    uint32_t        address;        /*!< 地址值（列地址或页地址） */
    uint8_t         dummy_clocks;   /*!< 地址之后、数据之前的空时钟数 */
    const uint8_t  *tx;             /*!< 写数据（可为 NULL） */
    uint16_t        tx_len;         /*!< 写数据长度 */
    uint8_t        *rx;             /*!< 读数据（可为 NULL） */
    uint16_t        rx_len;         /*!< 读数据长度 */
} spim_lines_xfer_t;

// 交互结束通告，主要用于非阻塞模式; p_data 和 data_len 最后一次 xfer 操作传进来的指针和数据长度
typedef struct spim_handle_s spim_handle_t;
typedef void (*spim_xfer_finish_notify_t)(spim_handle_t* p_handle, const uint8_t* p_data, size_t data_len);

// 配置
typedef struct {
    pin_num_t pin_cs;
    pin_num_t pin_sck;
    pin_num_t pin_mosi;                         // 单线/双线/四线模式下都是 IO0(DQ0)
    pin_num_t pin_miso;                         // 单线/双线/四线模式下都是 IO1(DQ1)
    pin_num_t pin_io2;                          // 四线模式的 IO2(DQ2)；不用时填 PIN_NUM_INVALID
    pin_num_t pin_io3;                          // 四线模式的 IO3(DQ3)；不用时填 PIN_NUM_INVALID
    uint8_t max_lines;                          // 该总线支持的最大线宽 1/2/4，默认 1
    uint8_t cs_active_level:1;                  // CS引脚激活电平状态，默认0
    uint8_t is_1line:1;                         // 是否为单线
    uint8_t is_bit_order_msb:1;                 // 一般为 true
    uint8_t data_width;                         // 位宽，8/16
    spim_mode_t mode;                           // spi 模式
    uint32_t freq_hz;                           // 频率
    spim_xfer_finish_notify_t xfer_finish;
} spim_user_config_t;
#define HTD_SPI_MASTER_CONFIG_DEFAULT { \
        .pin_cs = PIN_NUM_INVALID,      \
        .pin_sck = PIN_NUM_INVALID,     \
        .pin_mosi = PIN_NUM_INVALID,    \
        .pin_miso = PIN_NUM_INVALID,    \
        .pin_io2 = PIN_NUM_INVALID,     \
        .pin_io3 = PIN_NUM_INVALID,     \
        .max_lines = SPIM_LINE_SINGLE,  \
        .cs_active_level = 0,           \
        .is_1line = 0,                  \
        .is_bit_order_msb = 1,          \
        .data_width = 8,                \
        .mode = SPIM_MODE_0,            \
        .freq_hz = 8*1000*1000,         \
        .xfer_finish = NULL,            \
    }

// SPI 设备
struct spim_handle_s {
    const htd_dev_t *p_dev;
    const spim_user_config_t* p_user_config;
    uint8_t* p_data;
    uint32_t data_len;
    uint32_t data_pos;
};
#define HTD_SPIM_DEV_IDENTIFY           (HTD_DEV_MAGIC_MASK | 0xa567)








//////////////////////////////////////////////////////////////////////
// @brief 打开SPI
spim_handle_t* htd_spim_open(const char* p_name, const spim_user_config_t* p_user_config);
// @brief 关闭SPI; cs引脚默认拉高(外部设备如果掉电，需要将cs引脚配置为拉低); SCK和MOSI配置为拉低，MISO配置为模拟输入
int32_t htd_spim_close(spim_handle_t* p_handle);
// @brief 多个写读数据操作
int32_t htd_spim_xfer(spim_handle_t* p_handle, spim_msg_t* p_msg, uint32_t msg_count);
// @brief 按线宽收发一条完整事务（命令+地址+dummy+数据），CS 全程保持有效
// @return 成功返回读到的数据字节数（没有读数据时为 0），失败返回负的错误码
int32_t htd_spim_xfer_lines(spim_handle_t* p_handle, const spim_lines_xfer_t* p_xfer);
// @brief 通信交互
int32_t htd_spim_transfer(spim_handle_t* p_handle, const uint8_t* tx, uint16_t tx_len, uint8_t* rx, uint16_t rx_len);





#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_DEV_SPIM_H_*/

