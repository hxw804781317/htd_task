#ifndef _SYSTICK_H_
#define _SYSTICK_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// @brief 配置
void systick_config(void);
// @brief 获取系统 tick
uint32_t systick_get(void);
// @brief 递增
void systick_increment(void);
// @brief 延迟等待毫秒
void systick_delay_ms(uint32_t delay_ms);
// @brief 挂起
void systick_suspend(void);
// @brief 重新运行
void systick_resume(uint32_t add_ms);

#ifdef __cplusplus
}
#endif
#endif /*_SYSTICK_H_*/

