#define DEBUG_LVL       4
#define DEBUG_TAG       "button"
#include "htd_device.h"
#include "htd_button_gpio.h"
#include "app_button.h"

// @brief 左边按键是否按下
static bool left_key_is_pressed(void)
{
    return !htd_pin_read(KEY_PIN_NUM_LEFT);
}

const static htd_button_func_t m_left_key_func[] = {
    HTD_BUTTON_FUNC_SHORT_PRESS(80, 500),
};

static bool right_key_is_pressed(void)
{
    return !htd_pin_read(KEY_PIN_NUM_RIGHT);
}

const static htd_button_func_t m_right_key_func[] = {
    HTD_BUTTON_FUNC_PRESS(50),
    HTD_BUTTON_FUNC_RELEASE(50),
};

const static htd_button_t m_gui_key_table[] = {
    {
        .button_id = KEY_ID_LEFT,
        .func_count = ARRAY_COUNT(m_left_key_func),
        .p_func = m_left_key_func,
        .is_pressed_handle = left_key_is_pressed,
    }, {
        .button_id = KEY_ID_RIGHT,
        .func_count = ARRAY_COUNT(m_right_key_func),
        .p_func = m_right_key_func,
        .is_pressed_handle = right_key_is_pressed,
    }
};

// @brief 按键事件通告
void app_button_evt_notify(htd_button_id_t id, uint32_t func_idx)
{
    print_debug("id=0x%08x, func_idx=%d", id, func_idx);
    if (id == KEY_ID_LEFT) {
        if (func_idx == 0) {
            print_warning("button(left). short_pressed");
            htd_pin_toggle(LED3_PIN_NUM);
        }
        return;
    }
    if (id == KEY_ID_RIGHT) {
        if (func_idx == 0) {
            print_warning("button(right). short_pressed");
            htd_pin_write(LED4_PIN_NUM, 0);
        } else if (func_idx == 1) {
            print_warning("button(right). short_release");
            htd_pin_write(LED4_PIN_NUM, 1);
        } 
        return;
    }
}

static void* m_button_handle = NULL;

// @brief 
static void app_button_evt_indicate(void* arg)
{
    htd_button_process(m_button_handle);
}

// @brief 左键中断句柄
static void key_left_int_handle(void)
{
    htd_task_load_function_fisr(app_button_evt_indicate, NULL);
}
HTD_PIN_INT_FUNC_REGISTER(KEY_PIN_NUM_LEFT, key_left_int_handle);

// @brief 右键中断句柄
static void key_right_int_handle(void)
{
    htd_task_load_function_fisr(app_button_evt_indicate, NULL);
}
HTD_PIN_INT_FUNC_REGISTER(KEY_PIN_NUM_RIGHT, key_right_int_handle);


// @brief 默认参数初始化
int32_t app_button_init(void)
{
    htd_pin_output_pp_set(LED3_PIN_NUM);
    htd_pin_write(LED3_PIN_NUM, 1);
    htd_pin_output_pp_set(LED4_PIN_NUM);
    htd_pin_write(LED4_PIN_NUM, 1);
    // 初始化引脚
    htd_pin_int_set(KEY_PIN_NUM_LEFT, HTD_PIN_INT_FALLING, true);
    htd_pin_int_set(KEY_PIN_NUM_RIGHT, HTD_PIN_INT_FALLING, true);
    
    m_button_handle = htd_button_handle_create(m_gui_key_table, ARRAY_COUNT(m_gui_key_table), app_button_evt_notify);
    print_warning("button init finish.");
    return 0;
}

// @brief 去初始化
void app_button_uninit(bool is_power_off)
{
    if (m_button_handle) {
        htd_button_handle_destroy(m_button_handle);
        m_button_handle = NULL;
    }
    htd_pin_int_set(KEY_PIN_NUM_LEFT, HTD_PIN_INT_FALLING, false);
    htd_pin_int_set(KEY_PIN_NUM_RIGHT, HTD_PIN_INT_FALLING, false);
}


