#ifndef _DRV_ADC_BASE_H_
#define _DRV_ADC_BASE_H_

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif


// @brief 判断某个通道号是否已经使用
bool drv_adc_channel_is_used(uint8_t ch_num);
// @brief 设置使用通道号
void drv_adc_channel_used_set(uint8_t ch_num, uint8_t on_off);


#ifdef __cplusplus
}
#endif
#endif /*_DRV_ADC_BASE_H_*/

