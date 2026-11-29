#define DEBUG_LVL           4
#define DEBUG_TAG           "board"
#include "app_board.h"
#include "htd_device.h"
#include "htd_components.h"



//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_NONOS)
// @brief 获取系统时间，单位毫秒
uint32_t htd_time_ms_get(void)
{
    return htd_pm_cpu_time_ms_get();
}
#endif /*defined(HTD_USING_NONOS)*/


//////////////////////////////////////////////////////////////////////
// @brief 断言失败回调
void htd_assert_failed(const char* file, uint32_t line)
{
    while (1) {
        print_error("assert: file=%s, line=%d", file, line);
        htd_sleep_ms(1000);
    }
}

// @brief 初始化内存堆
static void app_memheap_init(void)
{
#if 0
    static uint8_t m_heap_memory[1024*10];      // 调试先用静态内存
    htd_memheap_dev_t* p_dev = htd_memheap_ff_init(m_heap_memory, sizeof(m_heap_memory));
    ASSERT(p_dev);
    int32_t ret = htd_memheap_sram_dev_add(p_dev);
    ASSERT(ret == 0);
#else
    htd_memheap_dev_t* p_dev;
    int32_t ret;
    uint32_t idx = 0;
    htd_ram_partition_t ram_partition;
    while (1) {
        if (htd_heap_partition_get(&ram_partition, 1, idx++) == 0) {
            break;
        }
        p_dev = htd_memheap_ff_init((void*)ram_partition.addr, ram_partition.size);
        ASSERT(p_dev);
        ret = htd_memheap_sram_dev_add(p_dev);
        ASSERT(ret == 0);
    }
#endif
}

// @brief 初始化板子
void app_board_init(void)
{
    // 初始化系统时间, 在调用 main 函数之前的 SystemInit 函数已经调用了该函数
    //system_clock_config();
    systick_config();
    // 内存 heap 初始化
    app_memheap_init();
#ifdef HTD_CONSOLE_ENABLE
    // 初始化控制台, 该函数执行之后就可以打印了
    app_console_init();
#endif
    // 初始化RTC
    htd_rtc_init(0xffffffff);
    // 清除所有开机
    rcu_all_reset_flag_clear();
    // 初始化电源管理
    //htd_pm_init(SystemCoreClockUpdate);
    htd_pm_init(NULL);
    // 初始化看门狗
    //htd_wdt_init();
    // 初始化任务调度器
    htd_task_sch_init(5);
    // 初始化设备
    htd_dev_init();
    // 控制台开始接收数据
    app_console_read_start();
}

