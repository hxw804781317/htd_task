#ifndef _GD32F4XX_IT_H_
#define _GD32F4XX_IT_H_

#include "gd32f4xx.h"

#ifdef __cplusplus
extern "C" {
#endif /*__cplusplus*/

/* function declarations */
/* this function handles NMI exception */
void NMI_Handler(void);
/* this function handles HardFault exception */
void HardFault_Handler(void);
/* this function handles MemManage exception */
void MemManage_Handler(void);
/* this function handles BusFault exception */
void BusFault_Handler(void);
/* this function handles UsageFault exception */
void UsageFault_Handler(void);
/* this function handles SVC exception */
void SVC_Handler(void);
/* this function handles DebugMon exception */
void DebugMon_Handler(void);
/* this function handles PendSV exception */
void PendSV_Handler(void);
/* this function handles SysTick exception */
void SysTick_Handler(void);


#ifdef __cplusplus
}
#endif /*__cplusplus*/
#endif /* _GD32F4XX_IT_H_ */

