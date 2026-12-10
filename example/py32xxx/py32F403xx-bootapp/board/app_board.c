#define DEBUG_LVL           4
#define DEBUG_TAG           "board"
#include "app_board.h"
#include "htd_device.h"
#include "htd_components.h"



//////////////////////////////////////////////////////////////////////
#if defined(HTD_TASK_NONOS)
// @brief 获取系统时间，单位毫秒
uint32_t htd_time_ms_get(void)
{
    return htd_pm_cpu_time_ms_get();
}
#endif /*defined(HTD_USING_NONOS)*/


#if defined(HTD_BOOTLOADER_ENABLE) && 1
HTD_SECTION(".firmware_header") const bootloader_firmware_header_t m_header = {
    .head = {
        .magic = HTD_BOOTLOADER_MAGIC,
        .verify_code = {0},                                         // 需要脚本修改
        .fw_size = sizeof(bootloader_firmware_header_t) + 1024*1024,      // 需要脚本修改
        .fw_hdr_size = sizeof(bootloader_firmware_header_t),
        .update_type = BOOTLOADER_UPDATE_TYPE_FULL,
        .ver_major = VERSION_MAJOR,
        .ver_minor = VERSION_MINOR,
        .ver_revision = VERSION_REVISION,
        .ver_reserve = VERSION_BUILDNUM,
    },
    .fw_run_addr = 0xffffffff,
};
#endif



//////////////////////////////////////////////////////////////////////
// @brief 断言失败回调
void htd_assert_failed(const char* file, uint32_t line)
{
    while (1) {
        print_error("assert: file=%s, line=%d", file, line);
        htd_sleep_ms(1000);
    }
}

// @brief 配置系统时钟
void SystemClock_Config(void)
{
    // 打开 PWR 时钟
    __HAL_RCC_PWR_CLK_ENABLE();
    // 跑最高主频，必须 PWR_REGULATOR_VOLTAGE_SCALE1
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    // 使能
    NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_0);
    
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
#if defined(BSP_CLOCK_USE_XTAL32768)
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSE|RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.LSEState = RCC_LSE_ON;
    RCC_OscInitStruct.LSEDriver = RCC_LSEDRIVE_HIGH;
#else
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI|RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.LSIState = RCC_LSI_ON;
#endif
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSEFreq = RCC_HSE_16_32MHz;
    // 24M 晶振，144M 主频 
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL6;
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
        Error_Handler();
    }

    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    // APB1 最高时钟频率为 72M
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2; 
    // APB2 最高时钟频率为 144M
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) {
        Error_Handler();
    }

    // 使能指令预取功能
    //FLASH->ACR |= (1 << 4); // PRFTEN 位是 bit4
    //FLASH->ACR |= (1 << 5); // ICEN 位是 bit5
    //FLASH->ACR |= (1 << 6); // DCEN 位是 bit6
}

// @brief 初始化内存堆
static void app_heap_init(void)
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
    // 初始化hal库
    HAL_Init();
#if 1
    // 初始化时钟
    SystemClock_Config();
    // 内存 heap 初始化
    app_heap_init();
    // 初始化控制台, 该函数执行之后就可以打印了
    app_console_init();
    // 初始化RTC
    //htd_rtc_init(0xffffffff);
    // 初始化电源管理
    //htd_pm_init(SystemCoreClockUpdate);
    //htd_pm_init(NULL);
    // 初始化看门狗
    //htd_wdt_init();
    // 初始化任务调度器
    //htd_task_sch_init(5);
    // 初始化设备
    htd_dev_init();
    // 初始化分区表
    htd_partition_init();
    // 控制台开始接收数据
    //app_console_read_start();
#endif
    

#if defined(HTD_BOOTLOADER_ENABLE)
    //bootloader_state_update_in_application(BOOTLOADER_UPDATE_TYPE_NONE, BOOTLOADER_STATE_IMAGE_OK);
#endif /*#if defined(HTD_BOOT_ENABLE)*/
}

