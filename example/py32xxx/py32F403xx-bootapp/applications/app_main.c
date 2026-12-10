#define DEBUG_LVL 4
#define DEBUG_TAG              "main"
#include "htd_device.h"
#include "htd_components.h"
#include "app_board.h"


//////////////////////////////////////////////////////////////////////
#if 0
    button0：PA3
    button1: PE2
    
    LED3: PD10
    LED4: PE15
#endif


//////////////////////////////////////////////////////////////////////
// @brief 模拟休眠函数
uint32_t app_sleep_func(uint32_t sleep_ms)
{
#if 1
    uint32_t diff_ms;
    uint32_t start_ms = htd_time_ms_get();
    // 判断打印日志是否已经传输完毕
    if (app_console_tx_flush(sleep_ms) > 0) {
        return 0;
    }
    diff_ms = htd_time_ms_diff(htd_time_ms_get(), start_ms);
    if (diff_ms >= sleep_ms) {
        return sleep_ms;
    }

    sleep_ms -= diff_ms;
    return htd_pm_run(sleep_ms);
#else
    return 0;
#endif
}

// @brief 
void app_led_blink(void)
{
    __HAL_RCC_GPIOD_CLK_ENABLE();
    pin_num_t led_pin = PIN_NUM_GET(D, 10);
    static uint8_t led_val = 0xff;
    if (led_val == 0xff) {
        htd_pin_output_pp_set(led_pin);
        led_val = 0;
    }
    htd_pin_write(led_pin, led_val);
    led_val = led_val ? 0 : 1;
}

// @brief 
void load_func_test(void* arg)
{
    print_warning("-->version: %02x.%02x.%02x.%02x", VERSION_MAJOR, VERSION_MINOR, VERSION_REVISION, VERSION_BUILDNUM);
    htd_task_load_timer_function(false, 1000, load_func_test, NULL);
    app_led_blink();
}

// @brief 主函数
int main(void)
{
    // 初始化板子
    app_board_init();
    
#if 1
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

    while (1) {
        app_led_blink();
        htd_delay_ms(1000);
        print_warning("-->version: %02x.%02x.%02x.%02x", VERSION_MAJOR, VERSION_MINOR, VERSION_REVISION, VERSION_BUILDNUM);
    }
    
    //htd_task_load_function(load_func_test, NULL);
    //htd_task_sch_loop(app_sleep_func);
    return 0;
}


