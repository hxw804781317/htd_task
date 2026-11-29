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

// 定义 flash 大小
#ifndef FLASH_SIZE
    #define FLASH_SIZE          (2*1024*1024)
#endif


//////////////////////////////////////////////////////////////////////
//#include "gd32f4xx.h"
#include "gd32f4xx_rcu.h"
#include "gd32f4xx_adc.h"
#include "gd32f4xx_can.h"
#include "gd32f4xx_crc.h"
#include "gd32f4xx_ctc.h"
#include "gd32f4xx_dac.h"
#include "gd32f4xx_dbg.h"
#include "gd32f4xx_dci.h"
#include "gd32f4xx_dma.h"
#include "gd32f4xx_exti.h"
#include "gd32f4xx_fmc.h"
#include "gd32f4xx_fwdgt.h"
#include "gd32f4xx_gpio.h"
#include "gd32f4xx_syscfg.h"
#include "gd32f4xx_i2c.h"
#include "gd32f4xx_iref.h"
#include "gd32f4xx_pmu.h"
#include "gd32f4xx_rtc.h"
#include "gd32f4xx_sdio.h"
#include "gd32f4xx_spi.h"
#include "gd32f4xx_timer.h"
#include "gd32f4xx_trng.h"
#include "gd32f4xx_usart.h"
#include "gd32f4xx_wwdgt.h"
#include "gd32f4xx_misc.h"

#if defined(SOC_GD32F450xx) || defined(SOC_GD32F470xx)
    #include "gd32f4xx_enet.h"
    #include "gd32f4xx_exmc.h"
    #include "gd32f4xx_ipa.h"
    #include "gd32f4xx_tli.h"
#endif

#if defined(SOC_GD32F407xx) || defined(SOC_GD32F427xx)
    #include "gd32f4xx_enet.h"
    #include "gd32f4xx_exmc.h"
#endif


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_GD32_LIBOPT_H_*/

