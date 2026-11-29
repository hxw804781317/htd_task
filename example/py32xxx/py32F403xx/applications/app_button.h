#ifndef _APP_BUTTON_H_
#define _APP_BUTTON_H_

#include "htd_dev_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/


#define KEY_ID_UNKNOWN                      (0)
#define KEY_ID_LEFT                         (1<<0)
#define KEY_ID_RIGHT                        (1<<1)
typedef uint32_t key_id_t;

// SW3
#define KEY_PIN_NUM_LEFT                    PIN_NUM_GET(A, 3)
// SW4
#define KEY_PIN_NUM_RIGHT                   PIN_NUM_GET(E, 2)

// 
#define LED3_PIN_NUM                        PIN_NUM_GET(D, 10)
#define LED4_PIN_NUM                        PIN_NUM_GET(E, 15)


// @brief 默认参数初始化
int32_t app_button_init(void);
// @brief 去初始化
void app_button_uninit(bool is_power_off);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /*_APP_BUTTON_H_*/

