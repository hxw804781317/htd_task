// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_BOOTLOADER_DOWNLOAD_H_
#define _HTD_BOOTLOADER_DOWNLOAD_H_

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "htd_bootloader_config.h"
#include "htd_bootloader_ymodem.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


// 下载流程返回值
#define BOOTLOADER_DOWNLOAD_BUSY            0   // 正在下载, 需要继续轮询
#define BOOTLOADER_DOWNLOAD_FINISH          1   // 传输已结束(成功或出错), 需要复位重走 boot 流程
#define BOOTLOADER_DOWNLOAD_TIMEOUT         2   // 等待上位机握手超时, 可以重新开始等待


#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)
// @brief 下载固件流程, while 循环不断调用, 返回值见 BOOTLOADER_DOWNLOAD_xxx
uint32_t htd_bootloader_download_process(void);
#endif /*defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)*/



#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_BOOTLOADER_DOWNLOAD_H_*/

