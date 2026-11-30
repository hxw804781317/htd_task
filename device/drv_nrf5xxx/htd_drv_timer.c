#define DEBUG_LVL 4
#define DEBUG_TAG              "drv.timer"
#include "htd_device.h"
#include "htd_dev_timer.h"


#if defined(BSP_USING_TIMER) && 1
//////////////////////////////////////////////////////////////////////
typedef struct {
    timer_handle_t *who;
    TIM_HandleTypeDef tim_handle;
    IRQn_Type tim_irqn;
} timer_object_t;

static timer_object_t m_timer_object[] = {
#ifdef BSP_USING_TIM2
    TIM2_CONFIG,
#endif
#ifdef BSP_USING_TIM3
    TIM3_CONFIG,
#endif
#ifdef BSP_USING_TIM4
    TIM4_CONFIG,
#endif
#ifdef BSP_USING_TIM5
    TIM5_CONFIG,
#endif
};

/* APBx timer clocks frequency doubler state related to APB1CLKDivider value */
void timer_pclkx_doubler_get(uint32_t *pclk1_doubler, uint32_t *pclk2_doubler)
{
    uint32_t flatency = 0;
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    HAL_RCC_GetClockConfig(&RCC_ClkInitStruct, &flatency);

    if (pclk1_doubler) {
        *pclk1_doubler = 1;
        if (RCC_ClkInitStruct.APB1CLKDivider != RCC_HCLK_DIV1) {
             *pclk1_doubler = 2;
        }
    }
    if (pclk2_doubler) {
        *pclk2_doubler = 1;
        if (RCC_ClkInitStruct.APB2CLKDivider != RCC_HCLK_DIV1) {
             *pclk2_doubler = 2;
        }
    }
}

// @brief 时钟使能
void timer_clock_enable(TIM_HandleTypeDef* htim_base)
{
    ASSERT(htim_base != NULL);
#ifdef TIM1
    if (htim_base->Instance == TIM1) {
        __HAL_RCC_TIM1_CLK_ENABLE();
        return ;
    }
#endif
#ifdef TIM2
    if (htim_base->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
        return ;
    }
#endif
#ifdef TIM3
    if (htim_base->Instance == TIM3) {
        __HAL_RCC_TIM3_CLK_ENABLE();
        return ;
    }
#endif
#ifdef TIM4
    if (htim_base->Instance == TIM4) {
        __HAL_RCC_TIM4_CLK_ENABLE();
        return ;
    }
#endif
}

// @brief 
static uint32_t timer_prescaler_get(TIM_HandleTypeDef *p_handle)
{
    uint32_t prescaler_value;
    uint32_t pclk1_doubler, pclk2_doubler;
    timer_pclkx_doubler_get(&pclk1_doubler, &pclk2_doubler);
#if defined(APBPERIPH_BASE)
    prescaler_value = (uint32_t)(HAL_RCC_GetPCLK1Freq() * pclk1_doubler / 10000) - 1;
#elif defined(APB1PERIPH_BASE) || defined(APB2PERIPH_BASE)
    if ((uint32_t)p_handle->Instance >= APB2PERIPH_BASE) {
        prescaler_value = (uint32_t)(HAL_RCC_GetPCLK2Freq() * pclk2_doubler / 10000) - 1;
    } else {
        prescaler_value = (uint32_t)(HAL_RCC_GetPCLK1Freq() * pclk1_doubler / 10000) - 1;
    }
#endif
    return prescaler_value;
}

// @brief 配置定时器
static void timer_config(const char* p_name, timer_object_t *p_info)
{
    TIM_HandleTypeDef *p_handle = &p_info->tim_handle;
    p_handle->Init.Period = 10000 - 1;
    p_handle->Init.Prescaler = timer_prescaler_get(p_handle);
    p_handle->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    p_handle->Init.CounterMode = TIM_COUNTERMODE_UP;
    p_handle->Init.RepetitionCounter = 0;
    p_handle->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(p_handle) != HAL_OK) {
        print_error("%s init failed", p_name);
        return;
    }

    timer_clock_enable(p_handle);
    HAL_NVIC_SetPriority(p_info->tim_irqn, 3, 0); 
    HAL_NVIC_EnableIRQ(p_info->tim_irqn);
    __HAL_TIM_CLEAR_FLAG(p_handle, TIM_FLAG_UPDATE); 
    __HAL_TIM_URS_ENABLE(p_handle); 
    print_debug("%s init success", p_name);
}


// @brief 启动定时器
static int32_t timer_open_handle(timer_handle_t *p_timer)
{
    ASSERT(p_timer && p_timer->p_dev);
    timer_object_t* p_object = (timer_object_t*)p_timer->p_dev->user_data;
    if (p_object->who != NULL) {
        return -1;
    } 

    // 配置
    timer_config(p_timer->p_dev->p_name, p_object);
    // 计数
    TIM_HandleTypeDef *p_handle = &p_object->tim_handle;
    __HAL_TIM_SET_COUNTER(p_handle, 0);
    // 周期
    __HAL_TIM_SET_AUTORELOAD(p_handle, p_timer->timeout_ms - 1);

    if (p_timer->mode == HTD_TIMER_MODE_ONESHOT) {
        p_handle->Instance->CR1 |= TIM_OPMODE_SINGLE;
    } else {
        p_handle->Instance->CR1 &= (~TIM_OPMODE_SINGLE);
    }
    p_object->who = p_timer;
    return HAL_TIM_Base_Start_IT(p_handle);
}

// @brief 停止定时器
static void timer_close_handle(timer_handle_t *p_timer)
{
    ASSERT(p_timer && p_timer->p_dev);
    timer_object_t* p_object = (timer_object_t*)p_timer->p_dev->user_data;
    HAL_TIM_Base_Stop_IT(&p_object->tim_handle);
    __HAL_TIM_SET_COUNTER(&p_object->tim_handle, 0);
    p_object->who = NULL;
}

// @brief 频率设置
static int32_t timer_freq_set(TIM_HandleTypeDef *p_handle, uint32_t freq)
{
    uint16_t val;
    uint32_t pclk1_doubler, pclk2_doubler;
    timer_pclkx_doubler_get(&pclk1_doubler, &pclk2_doubler);
    val = HAL_RCC_GetPCLK1Freq() * pclk1_doubler / freq;
    __HAL_TIM_SET_PRESCALER(p_handle, val - 1);
    p_handle->Instance->EGR |= TIM_EVENTSOURCE_UPDATE;
    return 0;
}

// @brief 控制句柄
static int32_t timer_ctrl_handle(timer_handle_t *p_timer, uint32_t cmd, void *param, uint32_t param_len)
{
    ASSERT(p_timer && p_timer->p_dev);
    timer_object_t* p_object = (timer_object_t*)p_timer->p_dev->user_data;
    TIM_HandleTypeDef *p_handle = &p_object->tim_handle;
    if (cmd == HTD_TIMER_CMD_FREQ_SET) {
        return timer_freq_set(p_handle, *(uint32_t*)param);
    }
    if (cmd == HTD_TIMER_CMD_COUNTER_GET) {
        return p_handle->Instance->CNT;
    }
    if (cmd == HTD_TIMER_CMD_CLOSE) {
        timer_close_handle(p_timer);
        return 0;
    }
    return 0;
}

// @brief 定时器周期回调函数
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    timer_handle_t* p_timer;
    for (uint32_t i=0; i<ARRAY_COUNT(m_timer_object); ++i) {
        if (htim == &m_timer_object[i].tim_handle) {
            p_timer = m_timer_object[i].who;
            if (p_timer && p_timer->notify_handle) {
                p_timer->notify_handle(p_timer);
            }
            return;
        }
    }
}




#ifdef BSP_USING_TIM2
    void TIM2_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM2_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer2, timer_open_handle, timer_ctrl_handle, &m_timer_object[TIM2_INDEX]);
#endif
#ifdef BSP_USING_TIM3
    void TIM3_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM3_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer3, timer_open_handle, timer_ctrl_handle, &m_timer_object[TIM3_INDEX]);
#endif
#ifdef BSP_USING_TIM4
    void TIM4_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM4_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer4, timer_open_handle, timer_ctrl_handle, &m_timer_object[TIM4_INDEX]);
#endif
#ifdef BSP_USING_TIM5
    void TIM5_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM5_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer5, timer_open_handle, timer_ctrl_handle, &m_timer_object[TIM5_INDEX]);
#endif
#ifdef BSP_USING_TIM6
    void TIM6_DAC_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM6_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer6, timer_open_handle, timer_ctrl_handle, &m_timer_object[TIM6_INDEX]);
#endif
#ifdef BSP_USING_TIM7
    void TIM7_IRQHandler(void){HAL_TIM_IRQHandler(&m_timer_object[TIM7_INDEX].tim_handle);}
    HTD_TIMER_DEV_REGISTER(timer7, timer_open_handle, timer_ctrl_handle, &m_timer_object[[TIM7_INDEX]]);
#endif
#endif /* defined(BSP_USING_TIMER) */

