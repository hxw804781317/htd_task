#define DEBUG_LVL           4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG           "drv.rng"
#include "htd_device.h"
#include "nrf.h"
#include "nrf_drv_rng.h"


#if defined(BSP_USING_RNG) && 1
//////////////////////////////////////////////////////////////////////
// @brief 初始化随机值生成器
uint32_t htd_rng_seed_get(void)
{
    // 初始化随机值生成模块
    int32_t ret_code = nrf_drv_rng_init(NULL);
    APP_ERROR_CHECK(ret_code);
    htd_delay_ms(2);

    // 等待随机值生成
    uint8_t available = 0;
    while (available < 2) {
        nrf_drv_rng_bytes_available(&available);
        htd_delay_us(20);
    }
    // 获取随机值
    uint8_t buff[4] = {97, 11, 67, 83};
    ret_code = nrf_drv_rng_rand(buff, 2);
    APP_ERROR_CHECK(ret_code);
    // 去初始化随机值生成模块
    nrf_drv_rng_uninit();
    // 设置软件随机种子
    return decode_uint32(buff);
}
#endif /*BSP_USING_RNG*/

