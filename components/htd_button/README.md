# htd_button 按键

支持三种接法：GPIO 直连、查理复用（charlie）、矩阵（matrix）。GPIO 方案带“按下/弹起/长按/连按/持续上报”事件配置，查理复用和矩阵方案用引脚扫描。

## 1. 配置开关

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `HTD_BUTTON_ENABLE` | n | 组件总开关 |
| `HTD_BUTTON_SUPPORT_MATRIX` | n | 矩阵按键 |
| `BUTTON_MATRIX_SUPPORT_REPEAT` | n | 矩阵按键连按事件 |
| `HTD_BUTTON_SUPPORT_CHARLIE` | n | 查理复用按键 |
| `BUTTON_CHARLIE_SUPPORT_REPEAT` | n | 查理复用连按事件 |

扫描参数（矩阵/查理各自独立，单位 ms）：

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `BUTTON_*_SHORT_PRESS_MS` | 80 | 短按下限 |
| `BUTTON_*_SHORT_TIMEOUT_MS` | 500 | 短按上限，超过算长按 |
| `BUTTON_*_LONG_PRESS_MS` | 2000 | 长按判定 |
| `BUTTON_*_HOLD_INTERVAL_MS` | 100 | 按住期间上报间隔 |

## 2. GPIO 按键

### 2.1 数据结构

```c
typedef uint32_t htd_button_id_t;       // 每个 bit 一个按键
#define HTD_BUTTON_ID_0             (1UL<<0)
#define HTD_BUTTON_ID_1             (1UL<<1)
/* ... 到 HTD_BUTTON_ID_9 */

typedef uint8_t htd_button_evt_t;
#define HTD_BUTTON_EV_TYPE_PCBD         0x01    // 按下去计时，弹起执行
#define HTD_BUTTON_EV_TYPE_PCPD         0x02    // 按下去计时，按下执行
#define HTD_BUTTON_EV_TYPE_BCBD         0x03    // 弹起计时，弹起执行
#define HTD_BUTTON_EV_TYPE_REPEAT       0x04    // 连按，弹起执行
#define HTD_BUTTON_EV_TYPE_PRESS_HOLD   0x05    // 按住期间周期上报

typedef struct {
    const htd_button_evt_t evt;
    union {
        const uint32_t pcbd_press_ms;
        const uint32_t pcpd_press_ms;
        const uint32_t bcbd_release_ms;
        const uint32_t repeat_inter_ms;
        const uint32_t press_hold_timeout_ms;
    };
    union {
        const uint32_t pcbd_timeout_ms;
        const uint32_t repeat_count;
    };
} htd_button_func_t;

typedef struct {
    const htd_button_id_t button_id;          // 单键一个 bit，组合键多个 bit
    const uint8_t func_count;
    const htd_button_func_t* p_func;          // 一个键可挂多个功能
    htd_button_is_pressed_handle_t is_pressed_handle;   // bool (*)(void)
} htd_button_t;
```

`func_idx` 是命中的功能在 `p_func` 数组中的下标，回调里据此区分短按/长按。

### 2.2 功能宏

| 宏 | 事件类型 | 字段语义 |
| ---- | ---- | ---- |
| `HTD_BUTTON_FUNC_PRESS(ms)` | `PCPD` | 按下持续 `ms` 后立即执行 |
| `HTD_BUTTON_FUNC_RELEASE(ms)` | `BCBD` | 弹起持续 `ms` 后执行 |
| `HTD_BUTTON_FUNC_SHORT_PRESS(ms, timeout_ms)` | `PCBD` | 按下到弹起时长在 `[ms, timeout_ms]` 内执行 |
| `HTD_BUTTON_FUNC_LONG_PRESS(ms)` | `PCPD` | 按住达到 `ms` 执行（与 PRESS 同类型，语义由时长区分） |
| `HTD_BUTTON_FUNC_REPEAT_PRESS(cnt)` | `REPEAT` | 恰好连按 `cnt` 次才上报一次；少于或多于 `cnt` 次都不触发，确认窗口默认 300ms |
| `HTD_BUTTON_FUNC_HOLD(timeout_ms)` | `PRESS_HOLD` | 按住期间每 `timeout_ms` 上报一次 |

### 2.3 同一按键配置多种功能

同一个按键可以同时挂多个功能，`func_count` 是功能个数，回调里的 `func_idx` 就是功能在 `p_func` 数组中的下标。单键功能数最多 32 个。

下面是一条按键同时配置 6 种典型功能的写法：

| func_idx | 功能 | 配置 |
| ---- | ---- | ---- |
| 0 | 短按按下超时执行 | `HTD_BUTTON_FUNC_PRESS(120)`：按住 120ms 就执行 |
| 1 | 短按弹起执行 | `HTD_BUTTON_FUNC_SHORT_PRESS(0, 100)`：按下 0~100ms 内松开 |
| 2 | 长按按下超时执行 | `HTD_BUTTON_FUNC_LONG_PRESS(1000)`：按住 1000ms 就执行 |
| 3 | 长按弹起后执行 | `HTD_BUTTON_FUNC_SHORT_PRESS(1000, 5000)`：按住 1000~5000ms 后松开 |
| 4 | 连续多次按弹起后执行 | `HTD_BUTTON_FUNC_REPEAT_PRESS(2)`：恰好连按 2 次，弹起后执行一次 |
| 5 | 按住每 100ms 执行一次 | `HTD_BUTTON_FUNC_HOLD(100)`：按住期间每 100ms 上报一次 |

> 第 4 项用 `PCBD` 的时长区间实现“长按后松开”；如果需求是“松开后固定延时执行”，用 `HTD_BUTTON_FUNC_RELEASE(ms)`（`BCBD`）。

```c
static bool key1_pressed(void)
{
    return htd_pin_read(PIN_NUM_GET(A, 0));     // 低有效时自行取反
}

static const htd_button_func_t key1_func[] = {
    HTD_BUTTON_FUNC_PRESS(120),                 // func_idx = 0：短按按下超时
    HTD_BUTTON_FUNC_SHORT_PRESS(0, 100),        // func_idx = 1：短按弹起
    HTD_BUTTON_FUNC_LONG_PRESS(1000),           // func_idx = 2：长按按下超时
    HTD_BUTTON_FUNC_SHORT_PRESS(1000, 5000),    // func_idx = 3：长按弹起
    HTD_BUTTON_FUNC_REPEAT_PRESS(2),            // func_idx = 4：恰好连按 2 次
    HTD_BUTTON_FUNC_HOLD(100),                  // func_idx = 5：按住每 100ms
};

static const htd_button_t key_table[] = {
    {
        .button_id = HTD_BUTTON_ID_0,
        .func_count = sizeof(key1_func) / sizeof(key1_func[0]),
        .p_func = key1_func,
        .is_pressed_handle = key1_pressed,
    },
};

static void button_evt(htd_button_id_t id, uint32_t func_idx)
{
    (void)id;

    switch (func_idx) {
    case 0:
        // 短按按下超时
        break;
    case 1:
        // 短按弹起
        break;
    case 2:
        // 长按按下超时
        break;
    case 3:
        // 长按弹起
        break;
    case 4:
        // 连按 2 次
        break;
    case 5:
        // 按住每 100ms
        break;
    default:
        break;
    }
}
```

调用方式：

```c
static void* g_button_handle;

void button_init(void)
{
    g_button_handle = htd_button_handle_create(
        key_table, sizeof(key_table) / sizeof(key_table[0]), button_evt);
}

void button_process(void)
{
    // 按键中断投递到主循环后调用一次；或按固定周期调用
    // 不要在中断里直接调用
    htd_button_process(g_button_handle);
}

void button_deinit(void)
{
    htd_button_handle_destroy(g_button_handle);
    g_button_handle = NULL;
}
```

说明：

- 硬件中断里只置标志或投递任务，到主循环/线程再调用 `htd_button_process()`。
- 同一按键的多个功能按各自的阈值独立命中；`REPEAT` 必须恰好达到配置次数，少于或多于都不触发。
- `func_idx` 与 `p_func` 数组顺序一一对应，调整数组顺序后回调里的 `case` 也要同步调整。

### 2.4 示例

```c
static bool key1_pressed(void)
{
    return htd_pin_read(PIN_NUM_GET(A, 0));     // 低有效时自行取反
}

static const htd_button_func_t key1_func[] = {
    HTD_BUTTON_FUNC_SHORT_PRESS(0, 500),        // 短按：0~500ms
    HTD_BUTTON_FUNC_LONG_PRESS(1000),           // 长按：按住 1000ms
};

static const htd_button_t key_table[] = {
    {
        .button_id = HTD_BUTTON_ID_0,
        .func_count = sizeof(key1_func) / sizeof(key1_func[0]),
        .p_func = key1_func,
        .is_pressed_handle = key1_pressed,
    },
};

static void button_evt(htd_button_id_t id, uint32_t func_idx)
{
    // id 为按键位掩码，func_idx 为命中的功能序号
}

void button_init(void)
{
    void* h = htd_button_handle_create(key_table, ARRAY_COUNT(key_table), button_evt);
    // 周期扫描或把中断事件投递到主循环后调用 htd_button_process(h)
}
```

### 2.5 接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `void* htd_button_handle_create(const htd_button_t* p_button, uint8_t count, htd_button_evt_func_t evt_func)` | 句柄 / `NULL` | `p_button` 必须是全局/静态生命周期；回调 `void(id, func_idx)` |
| `void htd_button_handle_destroy(void* p_handle)` | — | 释放句柄 |
| `void htd_button_process(void* p_handle)` | — | 扫描/处理一次按键事件 |

注意：`htd_button_process()` 内部会调 `htd_button_load_timer_function()`，**不能在中断里直接调用**；中断只置标志或投递任务，到线程/主循环再处理。

## 3. 查理复用按键

N 个引脚可复用 `N*(N-1)` 个按键，按“一个拉高、一个拉低”两两组合扫描；**不能检测多键同时按下，只能轮询，不能用中断**。

```c
button_charlie_t* p = htd_button_charlie_create(pin_table, pin_count, evt_notify);
htd_button_charlie_start(p);
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `button_charlie_t* htd_button_charlie_create(const pin_num_t* pin_num_table, uint8_t pin_num_table_count, button_charlie_evt_notify_t evt_func)` | 对象 / `NULL` | 回调 `void(id, evt, param)`；`id` 为扫描顺序自动分配的序号（0 起） |
| `int32_t htd_button_charlie_destroy(button_charlie_t* p_object)` | `0` / 负值 | 停止扫描并释放 |
| `int32_t htd_button_charlie_start(button_charlie_t* p_object)` | `0` / 负值 | 启动轮询 |
| `void htd_button_charlie_stop(button_charlie_t* p_object)` | — | 停止扫描 |
| `bool htd_button_charlie_is_pressed(button_charlie_t* p_object, uint32_t idx)` | `true` 按下 | 查询某个键 |
| `void htd_button_charlie_show(button_charlie_t* p_object)` | — | 打印按键矩阵序号 |

事件：

| 事件 | 触发时机 | `param` |
| ---- | ---- | ---- |
| `BUTTON_CHARLIE_EVT_SHORT`(1) | 弹起，短按 | 按下持续时长 ms |
| `BUTTON_CHARLIE_EVT_LONG`(2) | 弹起，长按 | 按下持续时长 ms |
| `BUTTON_CHARLIE_EVT_REPEAT`(3) | 连按达成 | 连按次数 |
| `BUTTON_CHARLIE_EVT_HOLD`(4) | 按住期间周期上报 | 已持续时长 ms |

开启 `BUTTON_CHARLIE_SUPPORT_REPEAT` 后，短按事件会延后到“确认不是连按”再上报。

## 4. 矩阵按键

行引脚内部上拉并开中断，列引脚推挽输出低电平；按下时行被拉低触发中断，再启动扫描。**行引脚必须是中断引脚，同样不支持多键同时按下**。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `button_matrix_t* htd_button_matrix_create(const pin_num_t* pin_row, uint8_t pin_row_count, const pin_num_t* pin_column, uint8_t pin_column_count, button_matrix_evt_notify_t evt_func)` | 对象 / `NULL` | 回调 `void(id, evt, param)`，`id = row * col_count + col` |
| `int32_t htd_button_matrix_destroy(button_matrix_t* p_object)` | `0` / 负值 | 释放 |
| `void htd_button_matrix_irq_evt_handler(button_matrix_t* p_object)` | — | 行中断入口，内部启动扫描 |
| `bool htd_button_matrix_is_pressed(button_matrix_t* p_object, uint32_t idx)` | `true` 按下 | 查询 |
| `void htd_button_matrix_show(button_matrix_t* p_object)` | — | 打印序号表 |

事件与查理复用一致：`BUTTON_MATRIX_EVT_SHORT / LONG / REPEAT / HOLD`。原理图见本目录 `矩阵按键原理图.png`。

## 5. 接线与扫描注意

- 查理复用按键数量按 `N*(N-1)` 规划，引脚数越多单键成本越低，但扫描周期变长；
- 矩阵按键的列线一次只拉低一列，扫描完一列再换下一列，避免“鬼键”；
- 两种扫描方式都只能识别“当前被按下的那个键”，组合键请用 GPIO 方案的多 bit `button_id`；
- 回调都在扫描上下文执行，不要在里面做阻塞操作。
