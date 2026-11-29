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
    #define SRAM_SIZE           (0x20000)
#endif


//////////////////////////////////////////////////////////////////////
#include "gd32f20x.h"
#include "gd32f20x_adc.h"
#include "gd32f20x_bkp.h"
#include "gd32f20x_can.h"
#include "gd32f20x_crc.h"
#include "gd32f20x_cau.h"
#include "gd32f20x_dac.h"
#include "gd32f20x_dci.h"
#include "gd32f20x_dma.h"
#include "gd32f20x_enet.h"
#include "gd32f20x_exmc.h"
#include "gd32f20x_exti.h"
#include "gd32f20x_fmc.h"
#include "gd32f20x_gpio.h"
#include "gd32f20x_hau.h"
#include "gd32f20x_i2c.h"
#include "gd32f20x_fwdgt.h"
#include "gd32f20x_dbg.h"
#include "gd32f20x_misc.h"
#include "gd32f20x_pmu.h"
#include "gd32f20x_rcu.h"
#include "gd32f20x_trng.h"
#include "gd32f20x_rtc.h"
#include "gd32f20x_sdio.h"
#include "gd32f20x_spi.h"
#include "gd32f20x_timer.h"
#include "gd32f20x_tli.h"
#include "gd32f20x_usart.h"
#include "gd32f20x_wwdgt.h"


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_GD32_LIBOPT_H_*/

