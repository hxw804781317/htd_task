#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "drv.adc"
#include "htd_device.h"
#include "nrf52.h"
#include "nrf_drv_saadc.h"
#include "nrf_gpio.h"


#if defined(BSP_USING_ADC) && defined(BSP_USING_ADC1)
//////////////////////////////////////////////////////////////////////
enum {
    #if defined(BSP_USING_ADC1)
        ADC1_INDEX,
    #endif
    #if defined(BSP_USING_ADC2)
        ADC2_INDEX,
    #endif
    #if defined(BSP_USING_ADC3)
        ADC3_INDEX,
    #endif
        ADC_ENABLE_COUNT,
};

typedef struct {
    htd_adc_handle_t *who;
    uint32_t ch_user_flag;
} htd_adc_object_t;
static htd_adc_object_t m_adc_object[ADC_ENABLE_COUNT];
static const uint8_t m_adc_resolution[] = {8, 10, 12, 14};


// @brief 判断某个通道号是否已经使用
static bool adc_channel_is_used(htd_adc_object_t* p_object, uint8_t ch_num)
{
    return (p_object->ch_user_flag & (1<<ch_num)) ? true : false;
}

// @brief 设置使用通道号
static void adc_channel_used_set(htd_adc_object_t* p_object, uint8_t ch_num, uint8_t on_off)
{
    if (on_off) {
        p_object->ch_user_flag |= (1<<ch_num);
    } else {
        p_object->ch_user_flag &= ~(uint32_t)(1<<ch_num);
    }
}

// @brief 引脚转通道号
static uint8_t drv_adc_pin2channel(pin_num_t pin_num)
{
#if defined(SOC_NRF52832)
    // 通过引脚自动初始化通道号
    if (pin_num == 2) {
        return ADC_CH_00;
    } else if (pin_num == 3) {
        return ADC_CH_01;
    } else if (pin_num == 4) {
        return ADC_CH_02;
    } else if (pin_num == 5) {
        return ADC_CH_03;
    } else if (pin_num == 28) {
        return ADC_CH_04;
    } else if (pin_num == 29) {
        return ADC_CH_05;
    } else if (pin_num == 30) {
        return ADC_CH_06;
    } else if (pin_num == 31) {
        return ADC_CH_07;
    } else {
        return ADC_CH_00;
    }
#endif /*defined(SOC_NRF52832)*/
}

// @brief 获取ADC值
static int32_t drv_adc_value_get(htd_adc_handle_t* p_handle)
{
    int16_t val = 0;
    ret_code_t err_code;
    for (int i = 0; i < 3; i++) {
        err_code = nrf_drv_saadc_sample_convert(p_handle->channel, &val);
        if (err_code == NRF_ERROR_BUSY) {
            htd_delay_us(100);
            continue;
        }
        if (err_code == NRF_SUCCESS) {
            break;
        }
    }
    return val;
}

// @brief 
static void saadc_callback(nrfx_saadc_evt_t const *p_event) 
{
    print_warning("adc evt notify: type=%d", p_event->type);
    if (p_event->type == NRF_DRV_SAADC_EVT_LIMIT) {
        if (p_event->data.limit.limit_type == NRF_SAADC_LIMIT_LOW) {
            print_warning("---saadc low ev---");
        } else if (p_event->data.limit.limit_type == NRF_SAADC_LIMIT_HIGH) {
            print_warning("---saadc high ev---");
        }
    } else if (p_event->type == NRFX_SAADC_EVT_DONE) {
        
    }
}

// @brief 打开, 同个ADC可以有多个通道，可以允许多次打开，但同个ADC共享相同的配置
static int32_t adc_voltage_open(htd_adc_handle_t* p_handle, htd_adc_user_config_t* p_user)
{
    ASSERT(p_handle);
    ASSERT(p_user);

    // 通过引脚配置对应的通道号
    uint8_t channel = drv_adc_pin2channel(p_user->pin_num);
    nrf_saadc_channel_config_t adc_config = NRF_DRV_SAADC_DEFAULT_CHANNEL_CONFIG_SE(NRF_SAADC_INPUT_AIN0);
    adc_config.pin_p = (nrf_saadc_input_t)((uint32_t)NRF_SAADC_INPUT_AIN0 + channel);

    // 判断某个通道号是否已经使用
    htd_adc_object_t *p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    if (adc_channel_is_used(p_object, channel)) {
        print_error("adc channel is used. ch=%d, pin_num=%d", channel, p_user->pin_num);
        return (-ERROR_CODE_INVALID_STATE);
    }
    adc_channel_used_set(p_object, channel, true);
    p_handle->channel = channel;
    p_handle->resolution = SAADC_CONFIG_RESOLUTION * 2 + 8;
    p_handle->oversample = 1 << SAADC_CONFIG_OVERSAMPLE;
    
    // 初始化 ADC
    nrfx_saadc_config_t saadc_config = { 
        .resolution = (nrf_saadc_resolution_t)NRFX_SAADC_CONFIG_RESOLUTION, 
        .oversample = (nrf_saadc_oversample_t)NRFX_SAADC_CONFIG_OVERSAMPLE, 
        .interrupt_priority = NRFX_SAADC_CONFIG_IRQ_PRIORITY,
        .low_power_mode = NRFX_SAADC_CONFIG_LP_MODE
    };
    ret_code_t err_code = nrf_drv_saadc_init(&saadc_config, saadc_callback);
    APP_ERROR_CHECK(err_code);
    
    // 初始化 ADC 通道
    err_code = nrf_drv_saadc_channel_init(channel, &adc_config);
    APP_ERROR_CHECK(err_code);
    print_warning("adc open finish.");
    return 0;
}

// @brief 关闭
static int32_t adc_close_handle(htd_adc_handle_t* p_handle)
{
    //htd_adc_object_t *p_object = (htd_adc_object_t*)p_handle->p_dev->p_object;
    nrf_drv_saadc_channel_uninit(p_handle->channel);
    adc_channel_used_set(p_handle->channel, false);
    return 0;
}

#if 0
// @brief 获取芯片出厂校准后的内部参考电压 (mV)
// @return 参考电压值 (例如 1195 表示 1.195V)
static uint32_t drv_adc_reference_voltage_mv_get(void)
{
    // 读取 FICR 中的 VBG 校准值
    // 注意：不同系列的 nRF52 寄存器名称可能略有不同, nRF52832 使用 NRF_FICR->VBG
    uint32_t vbg_val = (uint32_t)NRF_FICR->VBG;
    
    // VBG 寄存器值的单位通常是 mV，具体需参考产品规格书 (PS)
    // 对于 nRF52832，VBG 寄存器直接存储了以 mV 为单位的电压值
    // 范围通常在 1100 ~ 1300 之间
    return vbg_val; 
}
#endif


// @brief ADC 控制
static int32_t adc_voltage_ctrl_handle(void* handle, htd_adc_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_adc_handle_t* p_handle = (htd_adc_handle_t*)handle;
    ASSERT(p_handle);
    switch (cmd) {
        case HTD_ADC_CMD_OPEN: {
            ASSERT(param_len == sizeof(htd_adc_user_config_t));
            return adc_voltage_open(p_handle, (htd_adc_user_config_t*)p_param);
        }
        case HTD_ADC_CMD_CLOSE: {
            return adc_close_handle(p_handle);
        }
        case HTD_ADC_CMD_ENABLE: 
        case HTD_ADC_CMD_DISABLE: {
            break;
        }
        case HTD_ADC_CMD_AWD_ENABLE: 
        case HTD_ADC_CMD_AWD_DISABLE: {
            break;
        }
        case HTD_ADC_CMD_VALTAGE_GET: {
            return drv_adc_value_get(p_handle);
        }
        case HTD_ADC_CMD_FAST_VAL_GET: {
            return drv_adc_value_get(p_handle);
        }
        case HTD_ADC_CMD_MV2ADC: {
            break;
        }
        default: {
            break;
        }
    }
    return 0;
}


//////////////////////////////////////////////////////////////////////
#if defined(BSP_USING_ADC1)
    HTD_DEV_REGISTER(adc1, HTD_ADC_DEV_IDENTIFY, adc_voltage_ctrl_handle, &m_adc_object[ADC1_INDEX]);
#endif
#endif /*defined(BSP_USING_ADC_BASE)*/


