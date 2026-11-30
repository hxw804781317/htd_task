//#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "drv.gpio"
#include "htd_device.h"
#include "htd_drv_common.h"
#include <nrf_gpio.h>
#include <nrfx_gpiote.h>



// @brief 控制引脚电平
void htd_pin_write(pin_num_t pin_num, uint8_t value)
{
    nrf_gpio_pin_write(pin_num, value);
}

// @brief 控制引脚电平反转
void htd_pin_toggle(pin_num_t pin_num)
{
    nrf_gpio_pin_toggle(pin_num);
}

// @brief 读取引脚电平
uint32_t htd_pin_read(pin_num_t pin_num)
{
    return nrf_gpio_pin_read(pin_num);
}

// @brief 配置为推挽输出模式
void htd_pin_output_pp_set(pin_num_t pin_num)
{
    nrf_gpio_cfg_output(pin_num);
}

// @brief 配置为开漏输出
// @node: 开漏输出不能输出高电平，只能输出低电平，高电平由外部上拉电阻决定
//        输出高电平时，实际是断开模式
void htd_pin_output_od_set(pin_num_t pin_num)
{
    nrf_gpio_cfg(pin_num, 
        NRF_GPIO_PIN_DIR_OUTPUT,        // 方向为输出
        NRF_GPIO_PIN_INPUT_DISCONNECT,  // 输入断开
        NRF_GPIO_PIN_PULLUP,            // 内部上拉
        NRF_GPIO_PIN_S0D1,              // 控制引脚为开漏输出
        NRF_GPIO_PIN_NOSENSE);          // 无感应模式
}

// @brief 配置为复用开漏
void htd_pin_afi2c_set(pin_num_t pin_num)
{
    nrf_gpio_cfg(pin_num, 
        NRF_GPIO_PIN_DIR_OUTPUT,        // 方向为输出
        NRF_GPIO_PIN_INPUT_CONNECT,     // 输入连接，可以读取外部电平
        NRF_GPIO_PIN_NOPULL,            // 外部上拉
        NRF_GPIO_PIN_S0D1,              // 控制引脚为开漏输出
        NRF_GPIO_PIN_NOSENSE);          // 无感应模式
}

// @brief 配置为浮空输入
void htd_pin_input_set(pin_num_t pin_num, htd_pin_pull_t pin_pull)
{
    if (pin_pull == HTD_PIN_PULLUP) {
        nrf_gpio_cfg_input(pin_num, NRF_GPIO_PIN_PULLUP);
    } else if (pin_pull == HTD_PIN_PULLDOWN) {
        nrf_gpio_cfg_input(pin_num, NRF_GPIO_PIN_PULLDOWN);
    } else {
        nrf_gpio_cfg_input(pin_num, NRF_GPIO_PIN_NOPULL);
    }
}

// @brief 配置引脚为高阻态模式(方向为输入，缓冲要断开，上下拉全关)
void htd_pin_hiz_set(pin_num_t pin_num)
{
    nrf_gpio_cfg_default(pin_num);
}

// @brief 设置引脚方向
void htd_pin_dir_set(pin_num_t pin_num, htd_pin_dir_t pin_dir)
{
    uint32_t temp = pin_num;
    NRF_GPIO_Type * reg = nrf_gpio_pin_port_decode(&temp);
    if (pin_dir == HTD_PIN_DIR_INPUT) {
        reg->DIRCLR = (1UL << temp);
    } else {
        reg->DIRSET = (1UL << temp);
    }
}

// @brief 中断句柄
static void pin_irq_handle(nrfx_gpiote_pin_t pin_num, nrf_gpiote_polarity_t action)
{
    const pin_int_cb_t* pin_int = htd_pin_int_func_find(pin_num);
    if (pin_int == NULL) {
        print_error("can't find register int pin. pin_num=%d", pin_num);
        return;
    }
    print_debug("pin int: %d->%d, int_func=%p", pin_num, pin_int->pin_num, pin_int->int_func);
    pin_int->int_func();
}

// @brief 配置为中断引脚
int32_t htd_pin_int_set(pin_num_t pin_num, pin_int_mode_t mode, uint8_t enabled)
{
    int32_t err_code;
    if (mode == HTD_PIN_INT_RISING) {
        nrfx_gpiote_in_config_t gpio_in_config = NRFX_GPIOTE_CONFIG_IN_SENSE_LOTOHI(true);
        gpio_in_config.pull = NRF_GPIO_PIN_PULLDOWN;
        err_code = nrfx_gpiote_in_init(pin_num, &gpio_in_config, pin_irq_handle);
        
    } else if(mode == HTD_PIN_INT_FALLING) {
        nrfx_gpiote_in_config_t gpio_in_config = NRFX_GPIOTE_CONFIG_IN_SENSE_HITOLO(true);
        gpio_in_config.pull = NRF_GPIO_PIN_PULLUP;
        err_code = nrfx_gpiote_in_init(pin_num, &gpio_in_config, pin_irq_handle);
        
    } else if (mode == HTD_PIN_INT_RISING_FALLING) {
        nrfx_gpiote_in_config_t gpio_in_config = NRFX_GPIOTE_CONFIG_IN_SENSE_TOGGLE(true);
        gpio_in_config.pull = NRF_GPIO_PIN_PULLUP;
        err_code = nrfx_gpiote_in_init(pin_num, &gpio_in_config, pin_irq_handle);
        
    } else {
        ASSERT(0);
    }
    nrfx_gpiote_in_event_enable(pin_num, enabled);
    return err_code;
}

// @brief 配置引脚为唤醒引脚
// @param wake_up_level 高电平唤醒还是低电平唤醒
// @param enable 是否使能唤醒功能
void htd_pin_wake_up_set(pin_num_t pin_num, uint8_t wake_up_level, bool enable)
{
    if (enable) {
        nrf_gpio_cfg_sense_set(pin_num, (wake_up_level ? NRF_GPIO_PIN_SENSE_HIGH : NRF_GPIO_PIN_SENSE_LOW));
    } else {
        nrf_gpio_cfg_sense_set(pin_num, NRF_GPIO_PIN_NOSENSE);
    }
}


#if defined(S140)
// @brief 控制引脚输出电压
// UICR_REGOUT0_VOUT_1V8 ~ UICR_REGOUT0_VOUT_3V3
void htd_gpio_output_voltage_set(uint8_t v)
{
    if ((NRF_UICR->REGOUT0 & UICR_REGOUT0_VOUT_Msk) != (v << UICR_REGOUT0_VOUT_Pos)) {
        // 使能对 NVMC (非易失性存储器控制器) 的写操作
        NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Wen << NVMC_CONFIG_WEN_Pos;
        while (NRF_NVMC->READY == NVMC_READY_READY_Busy){}
        // 写入新的电压配置到 UICR 寄存器
        NRF_UICR->REGOUT0 = (NRF_UICR->REGOUT0 & ~((uint32_t)UICR_REGOUT0_VOUT_Msk)) |
                            (v << UICR_REGOUT0_VOUT_Pos);
        while (NRF_NVMC->READY == NVMC_READY_READY_Busy){}
        // 恢复 NVMC 为只读模式
        NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Ren << NVMC_CONFIG_WEN_Pos;
        while (NRF_NVMC->READY == NVMC_READY_READY_Busy){}
        // 执行系统复位，使新配置生效
        htd_pm_reboot();
    }
}
#endif

// @brief 初始化，使能所有引脚时钟
int drv_pin_init(void)
{
    int32_t err_code = nrfx_gpiote_init();
    if (err_code != 0) {
        print_error("gpio init failed. err_code=%d", err_code);
    }
    return err_code;
}
DEVICE_INIT_FUNC_REGISTER(drv_pin_init);


