// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.gpio"
#include "htd_drv_common.h"
#include "htd_drv_gpio.h"
#include "htd_device.h"


//////////////////////////////////////////////////////////////////////
#if defined(GPIOI)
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
    #error Unsupported GD32 GPIO peripheral.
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


const char* const m_gpio_name_table[] = {"GPIOA", "GPIOB", "GPIOC", "GPIOD", "GPIOE", "GPIOF", "GPIOG", "GPIOH", "GPIOI"};
static uint32_t const GPIO_PORT_TABLE[] = {H_GPIOA, H_GPIOB, H_GPIOC, H_GPIOD, H_GPIOE, H_GPIOF, H_GPIOG, H_GPIOH, H_GPIOI};
#define PIN_PORT_IDX(pin_num)           ((uint8_t)(((pin_num) >> 4) & 0x0Fu))
#define PIN_IDX(pin)                    ((uint8_t)((pin)&0x0Fu))
#define GD_GPIO_PORT(pin_num)           GPIO_PORT_TABLE[PIN_PORT_IDX(pin_num)]
#define GD_GPIO_PIN(pin_num)            ((uint16_t)(1u << PIN_IDX(pin_num)))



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


// @brief 控制引脚电平
void htd_pin_write(pin_num_t pin_num, uint8_t val)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
    if (val) {
        gpio_bit_set(gpio_port, gpio_pin);
    } else {
        gpio_bit_reset(gpio_port, gpio_pin);
    }
}

// @brief 控制引脚电平反转
void htd_pin_toggle(pin_num_t pin_num)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
    if (gpio_output_bit_get(gpio_port, gpio_pin)) {
        gpio_bit_reset(gpio_port, gpio_pin);
    } else {
        gpio_bit_set(gpio_port, gpio_pin);
    }
}

// @brief 读取引脚电平
uint32_t htd_pin_read(pin_num_t pin_num)
{
    ASSERT(PIN_PORT_IDX(pin_num) < GPIO_PORT_IDX_MAX);
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
    return gpio_input_bit_get(gpio_port, gpio_pin);
}

// @brief 配置为推挽输出模式
void htd_pin_output_pp_set(pin_num_t pin_num)
{
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
#if defined(GPIO_OMODE)
    gpio_mode_set(gpio_port, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#else
    gpio_init(gpio_port, GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
}

// @brief 配置为开漏输出模式
void htd_pin_output_od_set(pin_num_t pin_num)
{
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
#if defined(GPIO_OMODE)
    gpio_mode_set(gpio_port, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_OD, GPIO_OSPEED_50MHZ, gpio_pin);
#else
    gpio_init(gpio_port, GPIO_MODE_OUT_OD, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
}

// @brief 配置为复用I2C开漏
void htd_pin_afi2c_set(pin_num_t pin_num)
{
    // 开漏输出 + 上拉打开
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);

#if defined(GPIO_OMODE)
    gpio_mode_set(gpio_port, GPIO_MODE_OUTPUT, GPIO_PUPD_PULLUP, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_OD, GPIO_OSPEED_2MHZ, gpio_pin);
#else
    gpio_init(gpio_port, GPIO_MODE_OUT_OD, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_bit_set(gpio_port, gpio_pin);
#endif
}

// @brief 配置为输入
void htd_pin_input_set(pin_num_t pin_num, htd_pin_pull_t pin_pull)
{
    uint32_t mode;
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
    
#if defined(GPIO_OMODE)
    if (pin_pull == HTD_PIN_NOPULL) {
        mode = GPIO_PUPD_NONE;
    } else if (pin_pull == HTD_PIN_PULLDOWN) {
        mode = GPIO_PUPD_PULLDOWN;
    } else {
        mode = GPIO_PUPD_PULLUP;
    }
    gpio_mode_set(gpio_port, GPIO_MODE_INPUT, mode, gpio_pin);
#else
    if (pin_pull == HTD_PIN_NOPULL) {
        mode = GPIO_MODE_IN_FLOATING;
    } else if (pin_pull == HTD_PIN_PULLDOWN) {
        mode = GPIO_MODE_IPD;
    } else {
        mode = GPIO_MODE_IPU;
    }
    gpio_init(gpio_port, mode, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
}

// @brief 设置为模拟输入
void htd_pin_input_analog_set(pin_num_t pin_num)
{
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);

#if defined(GPIO_OMODE)
    gpio_mode_set(gpio_port, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, gpio_pin);
#else
    gpio_init(gpio_port, GPIO_MODE_AIN, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
}

// @brief 配置引脚为高阻态模式(方向设为入，缓冲要断开，上下拉全关), 一般选择模拟输入作为高阻态
void htd_pin_hiz_set(pin_num_t pin_num)
{
    htd_pin_input_analog_set(pin_num);
}

// @brief 使能引脚中断
static void drv_pin_irq_enable(uint32_t pin_idx)
{
    IRQn_Type IRQ_type = m_pin_int_type_table[pin_idx];
    __SET_BIT(m_pin_int_type_mask, pin_idx);
    nvic_irq_enable(IRQ_type, 3, 10);
}

// @brief 禁用引脚中断
static void drv_pin_irq_disable(uint32_t pin_idx, uint8_t pin_mask)
{
    IRQn_Type IRQ_type = m_pin_int_type_table[pin_idx];
    __CLR_BIT(m_pin_int_type_mask, pin_idx);
    if ((pin_idx >= 5) && (pin_idx <= 9)) {
        if (!(m_pin_int_type_mask & (GPIO_PIN_5|GPIO_PIN_6|GPIO_PIN_7|GPIO_PIN_8|GPIO_PIN_9))) {
            if (pin_mask == 0) {
                nvic_irq_disable(IRQ_type);
            }
        }
    } else if ((pin_idx >= 10) && (pin_idx <= 15)) {
        if (!(m_pin_int_type_mask & (GPIO_PIN_10|GPIO_PIN_11|GPIO_PIN_12|GPIO_PIN_13|GPIO_PIN_14|GPIO_PIN_15))) {
            if (pin_mask == 0) {
                nvic_irq_disable(IRQ_type);
            }
        }
    } else {
        if (pin_mask == 0) {
            nvic_irq_disable(IRQ_type);
        }
    }
}

// @brief 配置为中断引脚
int32_t htd_pin_int_set(pin_num_t pin_num, pin_int_mode_t mode, uint8_t is_enable)
{
    uint32_t gpio_pin = GD_GPIO_PIN(pin_num);
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);

    // 配置引脚
#if defined(GPIO_OMODE)
    exti_trig_type_enum trig_type;
    if (mode == HTD_PIN_INT_RISING) {
        trig_type = EXTI_TRIG_RISING;
        gpio_mode_set(gpio_port, GPIO_MODE_INPUT, GPIO_PUPD_PULLDOWN, gpio_pin);
    } else if (mode == HTD_PIN_INT_FALLING) {
        trig_type = EXTI_TRIG_FALLING;
        gpio_mode_set(gpio_port, GPIO_MODE_INPUT, GPIO_PUPD_PULLUP, gpio_pin);
    } else {
        trig_type = EXTI_TRIG_BOTH;
        gpio_mode_set(gpio_port, GPIO_MODE_INPUT, GPIO_PUPD_NONE, gpio_pin);
    }
    uint32_t pin_idx = PIN_IDX(pin_num);
    uint32_t port_idx = PIN_PORT_IDX(pin_num);
    ASSERT(port_idx < GPIO_PORT_IDX_MAX);
    if (is_enable) {
        // 配置中断优先级和使能中断
        drv_pin_irq_enable(pin_idx);
        syscfg_exti_line_config(port_idx, pin_idx);
        exti_init((exti_line_enum)gpio_pin, EXTI_INTERRUPT, trig_type);
        exti_interrupt_flag_clear((exti_line_enum)gpio_pin);
        __SET_BIT(m_pin_channel_mask[pin_idx], port_idx);
    } else {
        // 关闭对应的中断
        __CLR_BIT(m_pin_channel_mask[pin_idx], port_idx);
        drv_pin_irq_disable(pin_idx, m_pin_channel_mask[pin_idx]);
    }
#else
    exti_trig_type_enum trig_type;
    if (mode == HTD_PIN_INT_RISING) {
        trig_type = EXTI_TRIG_RISING;
        gpio_init(gpio_port, GPIO_MODE_IPD, GPIO_OSPEED_50MHZ, gpio_pin);
    } else if (mode == HTD_PIN_INT_FALLING) {
        trig_type = EXTI_TRIG_FALLING;
        gpio_init(gpio_port, GPIO_MODE_IPU, GPIO_OSPEED_50MHZ, gpio_pin);
    } else {
        trig_type = EXTI_TRIG_BOTH;
        gpio_init(gpio_port, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, gpio_pin);
    }

    uint32_t pin_idx = PIN_IDX(pin_num);
    uint32_t port_idx = PIN_PORT_IDX(pin_num);
    ASSERT(port_idx < GPIO_PORT_IDX_MAX);
    if (is_enable) {
        // 配置中断优先级和使能中断
        drv_pin_irq_enable(pin_idx);
        gpio_exti_source_select(port_idx, pin_idx);
        exti_init((exti_line_enum)gpio_pin, EXTI_INTERRUPT, trig_type);
        exti_interrupt_flag_clear((exti_line_enum)gpio_pin);
        __SET_BIT(m_pin_channel_mask[pin_idx], port_idx);
    } else {
        // 关闭对应的中断
        __CLR_BIT(m_pin_channel_mask[pin_idx], port_idx);
        drv_pin_irq_disable(pin_idx, m_pin_channel_mask[pin_idx]);
    }
#endif
    return 0;
}

// @brief 获取引脚模式值
static uint8_t drv_pin_mode_val_get(uint32_t gpio_port, uint32_t pin_idx)
{
#if defined(GPIO_OMODE)
    uint32_t mode_reg = GPIO_CTL(gpio_port);
    uint32_t mode = (mode_reg >> (pin_idx * 2)) & 0x3;
    return mode;
#else
    uint32_t regval;
    uint32_t shift;
    if (pin_idx < 8) {
        regval = GPIO_CTL0(gpio_port);
        shift = pin_idx * 4;                // Pin0~7 对应 bit0~31
    } else {
        regval = GPIO_CTL1(gpio_port);
        shift = (pin_idx - 8) * 4;          // Pin8 对应 CTL1 的 bit0~3
    }
    regval >>= shift;
    return regval & 0x0f;
#endif
}

// @brief 判断引脚是否为输入引脚
static bool drv_pin_is_input(uint32_t gpio_port, uint32_t pin_idx)
{
    uint8_t mode = drv_pin_mode_val_get(gpio_port, pin_idx);
    mode &= 0x03;
    if (mode == 0) {
        return true;
    }
    return false;
}

// @brief 读取上下拉状态
static uint8_t drv_pin_pupd_get(uint32_t gpio_port, uint32_t pin_idx)
{
#if defined(GPIO_OMODE)
    uint32_t pupd_reg = GPIO_PUD(gpio_port);
    uint32_t pupd = (pupd_reg >> (pin_idx * 2)) & 0x3;
    if (pupd == 0) {
        return HTD_PIN_NOPULL;
    } else if (pupd == 1) {
        return HTD_PIN_PULLUP;
    } else {
        return HTD_PIN_PULLDOWN;
    }
#else
    uint8_t mode = drv_pin_mode_val_get(gpio_port, pin_idx);
    mode >>= 2;
    mode &= 0x03;
    if (mode == 0) {  // 浮空输入
        return HTD_PIN_NOPULL;
    } else if (mode == 1) {
        uint32_t pupd = GPIO_ISTAT(gpio_port);
        uint8_t pupd_val = (pupd >> (pin_idx*2)) & 0x03;
        if (pupd_val == 1) {
            return HTD_PIN_PULLDOWN;
        } else {
            return HTD_PIN_PULLUP;
        }
    } else {
        return 0xff;
    }
#endif
}

// @brief 获取输出类型(0:推挽输出, 1:开漏输出；2:复用推挽；3:复用开漏)
static uint8_t drv_pin_output_type_get(uint32_t gpio_port, uint32_t pin_idx)
{
#if defined(GPIO_OMODE)
    uint32_t otype_reg;
    uint32_t mode = drv_pin_mode_val_get(gpio_port, pin_idx);
    if (mode == GPIO_MODE_OUTPUT) {
        otype_reg = GPIO_OMODE(gpio_port);
        if (otype_reg & (1 << pin_idx)) {
            return 1;   // 开漏输出
        }
        return 0;       // 推挽输出
    }
    if (mode == GPIO_MODE_AF) {
        otype_reg = GPIO_OMODE(gpio_port);
        if (otype_reg & (1 << pin_idx)) {
            return 3;   // 复用开漏
        }
        return 2;       // 复用推挽
    }
    print_error("unknown output type.");
    return 0;           // 推挽输出
#else
    uint8_t mode = drv_pin_mode_val_get(gpio_port, pin_idx);
    mode >>= 2;
    mode &= 0x03;
    return mode;
#endif
}

// @brief 设置引脚方向
void htd_pin_dir_set(pin_num_t pin_num, htd_pin_dir_t pin_dir)
{
    uint32_t gpio_port = GD_GPIO_PORT(pin_num);

#if defined(GPIO_OMODE)
    uint32_t pin_idx = PIN_IDX(pin_num);
    uint32_t ctl = GPIO_CTL(gpio_port);
    ctl &= ~ GPIO_MODE_MASK(pin_idx);
    if (pin_dir == HTD_PIN_DIR_INPUT) {
        ctl |= GPIO_MODE_SET(pin_idx, GPIO_MODE_INPUT);
    } else {
        ctl |= GPIO_MODE_SET(pin_idx, GPIO_MODE_OUTPUT);
    }
    GPIO_CTL(gpio_port) = ctl;
#else
    uint32_t pin_idx = PIN_IDX(pin_num);
    uint8_t mode = drv_pin_mode_val_get(gpio_port, pin_idx);
    if (pin_dir == HTD_PIN_DIR_OUTPUT) {
        if ((mode & 0x03) == 0) {
            mode |= 0x03;       // 输出，速率50M
        }
    } else {
        if (mode & 0x03) {      // 输入
            mode &= ~0x03;
        }
    }
    // 写入新的值
    uint32_t regval;
    if (pin_idx < 8) {
        regval = GPIO_CTL0(gpio_port);
        regval &= ~(GPIO_MODE_MASK(pin_idx));
        regval |= GPIO_MODE_SET(pin_idx, mode);
        GPIO_CTL0(gpio_port) = regval;
    } else {
        regval = GPIO_CTL1(gpio_port);
        regval &= ~(GPIO_MODE_MASK(pin_idx));
        regval |= GPIO_MODE_SET(pin_idx, mode);
        GPIO_CTL1(gpio_port) = regval;
    }
#endif
}

// @brief 显示某个引脚的寄存器信息
void htd_pin_info_show(pin_num_t pin_num)
{
#if defined(DEBUG_LVL) && (DEBUG_LVL == 4)
    uint32_t port = GD_GPIO_PORT(pin_num);
    uint32_t pin_idx = PIN_IDX(pin_num);
    uint32_t port_idx = PIN_PORT_IDX(pin_num);
    print_debug("Pin: %s%d", m_gpio_name_table[port_idx], pin_idx);
    
    // MODE: 0(输入模式), 1(输出模式), 2(复用模式), 3(模拟模式)
    if (drv_pin_is_input(port, pin_idx)) {
        uint8_t pupd = drv_pin_pupd_get(port, pin_idx);
        if (pupd == HTD_PIN_NOPULL) {
            print_debug("Input mode: Pull-No");
        } else if (pupd == HTD_PIN_PULLDOWN) { 
            print_debug("Input mode: Pull-Down");
        } else if (pupd == HTD_PIN_PULLUP) {
            print_debug("Input mode: Pull-Up");
        } else {  // 模拟输入
            print_debug("Input mode: Anolog");
        }
    } else {
        uint8_t output_type = drv_pin_output_type_get(port, pin_idx);
        if (output_type == 0) {         // 推挽输出
            print_debug("Output mode: Push-Pull");
        } else if (output_type == 1) {  // 开漏输出
            print_debug("Output mode: Open-Drain");
        } else if (output_type == 2) {
            print_debug("AF Output PP mode");
        } else {
            print_debug("AF Output OD mode");
        }
    }
#endif 
}

// @brief 初始化，使能所有引脚时钟
int drv_pin_init(void)
{
    memset(m_pin_channel_mask, 0, sizeof(m_pin_channel_mask));
#ifdef GPIOA
    rcu_periph_clock_enable(RCU_GPIOA);
#endif
#ifdef GPIOB
    rcu_periph_clock_enable(RCU_GPIOB);
#endif
#ifdef GPIOC
    rcu_periph_clock_enable(RCU_GPIOC);
#endif
#ifdef GPIOD
    rcu_periph_clock_enable(RCU_GPIOD);
#endif
#ifdef GPIOE
   rcu_periph_clock_enable(RCU_GPIOE);
#endif
#ifdef GPIOF
    rcu_periph_clock_enable(RCU_GPIOF);
#endif
#ifdef GPIOG
    rcu_periph_clock_enable(RCU_GPIOG);
#endif
#ifdef GPIOH
    rcu_periph_clock_enable(RCU_GPIOH);
#endif
#ifdef GPIOI
    rcu_periph_clock_enable(RCU_GPIOI);
#endif
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_pin_init);

// @brief 中断回调
void drv_pin_int_handle(uint8_t pin_idx)
{
    exti_line_enum exti_line = (exti_line_enum)(1 << pin_idx);
    if (exti_interrupt_flag_get(exti_line)) {
        exti_interrupt_flag_clear(exti_line);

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

void EXTI0_IRQHandler(void){drv_pin_int_handle(0);}
void EXTI1_IRQHandler(void){drv_pin_int_handle(1);}
void EXTI2_IRQHandler(void){drv_pin_int_handle(2);}
void EXTI3_IRQHandler(void){drv_pin_int_handle(3);}
void EXTI4_IRQHandler(void){drv_pin_int_handle(4);}
void EXTI5_IRQHandler(void){drv_pin_int_handle(5);}
void EXTI6_IRQHandler(void){drv_pin_int_handle(6);}
void EXTI7_IRQHandler(void){drv_pin_int_handle(7);}
void EXTI8_IRQHandler(void){drv_pin_int_handle(8);}
void EXTI9_IRQHandler(void){drv_pin_int_handle(9);}
void EXTI10_IRQHandler(void){drv_pin_int_handle(10);}
void EXTI11_IRQHandler(void){drv_pin_int_handle(11);}
void EXTI12_IRQHandler(void){drv_pin_int_handle(12);}
void EXTI13_IRQHandler(void){drv_pin_int_handle(13);}
void EXTI14_IRQHandler(void){drv_pin_int_handle(14);}
void EXTI15_IRQHandler(void){drv_pin_int_handle(15);}

// @brief GPIO5~GPIO9 中断
void EXTI5_9_IRQHandler(void)
{
    if (exti_interrupt_flag_get(EXTI_5)) {
        EXTI5_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_6)) {
        EXTI6_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_7)) {
        EXTI7_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_8)) {
        EXTI8_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_9)) {
        EXTI9_IRQHandler();
    }
}
// @brief GPIO10~GPIO15 中断
void EXTI10_15_IRQHandler(void)
{
    if (exti_interrupt_flag_get(EXTI_10)) {
        EXTI10_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_11)) {
        EXTI11_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_12)) {
        EXTI12_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_13)) {
        EXTI13_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_14)) {
        EXTI14_IRQHandler();
    }
    if (exti_interrupt_flag_get(EXTI_15)) {
        EXTI15_IRQHandler();
    }
}






#if 1
//////////////////////////////////////////////////////////////////////
// @brief 引脚复用为 I2C
int32_t drv_pin_af_i2c(uint32_t af_i2c, pin_num_t pin_scl, pin_num_t pin_sda)
{
    uint32_t gpio_port, gpio_pin;
#if defined(GPIO_OMODE)
    gpio_port = GD_GPIO_PORT(pin_scl);
    gpio_pin = GD_GPIO_PIN(pin_scl);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_OD, GPIO_OSPEED_25MHZ, gpio_pin);
    gpio_af_set(gpio_port, af_i2c, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_sda);
    gpio_pin = GD_GPIO_PIN(pin_sda);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_OD, GPIO_OSPEED_25MHZ, gpio_pin);
    gpio_af_set(gpio_port, af_i2c, gpio_pin);
#else
    rcu_periph_clock_enable(RCU_AF);
    gpio_port = GD_GPIO_PORT(pin_scl);
    gpio_pin = GD_GPIO_PIN(pin_scl);
    gpio_init(gpio_port, GPIO_MODE_AF_OD, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_sda);
    gpio_pin = GD_GPIO_PIN(pin_sda);
    gpio_init(gpio_port, GPIO_MODE_AF_OD, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
    return 0;
}
// @brief 引脚复用为 I2C0
int32_t drv_pin_af_i2c0(pin_num_t pin_scl, pin_num_t pin_sda)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_i2c(GPIO_AF_4, pin_scl, pin_sda);
#else
    return drv_pin_af_i2c(GPIO_MODE_AF_OD, pin_scl, pin_sda);
#endif
}
// @brief 引脚复用为 I2C1
int32_t drv_pin_af_i2c1(pin_num_t pin_scl, pin_num_t pin_sda)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_i2c(GPIO_AF_4, pin_scl, pin_sda);
#else
    return drv_pin_af_i2c(GPIO_MODE_AF_OD, pin_scl, pin_sda);
#endif  
}
// @brief 引脚复用为 I2C2
int32_t drv_pin_af_i2c2(pin_num_t pin_scl, pin_num_t pin_sda)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_i2c(GPIO_AF_4, pin_scl, pin_sda);
#else
    return drv_pin_af_i2c(GPIO_MODE_AF_OD, pin_scl, pin_sda);
#endif  
}



//////////////////////////////////////////////////////////////////////
// @brief 引脚复用为 SPI
int32_t drv_pin_af_spi(uint32_t af_spi, pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
    uint32_t gpio_port, gpio_pin;
#if defined(GPIO_OMODE)
    gpio_port = GD_GPIO_PORT(pin_sck);
    gpio_pin = GD_GPIO_PIN(pin_sck);
    gpio_af_set(gpio_port, af_spi, gpio_pin);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_mosi);
    gpio_pin = GD_GPIO_PIN(pin_mosi);
    gpio_af_set(gpio_port, af_spi, gpio_pin);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_miso);
    gpio_pin = GD_GPIO_PIN(pin_miso);
    gpio_af_set(gpio_port, af_spi, gpio_pin);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#else
    rcu_periph_clock_enable(RCU_AF);
    gpio_port = GD_GPIO_PORT(pin_sck);
    gpio_pin = GD_GPIO_PIN(pin_sck);
    gpio_init(gpio_port, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_mosi);
    gpio_pin = GD_GPIO_PIN(pin_mosi);
    gpio_init(gpio_port, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_miso);
    gpio_pin = GD_GPIO_PIN(pin_miso);
    gpio_init(gpio_port, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
    return 0;
}

// @brief 引脚复用为 SPI0 
int32_t drv_pin_af_spi0(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_spi(GPIO_AF_5, pin_sck, pin_mosi, pin_miso);
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}
// @brief 引脚复用为 SPI1
int32_t drv_pin_af_spi1(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_spi(GPIO_AF_5, pin_sck, pin_mosi, pin_miso);
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}
// @brief 引脚复用为 SPI2
int32_t drv_pin_af_spi2(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F407XX)
    if (pin_sck == PIN_NUM_GET(B, 13) && pin_miso == PIN_NUM_GET(B, 14) && pin_mosi == PIN_NUM_GET(B, 15)) {
        return drv_pin_af_spi(GPIO_AF_5, pin_sck, pin_mosi, pin_miso);
    } else {
        return drv_pin_af_spi(GPIO_AF_6, pin_sck, pin_mosi, pin_miso);
    }
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}
// @brief 引脚复用为 SPI3
int32_t drv_pin_af_spi3(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_spi(GPIO_AF_6, pin_sck, pin_mosi, pin_miso);
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}
// @brief 引脚复用为 SPI4
int32_t drv_pin_af_spi4(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F4)
    return drv_pin_af_spi(GPIO_AF_6, pin_sck, pin_mosi, pin_miso);
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}
// @brief 引脚复用为 SPI5
int32_t drv_pin_af_spi5(pin_num_t pin_sck, pin_num_t pin_mosi, pin_num_t pin_miso)
{
#if defined(SOC_SERIES_GD32F4)
    return drv_pin_af_spi(GPIO_AF_6, pin_sck, pin_mosi, pin_miso);
#else
    return drv_pin_af_spi(GPIO_MODE_AF_PP, pin_sck, pin_mosi, pin_miso);
#endif
}



//////////////////////////////////////////////////////////////////////
// @brief 引脚复用为 uart
int32_t drv_pin_af_uart(uint32_t af_uart, pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
    uint32_t gpio_port, gpio_pin;
#if defined(GPIO_OMODE)
    gpio_port = GD_GPIO_PORT(pin_tx);
    gpio_pin = GD_GPIO_PIN(pin_tx);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_af_set(gpio_port, af_uart, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_rx);
    gpio_pin = GD_GPIO_PIN(pin_rx);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_af_set(gpio_port, af_uart, gpio_pin);
#else
    rcu_periph_clock_enable(RCU_AF);
    gpio_port = GD_GPIO_PORT(pin_tx);
    gpio_pin = GD_GPIO_PIN(pin_tx);
    gpio_init(gpio_port, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, gpio_pin);
    gpio_port = GD_GPIO_PORT(pin_rx);
    gpio_pin = GD_GPIO_PIN(pin_rx);
    gpio_init(gpio_port, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
    return 0;
}

// @brief 引脚复用为 uart0
int32_t drv_pin_af_uart0(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_7, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart1
int32_t drv_pin_af_uart1(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_7, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart2
int32_t drv_pin_af_uart2(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_7, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart3
int32_t drv_pin_af_uart3(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_8, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart4
int32_t drv_pin_af_uart4(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_8, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart5
int32_t drv_pin_af_uart5(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F407XX)
    return drv_pin_af_uart(GPIO_AF_8, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart6
int32_t drv_pin_af_uart6(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F4)
    return drv_pin_af_uart(GPIO_AF_8, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}
// @brief 引脚复用为 uart7
int32_t drv_pin_af_uart7(pin_num_t pin_tx, pin_num_t pin_rx, pin_num_t pin_rts, pin_num_t pin_cts)
{
#if defined(SOC_SERIES_GD32F4)
    return drv_pin_af_uart(GPIO_AF_8, pin_tx, pin_rx, pin_rts, pin_cts);
#else
    return drv_pin_af_uart(GPIO_MODE_AF_PP, pin_tx, pin_rx, pin_rts, pin_cts);
#endif
}

//////////////////////////////////////////////////////////////////////
// @brief 引脚复用为 PWM 输出
// @note  GD32 的输出极性由定时器 PWM0/PWM1 模式决定，引脚层不区分 polarity
int32_t drv_pin_af_pwm(pin_num_t pin_num, uint32_t af_pwm, uint8_t polarity)
{
    uint32_t gpio_port, gpio_pin;
    (void)polarity;
    gpio_port = GD_GPIO_PORT(pin_num);
    gpio_pin = GD_GPIO_PIN(pin_num);
#if defined(GPIO_OMODE)
    gpio_af_set(gpio_port, af_pwm, gpio_pin);
    gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_NONE, gpio_pin);
    gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#else
    (void)af_pwm;
    rcu_periph_clock_enable(RCU_AF);
    gpio_init(gpio_port, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
    return 0;
}

// @brief 引脚复用为单脉冲输出（与 PWM 同源，同一套复用配置）
int32_t drv_pin_af_occ(pin_num_t pin_num, uint32_t af_occ, uint8_t polarity)
{
    return drv_pin_af_pwm(pin_num, af_occ, polarity);
}

// @brief 引脚复用为 SDIO
// @note  d1..d3 传 PIN_NUM_INVALID 表示只使用 CMD/CLK/D0 的单线模式
int32_t drv_pin_af_sdio(pin_num_t pin_cmd, pin_num_t pin_clk, pin_num_t pin_d0,
                        pin_num_t pin_d1, pin_num_t pin_d2, pin_num_t pin_d3)
{
    pin_num_t pins[6];
    uint32_t gpio_port, gpio_pin;

    pins[0] = pin_cmd;
    pins[1] = pin_clk;
    pins[2] = pin_d0;
    pins[3] = pin_d1;
    pins[4] = pin_d2;
    pins[5] = pin_d3;

#if !defined(GPIO_OMODE)
    rcu_periph_clock_enable(RCU_AF);
#endif
    for (uint32_t i=0; i<ARRAY_COUNT(pins); ++i) {
        if (pins[i] == PIN_NUM_INVALID) {
            continue;
        }
        gpio_port = GD_GPIO_PORT(pins[i]);
        gpio_pin = GD_GPIO_PIN(pins[i]);
#if defined(GPIO_OMODE)
        gpio_af_set(gpio_port, GPIO_AF_12, gpio_pin);       // F4xx: SDIO 固定 AF12
        gpio_mode_set(gpio_port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, gpio_pin);
        gpio_output_options_set(gpio_port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#else
        gpio_init(gpio_port, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, gpio_pin);
#endif
    }
    return 0;
}

#endif
