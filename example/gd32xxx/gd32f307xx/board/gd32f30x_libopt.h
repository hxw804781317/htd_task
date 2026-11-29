#ifndef _GD32_LIBOPT_H_
#define _GD32_LIBOPT_H_

#include <stdint.h>
#include <string.h>
#include "htd_config.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


//////////////////////////////////////////////////////////////////////
// MCU ID 地址
#ifndef UID_BASE
    #define UID_BASE            0x1FFFF7E0U
    #define UID_LEN             12
#endif

// 外部晶振LXTAL频率
#ifndef LXTAL_VALUE
    #define LXTAL_VALUE         (32768)
#endif
// 外部晶振HXTAL频率
#ifndef HXTAL_VALUE
    #define HXTAL_VALUE         (25*1000*1000)
#endif

// 定义 SRAM 大小
#ifndef SRAM_SIZE
    #define SRAM_SIZE           (0x18000)
#endif

// 定义 flash 页大小
#ifndef FLASH_PAGE_SIZE
    #define FLASH_PAGE_SIZE     (2*1024)
#endif


//////////////////////////////////////////////////////////////////////
#include "gd32f30x_rcu.h"
#include "gd32f30x_adc.h"
#include "gd32f30x_can.h"
#include "gd32f30x_crc.h"
#include "gd32f30x_ctc.h"
#include "gd32f30x_dac.h"
#include "gd32f30x_dbg.h"
#include "gd32f30x_dma.h"
#include "gd32f30x_exti.h"
#include "gd32f30x_fmc.h"
#include "gd32f30x_fwdgt.h"
#include "gd32f30x_gpio.h"
#include "gd32f30x_i2c.h"
#include "gd32f30x_pmu.h"
#include "gd32f30x_bkp.h"
#include "gd32f30x_rtc.h"
#include "gd32f30x_sdio.h"
#include "gd32f30x_spi.h"
#include "gd32f30x_timer.h"
#include "gd32f30x_usart.h"
#include "gd32f30x_wwdgt.h"
#include "gd32f30x_misc.h"
#include "gd32f30x_enet.h"
#include "gd32f30x_exmc.h"


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_GD32_LIBOPT_H_*/

