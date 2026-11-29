#include "app_board.h"
#include "systick.h"

static volatile uint32_t m_ms_tick = 0;

// @brief 配置
void systick_config(void)
{
    /* setup systick timer for 1000Hz interrupts */
    if (SysTick_Config(SystemCoreClock / 1000U)){
        while (1){
        }
    }
    /* configure the systick handler priority */
    NVIC_SetPriority(SysTick_IRQn, 0x00U);
}

// @brief 获取系统 tick
uint32_t systick_get(void)
{
    return m_ms_tick;
}

// @brief 递增
void systick_increment(void)
{
    m_ms_tick++;
}

// @brief 延迟等待毫秒
void systick_delay_ms(uint32_t delay_ms)
{
    uint32_t tickstart = systick_get();
    uint32_t wait = delay_ms;
    if (wait < 0xffffffff){
        wait += 1;
    }
    while ((systick_get() - tickstart) < wait) {}
}

// @brief 挂起
void systick_suspend(void)
{
    SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;
}

// @brief 重新运行
void systick_resume(uint32_t add_ms)
{
    m_ms_tick += add_ms;
    SysTick->CTRL  |= SysTick_CTRL_TICKINT_Msk;
}

