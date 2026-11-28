// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.gpio"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_device.h"


//////////////////////////////////////////////////////////////////////
#if defined(GPIOZ)
    #define GPIO_PORT_IDX_MAX 16u
#elif defined(GPIOP)
    #define GPIO_PORT_IDX_MAX 15u
#elif defined(GPIOO)
    #define GPIO_PORT_IDX_MAX 14u
#elif defined(GPION)
    #define GPIO_PORT_IDX_MAX 13u
#elif defined(GPIOM)
    #define GPIO_PORT_IDX_MAX 12u
#elif defined(GPIOK)
    #define GPIO_PORT_IDX_MAX 11u
#elif defined(GPIOJ)
    #define GPIO_PORT_IDX_MAX 10u
#elif defined(GPIOI)
    #define GPIO_PORT_IDX_MAX 9u
#elif defined(GPIOH)
    #define GPIO_PORT_IDX_MAX 8u
#elif defined(GPIOG)
    #define GPIO_PORT_IDX_MAX 7u
#elif defined(GPIOF)
    #define GPIO_PORT_IDX_MAX 6u
#elif defined(GPIOE)
    #define GPIO_PORT_IDX_MAX 5u
#elif defined(GPIOD)
    #define GPIO_PORT_IDX_MAX 4u
#elif defined(GPIOC)
    #define GPIO_PORT_IDX_MAX 3u
#elif defined(GPIOB)
    #define GPIO_PORT_IDX_MAX 2u
#elif defined(GPIOA)
    #define GPIO_PORT_IDX_MAX 1u
#else
    #define GPIO_PORT_IDX_MAX 0u
    #error Unsupported STM32 GPIO peripheral.
#endif

#if defined(GPIOA)
    #define H_GPIOA GPIOA
#else
    #define H_GPIOA NULL
#endif
#if defined(GPIOB)
    #define H_GPIOB GPIOB
#else
    #define H_GPIOB NULL
#endif
#if defined(GPIOC)
    #define H_GPIOC GPIOC
#else
    #define H_GPIOC NULL
#endif
#if defined(GPIOD)
    #define H_GPIOD GPIOD
#else
    #define H_GPIOD NULL
#endif
#if defined(GPIOE)
    #define H_GPIOE GPIOE
#else
    #define H_GPIOE NULL
#endif
#if defined(GPIOF)
    #define H_GPIOF GPIOF
#else
    #define H_GPIOF NULL
#endif
#if defined(GPIOG)
    #define H_GPIOG GPIOG
#else
    #define H_GPIOG NULL
#endif
#if defined(GPIOH)
    #define H_GPIOH GPIOH
#else
    #define H_GPIOH NULL
#endif
#if defined(GPIOI)
    #define H_GPIOI GPIOI
#else
    #define H_GPIOI NULL
#endif
#if defined(GPIOJ)
    #define H_GPIOJ GPIOJ
#else
    #define H_GPIOJ NULL
#endif
#if defined(GPIOK)
    #define H_GPIOK GPIOK
#else
    #define H_GPIOK NULL
#endif
#if defined(GPIOM)
    #define H_GPIOM GPIOM
#else
    #define H_GPIOM NULL
#endif
#if defined(GPION)
    #define H_GPION GPION
#else
    #define H_GPION NULL
#endif
#if defined(GPIOO)
    #define H_GPIOO GPIOO
#else
    #define H_GPIOO NULL
#endif
#if defined(GPIOP)
    #define H_GPIOP GPIOP
#else
    #define H_GPIOP NULL
#endif
#if defined(GPIOZ)
    #define H_GPIOZ GPIOZ
#else
    #define H_GPIOZ NULL
#endif

const char* const m_gpio_name_table[] = {"GPIOA", "GPIOB", "GPIOC", "GPIOD", "GPIOE", "GPIOF", "GPIOG", "GPIOH", "GPIOI", "GPIOJ", "GPIOK", "GPIOM", "GPION", "GPIOO", "GPIOP", "GPIOZ"};
static GPIO_TypeDef* const GPIO_PORT_TABLE[] = {H_GPIOA, H_GPIOB, H_GPIOC, H_GPIOD, H_GPIOE, H_GPIOF, H_GPIOG, H_GPIOH, H_GPIOI, H_GPIOJ, H_GPIOK, H_GPIOM, H_GPION, H_GPIOO, H_GPIOP, H_GPIOZ};
#define PIN_PORT_IDX(pin_num)           ((uint8_t)(((pin_num) >> 4) & 0xFu))
#define PIN_IDX(pin_num)                ((uint8_t)((pin_num)&0xFu))
#define PY32_GPIO_PORT(pin_num)         GPIO_PORT_TABLE[PIN_PORT_IDX(pin_num)]
#define PY32_GPIO_PIN(pin_num)          ((uint16_t)(1u << PIN_IDX(pin_num)))



/////////////////////////////////////////////////////////////////////
static const IRQn_Type m_pin_int_type_table[] = {
    EXTI0_IRQn,
    EXTI1_IRQn,
    EXTI2_IRQn,
    EXTI3_IRQn,
    EXTI4_IRQn,
    EXTI5_IRQn,
    EXTI6_IRQn,
    EXTI7_IRQn,
    EXTI8_IRQn,
    EXTI9_IRQn,
    EXTI10_IRQn,
    EXTI11_IRQn,
    EXTI12_IRQn,
    EXTI13_IRQn,
    EXTI14_IRQn,
    EXTI15_IRQn,
};
static uint32_t m_pin_int_type_mask = 0;
static uint8_t m_pin_channel_mask[16] = {0};


// @brief 设置引脚复用开漏功能
static void drv_pin_af_od_set(pin_num_t pin_num, uint32_t pin_af)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
#ifdef LL_GPIO_SPEED_FREQ_VERY_HIGH
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_VERY_HIGH);
#elif defined(LL_GPIO_SPEED_FREQ_HIGH)
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
#else
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_MEDIUM);
#endif
    if (gpio_pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(gpio_port, gpio_pin, pin_af);
    } else {
        LL_GPIO_SetAFPin_8_15(gpio_port, gpio_pin, pin_af);
    }
}

// @brief 设置引脚复用推挽功能
static void drv_pin_af_pp_set(pin_num_t pin_num, uint32_t pull, uint32_t pin_af)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, pull);
#ifdef LL_GPIO_SPEED_FREQ_VERY_HIGH
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_VERY_HIGH);
#elif defined(LL_GPIO_SPEED_FREQ_HIGH)
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
#else
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_MEDIUM);
#endif
    if (gpio_pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(gpio_port, gpio_pin, pin_af);
    } else {
        LL_GPIO_SetAFPin_8_15(gpio_port, gpio_pin, pin_af);
    }
}


// @brief 控制引脚电平
void htd_pin_write(pin_num_t pin_num, uint8_t val)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    if (val) {
        LL_GPIO_SetOutputPin(gpio_port, gpio_pin);
    } else {
        LL_GPIO_ResetOutputPin(gpio_port, gpio_pin);
    }
}

// @brief 控制引脚电平反转
void htd_pin_toggle(pin_num_t pin_num)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_TogglePin(gpio_port, gpio_pin);
}

// @brief 读取引脚电平
uint32_t htd_pin_read(pin_num_t pin_num)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    return LL_GPIO_IsInputPinSet(gpio_port, gpio_pin);
}

// @brief 配置为推挽输出模式
void htd_pin_output_pp_set(pin_num_t pin_num)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
}

// @brief 配置为开漏输出模式
void htd_pin_output_od_set(pin_num_t pin_num)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
}

// @brief 配置为复用I2C开漏
void htd_pin_afi2c_set(pin_num_t pin_num)
{
    // 开漏输出 + 上拉打开
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_UP);
}

// @brief 配置为输入
void htd_pin_input_set(pin_num_t pin_num, htd_pin_pull_t pin_pull)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_INPUT);
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
    if (pin_pull == HTD_PIN_NOPULL) {
        LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
    } else if (pin_pull == HTD_PIN_PULLDOWN) {
        LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_DOWN);
    } else {
        LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_UP);
    }
}

// @brief 设置为模拟输入
void htd_pin_input_analog_set(pin_num_t pin_num)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_ANALOG);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
}

// @brief 配置引脚为高阻态模式(方向设为入，缓冲要断开，上下拉全关), 一般选择模拟输入作为高阻态
void htd_pin_hiz_set(pin_num_t pin_num)
{
    htd_pin_input_analog_set(pin_num);
}

// @brief 设置引脚方向
void htd_pin_dir_set(pin_num_t pin_num, htd_pin_dir_t pin_dir)
{
    GPIO_TypeDef* gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    if (pin_dir == HTD_PIN_DIR_OUTPUT) {
        LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_OUTPUT);
    } else {
        LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_INPUT);
    }
}

// @brief 使能引脚中断
static void drv_pin_irq_enable(uint32_t pin_idx)
{
    IRQn_Type IRQ_type = m_pin_int_type_table[pin_idx];
    __SET_BIT(m_pin_int_type_mask, pin_idx);
    HAL_NVIC_SetPriority(IRQ_type, 3, 10);
    HAL_NVIC_EnableIRQ(IRQ_type);
}

// @brief 禁用引脚中断
static void drv_pin_irq_disable(uint32_t pin_idx, uint8_t pin_mask)
{
    IRQn_Type IRQ_type = m_pin_int_type_table[pin_idx];
    __CLR_BIT(m_pin_int_type_mask, pin_idx);
    if ((pin_idx >= 5) && (pin_idx <= 9)) {
        if (!(m_pin_int_type_mask & (GPIO_PIN_5|GPIO_PIN_6|GPIO_PIN_7|GPIO_PIN_8|GPIO_PIN_9))) {
            if (pin_mask == 0) {
                HAL_NVIC_DisableIRQ(IRQ_type);
            }
        }
    } else if ((pin_idx >= 10) && (pin_idx <= 15)) {
        if (!(m_pin_int_type_mask & (GPIO_PIN_10|GPIO_PIN_11|GPIO_PIN_12|GPIO_PIN_13|GPIO_PIN_14|GPIO_PIN_15))) {
            if (pin_mask == 0) {
                HAL_NVIC_DisableIRQ(IRQ_type);
            }
        }
    } else {
        //print_debug("pin irq disable: IRQ_type=%d, pin_mask=%02x, pin_idx=%d", IRQ_type, pin_mask, pin_idx);
        if (pin_mask == 0) {
            HAL_NVIC_DisableIRQ(IRQ_type);
        }
    }
}

#define HTD_GPIO_MODE_IT            (0x00010000u)
#define HTD_GPIO_MODE_EVT           (0x00020000u)
#define HTD_GPIO_RISING_EDGE        (0x00100000u)
#define HTD_GPIO_FALLING_EDGE       (0x00200000u)

// @brief 配置为中断模式
static void drv_pin_irq_mode_set(pin_num_t pin_num, uint32_t mode)
{
    uint32_t temp, iocurrent, position;
    position = PIN_IDX(pin_num);
    iocurrent = 1uL << position;

    // 使能系统时钟
    __HAL_RCC_SYSCFG_CLK_ENABLE();

    temp = SYSCFG->EXTICR[position >> 2u];
    temp &= ~(0x0FuL << (4u * (position & 0x03u)));
    temp |= (PIN_PORT_IDX(pin_num) << (4u * (position & 0x03u)));
    SYSCFG->EXTICR[position >> 2u] = temp;

    /* Clear EXTI line configuration */
    temp = EXTI->IMR;
    temp &= ~(iocurrent);
    if ((mode & HTD_GPIO_MODE_IT) == HTD_GPIO_MODE_IT) {
        temp |= iocurrent;
    }
    EXTI->IMR = temp;

    temp = EXTI->EMR;
    temp &= ~(iocurrent);
    if ((mode & HTD_GPIO_MODE_EVT) == HTD_GPIO_MODE_EVT){
        temp |= iocurrent;
    }
    EXTI->EMR = temp;

    /* Clear Rising Falling edge configuration */
    temp = EXTI->RTSR;
    temp &= ~(iocurrent);
    if ((mode & HTD_GPIO_RISING_EDGE) == HTD_GPIO_RISING_EDGE) {
        temp |= iocurrent;
    }
    EXTI->RTSR = temp;

    temp = EXTI->FTSR;
    temp &= ~(iocurrent);
    if ((mode & HTD_GPIO_FALLING_EDGE) == HTD_GPIO_FALLING_EDGE) {
        temp |= iocurrent;
    }
    EXTI->FTSR = temp;
}

// @brief 配置为中断引脚
int32_t htd_pin_int_set(pin_num_t pin_num, pin_int_mode_t mode, uint8_t is_enable)
{
    uint32_t port_idx = PIN_PORT_IDX(pin_num);
    ASSERT(port_idx < GPIO_PORT_IDX_MAX);
    
    uint32_t pin_idx = PIN_IDX(pin_num);
    if (is_enable) {
        GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
        uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
        LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_INPUT);
        if (mode == HTD_PIN_INT_RISING) {
            LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_DOWN);
            drv_pin_irq_mode_set(pin_num, HTD_GPIO_MODE_IT|HTD_GPIO_RISING_EDGE);
        } else if (mode == HTD_PIN_INT_FALLING) {
            LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_UP);
            drv_pin_irq_mode_set(pin_num, HTD_GPIO_MODE_IT|HTD_GPIO_FALLING_EDGE);
        } else {
            LL_GPIO_SetPinPull(gpio_port, gpio_pin, LL_GPIO_PULL_NO);
            drv_pin_irq_mode_set(pin_num, HTD_GPIO_MODE_IT|HTD_GPIO_FALLING_EDGE|HTD_GPIO_RISING_EDGE);
        }
        
        // 配置中断优先级和使能中断
        drv_pin_irq_enable(pin_idx);
        __SET_BIT(m_pin_channel_mask[pin_idx], port_idx);
        return 0;
    } 

    // 关闭对应的中断
    __CLR_BIT(m_pin_channel_mask[pin_idx], port_idx);
    drv_pin_irq_disable(pin_idx, m_pin_channel_mask[pin_idx]);
    return 0;
}

// @brief 显示某个引脚的寄存器信息
void htd_pin_info_show(pin_num_t pin_num)
{
#if defined(DEBUG_LVL) && (DEBUG_LVL == 4)
    GPIO_TypeDef* gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    print_debug("Pin: %s%d", m_gpio_name_table[PIN_PORT_IDX(pin_num)], PIN_IDX(pin_num));
    
    // MODE: 0(输入模式), 1(输出模式), 2(复用模式), 3(模拟模式)
    uint8_t mode = LL_GPIO_GetPinMode(gpio_port, gpio_pin);
    if (mode == 1) {
        if (LL_GPIO_GetPinOutputType(gpio_port, gpio_pin) == LL_GPIO_OUTPUT_PUSHPULL) {
            print_debug("Output mode: Push-Pull");
        } else {
            print_debug("Output mode: Open-Drain");
        }
        print_warning("Level: %d", LL_GPIO_IsOutputPinSet(gpio_port, gpio_pin) ? 1 : 0);
        
    } else if (mode == 0) {
        uint32_t pull = LL_GPIO_GetPinPull(gpio_port, gpio_pin);
        if (pull == LL_GPIO_PULL_DOWN) {
            print_debug("Input mode: Pull-Down");
        } else if (pull == LL_GPIO_PULL_UP) {
            print_debug("Input mode: Pull-Up");
        } else {
            print_debug("Input mode: Pull-No");
        }
        print_warning("Level: %d", LL_GPIO_IsInputPinSet(gpio_port, gpio_pin) ? 1 : 0);
        
    } else if (mode == 2) {
        uint32_t afval;
        if (PIN_IDX(pin_num) < 8) {
            afval = LL_GPIO_GetAFPin_0_7(gpio_port, gpio_pin);
        } else {
            afval = LL_GPIO_GetAFPin_8_15(gpio_port, gpio_pin);
        }
        print_debug("Af mode: 0x%08x", afval);
    } else {
        print_debug("Anolog mode: ");
    }
#endif 
}

// @brief 初始化，使能所有引脚时钟
int drv_pin_init(void)
{
    htd_memset(m_pin_channel_mask, 0, sizeof(m_pin_channel_mask));
#ifdef GPIOA
    __HAL_RCC_GPIOA_CLK_ENABLE();
#endif
#ifdef GPIOB
    __HAL_RCC_GPIOB_CLK_ENABLE();
#endif
#ifdef GPIOC
    __HAL_RCC_GPIOC_CLK_ENABLE();
#endif
#ifdef GPIOD
    __HAL_RCC_GPIOD_CLK_ENABLE();
#endif
#ifdef GPIOE
    __HAL_RCC_GPIOE_CLK_ENABLE();
#endif
#ifdef GPIOF
    __HAL_RCC_GPIOF_CLK_ENABLE();
#endif
#ifdef GPIOG
    __HAL_RCC_GPIOG_CLK_ENABLE();
#endif
#ifdef GPIOH
    __HAL_RCC_GPIOH_CLK_ENABLE();
#endif
#ifdef GPIOI
    __HAL_RCC_GPIOI_CLK_ENABLE();
#endif
#ifdef GPIOJ
    __HAL_RCC_GPIOJ_CLK_ENABLE();
#endif
#ifdef GPIOK
    __HAL_RCC_GPIOK_CLK_ENABLE();
#endif
#ifdef GPIOM
    __HAL_RCC_GPIOM_CLK_ENABLE();
#endif
#ifdef GPION
    __HAL_RCC_GPION_CLK_ENABLE();
#endif
#ifdef GPIOO
    __HAL_RCC_GPIOO_CLK_ENABLE();
#endif
#ifdef GPIOP
    __HAL_RCC_GPIOO_CLK_ENABLE();
#endif
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_pin_init);


// @brief 中断回调
void py32_gpio_int_handle(uint8_t pin_idx)
{
    uint16_t GPIO_Pin = 1 << pin_idx;
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_Pin) != 0x00u) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_Pin);

        uint32_t *start_addr, *end_addr;
        htd_pin_int_func_addr_get(&start_addr, &end_addr);
        
        const pin_int_cb_t* p_dev;
        const uint32_t* p_item = htd_section_first_item_get(start_addr, end_addr);
        while (p_item) {
            p_dev = (pin_int_cb_t*)p_item;
            if (p_dev->magic == HTD_PIN_INT_FUNC_MAGIC && PIN_IDX(p_dev->pin_num) == pin_idx) {
                p_dev->int_func();
            }
            p_item = htd_section_next_item_get(p_item, end_addr, sizeof(pin_int_cb_t));
        }
    }
}

void EXTI0_IRQHandler(void){py32_gpio_int_handle(0);}
void EXTI1_IRQHandler(void){py32_gpio_int_handle(1);}
void EXTI2_IRQHandler(void){py32_gpio_int_handle(2);}
void EXTI3_IRQHandler(void){py32_gpio_int_handle(3);}
void EXTI4_IRQHandler(void){py32_gpio_int_handle(4);}
void EXTI5_IRQHandler(void){py32_gpio_int_handle(5);}
void EXTI6_IRQHandler(void){py32_gpio_int_handle(6);}
void EXTI7_IRQHandler(void){py32_gpio_int_handle(7);}
void EXTI8_IRQHandler(void){py32_gpio_int_handle(8);}
void EXTI9_IRQHandler(void){py32_gpio_int_handle(9);}
void EXTI10_IRQHandler(void){py32_gpio_int_handle(10);}
void EXTI11_IRQHandler(void){py32_gpio_int_handle(11);}
void EXTI12_IRQHandler(void){py32_gpio_int_handle(12);}
void EXTI13_IRQHandler(void){py32_gpio_int_handle(13);}
void EXTI14_IRQHandler(void){py32_gpio_int_handle(14);}
void EXTI15_IRQHandler(void){py32_gpio_int_handle(15);}


// @brief GPIO5~GPIO9 中断
void EXTI9_5_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_5)) {
        EXTI5_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_6)) {
        EXTI6_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_7)) {
        EXTI7_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_8)) {
        EXTI8_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_9)) {
        EXTI9_IRQHandler();
    }
}

// @brief GPIO5~GPIO9 中断
void EXTI15_10_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_10)) {
        EXTI10_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_11)) {
        EXTI11_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_12)) {
        EXTI12_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_13)) {
        EXTI13_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_14)) {
        EXTI14_IRQHandler();
    }
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_15)) {
        EXTI15_IRQHandler();
    }
}





//////////////////////////////////////////////////////////////////////
// @brief 引脚配置为 PWM 复用
int32_t drv_pin_af_pwm(pin_num_t pin_pwm, uint32_t pin_af, bool def_polarity)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_pwm);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_pwm);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, def_polarity ? LL_GPIO_PULL_UP : LL_GPIO_PULL_DOWN);
#ifdef LL_GPIO_SPEED_FREQ_VERY_HIGH
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_VERY_HIGH);
#elif defined(LL_GPIO_SPEED_FREQ_HIGH)
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_HIGH);
#else
    LL_GPIO_SetPinSpeed(gpio_port, gpio_pin, LL_GPIO_SPEED_FREQ_MEDIUM);
#endif
    if (gpio_pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(gpio_port, gpio_pin, pin_af);
    } else {
        LL_GPIO_SetAFPin_8_15(gpio_port, gpio_pin, pin_af);
    }
    return 0;
}

// @brief 引脚配置为 OCC 复用
int32_t drv_pin_af_occ(pin_num_t pin_num, uint32_t pin_af, bool def_polarity)
{
    GPIO_TypeDef *gpio_port = PY32_GPIO_PORT(pin_num);
    uint32_t gpio_pin = PY32_GPIO_PIN(pin_num);
    LL_GPIO_SetPinOutputType(gpio_port, gpio_pin, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(gpio_port, gpio_pin, def_polarity ? LL_GPIO_PULL_UP : LL_GPIO_PULL_DOWN);
    LL_GPIO_SetPinMode(gpio_port, gpio_pin, LL_GPIO_MODE_ALTERNATE);
    if (gpio_pin < LL_GPIO_PIN_8) {
        LL_GPIO_SetAFPin_0_7(gpio_port, gpio_pin, pin_af);
    } else {
        LL_GPIO_SetAFPin_8_15(gpio_port, gpio_pin, pin_af);
    }
    return 0;
}

// @brief 引脚配置为SD复用
int32_t drv_pin_af_sdio(pin_num_t pin_cmd, pin_num_t pin_sck, pin_num_t pin_d0, pin_num_t pin_d1, pin_num_t pin_d2, pin_num_t pin_d3)
{
    drv_pin_af_pp_set(pin_cmd, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    drv_pin_af_pp_set(pin_d0, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    if (pin_d1 != PIN_NUM_INVALID) {
        drv_pin_af_pp_set(pin_d1, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    }
    if (pin_d2 != PIN_NUM_INVALID) {
        drv_pin_af_pp_set(pin_d2, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    }
    if (pin_d3 != PIN_NUM_INVALID) {
        drv_pin_af_pp_set(pin_d3, LL_GPIO_PULL_UP, GPIO_AF11_SDIO);
    }
    return 0;
}

#ifdef I2C1
// @brief 引脚复用为 I2C1
int32_t drv_pin_af_i2c1(pin_num_t pin_scl, pin_num_t pin_sda)
{
    drv_pin_af_od_set(pin_scl, HTD_I2C1_SCL_AF(pin_scl));
    drv_pin_af_od_set(pin_sda, HTD_I2C1_SDA_AF(pin_sda));
    return 0;
}
#endif 

#ifdef I2C2
// @brief 引脚复用为 I2C2
int32_t drv_pin_af_i2c2(pin_num_t pin_scl, pin_num_t pin_sda)
{
    drv_pin_af_od_set(pin_scl, HTD_I2C2_SCL_AF(pin_scl));
    drv_pin_af_od_set(pin_sda, HTD_I2C2_SDA_AF(pin_sda));
    return 0;
}
#endif 
#ifdef I2C3
// @brief 引脚复用为 I2C3
int32_t drv_pin_af_i2c3(pin_num_t pin_scl, pin_num_t pin_sda)
{
    drv_pin_af_od_set(pin_scl, HTD_I2C3_SCL_AF(pin_scl));
    drv_pin_af_od_set(pin_sda, HTD_I2C3_SDA_AF(pin_sda));
}
#endif



//////////////////////////////////////////////////////////////////////
#ifdef SPI1
// @brief 引脚复用为 SPI1
int32_t drv_pin_af_spi1(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI1_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI1_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI1_MISO_AF(pin_miso));
    return 0;
}
#endif 
#ifdef SPI2
// @brief 引脚复用为 SPI2
int32_t drv_pin_af_spi2(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI2_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI2_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI2_MISO_AF(pin_miso));
    return 0;
}
#endif 
#ifdef SPI3
// @brief 引脚复用为 SPI3
int32_t drv_pin_af_spi3(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI3_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI3_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI3_MISO_AF(pin_miso));
    return 0;
}
#endif 
#ifdef SPI4
// @brief 引脚复用为 SPI4
int32_t drv_pin_af_spi4(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI4_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI4_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI4_MISO_AF(pin_miso));
    return 0;
}
#endif 
#ifdef SPI5
// @brief 引脚复用为 SPI5
int32_t drv_pin_af_spi5(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI5_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI5_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI5_MISO_AF(pin_miso));
    return 0;
}
#endif 
#ifdef SPI6
// @brief 引脚复用为 SPI6
int32_t drv_pin_af_spi6(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    drv_pin_af_pp_set(pin_sck, LL_GPIO_PULL_NO, HTD_SPI6_SCK_AF(pin_sck));
    drv_pin_af_pp_set(pin_mosi, LL_GPIO_PULL_NO, HTD_SPI6_MOSI_AF(pin_mosi));
    drv_pin_af_pp_set(pin_miso, LL_GPIO_PULL_NO, HTD_SPI6_MISO_AF(pin_miso));
    return 0;
}
#endif 



//////////////////////////////////////////////////////////////////////
#ifdef UART1
// @brief 引脚复用为 uart1
int32_t drv_pin_af_uart1(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART1_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART1_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART2
// @brief 引脚复用为 uart2
int32_t drv_pin_af_uart2(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART2_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART2_RX_AF(pin_tx));
    return 0;
}
#endif 
#ifdef UART3
// @brief 引脚复用为 uart3
int32_t drv_pin_af_uart3(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART3_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART3_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART4
// @brief 引脚复用为 uart4
int32_t drv_pin_af_uart4(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART4_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART4_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART5
// @brief 引脚复用为 uart5
int32_t drv_pin_af_uart5(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART5_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART5_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART6
// @brief 引脚复用为 uart6
int32_t drv_pin_af_uart6(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART6_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART6_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART7
// @brief 引脚复用为 uart7
int32_t drv_pin_af_uart7(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART7_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART7_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART8
// @brief 引脚复用为 uart8
int32_t drv_pin_af_uart8(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART8_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART8_RX_AF(pin_tx));
    return 0;
}
#endif
#ifdef UART9
// @brief 引脚复用为 uart9
int32_t drv_pin_af_uart9(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    drv_pin_af_pp_set(pin_tx, LL_GPIO_PULL_NO, HTD_UART9_TX_AF(pin_tx));
    drv_pin_af_pp_set(pin_rx, LL_GPIO_PULL_NO, HTD_UART9_RX_AF(pin_tx));
    return 0;
}
#endif




