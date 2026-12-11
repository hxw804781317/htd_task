#define DEBUG_LVL 4
#define DEBUG_TAG              "main"
#include "htd_device.h"
#include "htd_components.h"
#include "app_board.h"


//////////////////////////////////////////////////////////////////////
// @brief 休眠
uint32_t app_sleep_func(uint32_t sleep_ms)
{
    return 0;
}

// @brief 重置bootloader环境
static void app_bootloader_jumpto(uint32_t app_addr)
{
    uint32_t app_msp = *(volatile uint32_t*)app_addr; 
    uint32_t jump_addr = *(volatile uint32_t *)(app_addr + 4);
    
    // 检查栈顶地址是否合法
    if ((app_msp & 0xFF000000) != 0x20000000) {
        print_error("msp failed. app_msp=0x%08x", app_msp);
        return;
    }
    // 检测 Thub 位, 最低bit必须为1
    if ((jump_addr & 1) == 0) {
        print_error("Thub failed. jump_addr=0x%08x", jump_addr);
        return;
    }
    print_warning("app_msp=0x%08X, reset_handler=0x%08X", app_msp, jump_addr);
    //htd_delay_ms(100);
    
#if 0
    // 关闭全局中断，避免跳转过程中被中断打断 
    __disable_irq();
#endif
#if 1
    // 关闭SysTick
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;
#endif
#if 1
    // 关闭所有外设中断
    for (int i = 0; i < ARRAY_COUNT(NVIC->ICER); i++) {
        NVIC->ICER[i] = 0xFFFFFFFF;  // 禁用中断
        NVIC->ICPR[i] = 0xFFFFFFFF;  // 清除挂起标志
    }
#endif
#if 1
    // 时钟必须重置
    CLEAR_BIT(RCC->CFGR, RCC_CFGR_SW);
    while (0 != READ_BIT(RCC->CFGR, RCC_CFGR_SWS));
    CLEAR_BIT(RCC->CR, RCC_CR_PLLON);
#endif
    
    // 跳转到对应的程序
    typedef void (*jump_func)(void);
    jump_func jump_app = (jump_func)(jump_addr);
    __set_MSP(app_msp);     // 设置APP栈指针
    jump_app();
    
    // 不会到这里
    while (1);
}

// @brief 闪灯提示
void app_led_blink(void)
{
    pin_num_t led_pin = PIN_NUM_GET(D, 10);
    static uint8_t led_val = 0xff;
    if (led_val == 0xff) {
        htd_pin_output_pp_set(led_pin);
        led_val = 0;
    }

    while (1) {
        htd_pin_write(led_pin, led_val);
        led_val = led_val ? 0 : 1;
        htd_delay_ms(1000);
    }
}

//////////////////////////////////////////////////////////////////////
// @brief 喂狗
void APP_WDG_Refresh(void)
{
    //软件必须以一定的时间间隔向该寄存器写入 0xAAAA，否则，当计数器计数到 0 时，看门狗会产生复位。
    WRITE_REG(IWDG->KR, 0x0000AAAAU);
}

// @brief 初始化看门狗
void APP_WDG_Init(void)
{
    if (FLASH_OPTR_IWDG_SW != READ_BIT(FLASH->OPTR, FLASH_OPTR_IWDG_SW)) {
        //将预分频器设置为最大值
        //写 IWDG_PR 寄存器，配置预分频值 111
        WRITE_REG(IWDG->KR, 0x00005555U);
        WRITE_REG(IWDG->PR, IWDG_PR_PR);
        WRITE_REG(IWDG->RLR, 0x00000FFFU);
    }
    APP_WDG_Refresh();
}



// @brief 主函数
int main(void)
{
    //APP_WDG_Init();
    // 初始化板子
    app_board_init();
    
#if 1
    uint32_t program_addr = 0;
    if (htd_bootloader_process(&program_addr)) {
        print_debug("program_addr=0x%08x", program_addr);
        htd_delay_ms(3000);
        // 设置栈指针和清理平台部分配置
        //app_bootloader_jumpto(program_addr);
    } 
#endif

#if defined(HTD_BOOTLOADER_SUPPORT_SERIAL) && defined(HTD_BOOTLOADER_SUPPORT_SERIAL_YMODEM)
    uint32_t err_code;
    while (1) {
        err_code = htd_bootloader_download_process();
        if (0 == err_code) {
            continue;
        } else if (1 == err_code) {
            htd_pm_reboot();
        } else {
            break;
        }
    }
#endif

    // 进入休眠
    while (1) {
        htd_delay_ms(1000);
    }
    return 0;
}


