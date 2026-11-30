#ifndef _HTD_DRV_RTC_H_
#define _HTD_DRV_RTC_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// @brief 获取 CPU 运行毫秒数
uint32_t htd_rtc_time_ms_get(void);

#ifdef __cplusplus
}
#endif
#endif /**/

