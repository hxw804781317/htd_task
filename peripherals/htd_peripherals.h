// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#ifndef _HTD_PERIPHERALS_H_
#define _HTD_PERIPHERALS_H_

#include "htd_task.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


#ifdef HTD_USING_EEPROM
    #include "htd_dev_eeprom.h"
#endif
#ifdef HTD_USING_NORFLASH
    #include "htd_dev_norflash.h"
#endif
#ifdef HTD_USING_PIXEL_LED
    #include "htd_dev_pixel_led.h"
#endif
#ifdef BSP_USING_SDIO
    #include "htd_dev_sdio.h"
#endif
#ifdef HTD_USING_SDCARD
    #include "htd_dev_sdcard.h"
#endif
#ifdef BSP_USING_USBD_MSC_BOOTUF2
    #include "bootuf2.h"
#endif





#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_HTD_PERIPHERALS_H_*/

