# htd_led LED 控制

三套实现：单灯引擎（`htd_led`，支持亮灭/延时/周期闪/自定义闪）、查理复用（charlie）、矩阵（matrix）。单灯引擎用一条按到期时间排序的链表驱动，10ms 定时器轮询。

## 1. 单灯引擎

### 1.1 数据结构

```c
typedef void (*htd_led_onoff_func_t)(uint32_t idx, uint8_t brightness_percent);

// 亮度 0~100，0=灭，100=全亮
typedef struct { ... } htd_led_t;      // 内部结构，外部只用 idx 引用
```

### 1.2 接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_led_init(htd_led_onoff_func_t onoff_handle, uint32_t count)` | `0` | 绑定硬件回调与灯数量；**只能调用一次**（内部断言 `onoff_func == NULL`），重复调用会断言失败 |
| `void htd_led_dump(void)` | — | 打印所有 LED 当前状态与剩余时间 |
| `int32_t htd_led_onoff(uint32_t idx, uint8_t onoff)` | `0` | 立即亮/灭，非 0 按 100 处理；会取消该灯当前的闪烁控制 |
| `bool htd_led_is_on(uint32_t idx)` | `true` 亮 | 按当前亮度判断（亮度 > 0） |
| `int32_t htd_led_on_time_ms(uint32_t idx, uint32_t time_ms)` | `0` | 点亮并在 `time_ms` 后自动熄灭 |
| `int32_t htd_led_period_blink(uint32_t idx, uint32_t blink_count, uint32_t blink_period_ms)` | `0` | 周期闪烁；`blink_period_ms` 为**一亮一灭**的完整周期，内部半周期切换；`blink_count=0` 第一次切换即熄灭 |
| `int32_t htd_led_custom_blink(uint32_t idx, uint16_t* p_array, uint32_t array_count)` | `0` | 自定义节奏：`p_array` 为 `[亮 ms, 灭 ms, 亮 ms, 灭 ms, ...]`，`array_count` 必须为偶数；数组会被拷贝到堆，序列执行完即停止，调用后可释放 |
| `int32_t htd_led_breath(uint32_t idx)` | `0` | **未实现**，调用只返回 0，不产生呼吸效果 |

亮度语义：`onoff_handle(idx, 0)` 灭，`(idx, 100)` 全亮；中间值留给硬件 PWM，单灯引擎自身只发 0 / 100。

### 1.3 示例

```c
static void led_onoff(uint32_t idx, uint8_t brightness)
{
    // idx 0 = 电源灯，1 = 状态灯；brightness 百分比
    htd_pwm_set_duty(idx, brightness);
}

void led_demo(void)
{
    htd_led_init(led_onoff, 2);                 // 只调一次
    htd_led_on_time_ms(0, 5000);                // 电源灯亮 5 秒后自动熄灭
    htd_led_period_blink(1, 3, 1000);           // 状态灯闪 3 次，周期 1s（亮 0.5s / 灭 0.5s）
    static uint16_t pattern[] = {200, 1200, 200, 1200, 800, 4000};
    htd_led_custom_blink(1, pattern, ARRAY_COUNT(pattern));
}
```

## 2. 查理复用

N 个引脚复用 `N*(N-1)` 个 LED；每个 LED 由“一个引脚推挽高 + 一个引脚推挽低”点亮，其余引脚高阻。扫描周期 5ms。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `led_charlie_t* htd_led_charlie_create(const pin_num_t* pin_num_table, uint8_t pin_num_table_count)` | 对象 / `NULL` | 引脚表会被拷贝，LED 数量为 `N*(N-1)` |
| `int32_t htd_led_charlie_onoff(led_charlie_t* p_object, uint32_t led_idx, uint8_t onoff)` | `0` / 负值 | 开/关某个 LED，只改状态表 |
| `int32_t htd_led_charlie_start(led_charlie_t* p_object)` | `0` / 负值 | 启动 5ms 扫描 |
| `void htd_led_charlie_stop(led_charlie_t* p_object)` | — | 停止，全部熄灭 |
| `int32_t htd_led_charlie_destroy(led_charlie_t* p_object)` | `0` / 负值 | 停止并释放 |
| `void htd_led_charlie_show(led_charlie_t* p_object)` | — | 打印 `id → (pin_high, pin_low)` 映射 |

扫描顺序决定 `id`：第一个引脚依次与其余引脚组合为 `id 0 ~ N-2`，第二个引脚与第三个及以后组合为 `id N-1 ~ ...` 依此类推。接灯前先 `show()` 打出映射表核对。

## 3. 矩阵

行线推挽输出、列线推挽输出，按行扫描；`state_table` 是位图，`1` 表示该 LED 亮。`id = row * 列数 + col`，从 0 开始、行优先。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `led_matrix_t* htd_led_matrix_create(const pin_num_t* pin_row, uint8_t pin_row_count, const pin_num_t* pin_column, uint8_t pin_column_count)` | 对象 / `NULL` | 创建矩阵，引脚表会被拷贝 |
| `int32_t htd_led_matrix_onoff(led_matrix_t* p_object, uint32_t led_idx, uint8_t onoff)` | `0` | 只改位图；`led_idx` 越界会断言 |
| `int32_t htd_led_matrix_start(led_matrix_t* p_object)` | `0` / 负值 | 启动 5ms 扫描 |
| `void htd_led_matrix_stop(led_matrix_t* p_object)` | — | 停止扫描并全灭 |
| `int32_t htd_led_matrix_destroy(led_matrix_t* p_object)` | `0` / 负值 | 异步销毁（投递到调度器执行） |
| `void htd_led_matrix_show(led_matrix_t* p_object)` | — | 打印行列引脚与序号 |

扫描每行点亮后 `DELAY_US(100)` 再切下一行，用延时换亮度；行数越多整屏刷新周期越长，闪烁感越明显。

## 4. port 层

`htd_led_port.h` 里是给各方案用的弱符号引脚操作，默认空实现，移植时按 MCU 覆盖：

| 原型 | 说明 |
| ---- | ---- |
| `void led_pin_output_pp_set(pin_num_t pin)` | 推挽输出 |
| `void led_pin_input_pullup_set(pin_num_t pin)` | 上拉输入 |
| `void led_pin_hiz_set(pin_num_t pin)` | 高阻 |
| `void led_pin_write(pin_num_t pin, uint8_t level)` | 写电平 |
| `uint8_t led_pin_read(pin_num_t pin)` | 读电平 |
| `void led_pin_int_falling_set(pin_num_t pin, bool is_enable)` | 下降沿中断（按键矩阵用） |

## 5. 配置项

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `HTD_LED_ENABLE` | n | 总开关 |
| `HTD_LED_SUPPORT_MATRIX` | y（依赖总开关） | 矩阵 |
| `HTD_LED_SUPPORT_CHARLIE` | y（依赖总开关） | 查理复用 |
| `HTD_LED_HARDWARE_TIMER` | n | LED 走硬件定时器；要求周期是 10ms 整数倍 |

`HTD_LED_HARDWARE_TIMER=y` 时，软件定时器的周期由硬件定时器接管，`htd_led` 的到期链表逻辑不变。

## 6. 注意

- `htd_led_init()` 全局只能一次，`count` 为 0 或回调为 `NULL` 会断言；
- 引擎用 `led_lock`（计数锁）保护链表，回调 `onoff_handle` 在锁内执行，不要在回调里再调 `htd_led_*`（会自锁死）；
- `htd_led_custom_blink()` 的数组必须偶数长度，奇数会断言；内部 `htd_malloc` 拷贝，注意堆余量；
- 查理复用与矩阵都是“轮询点亮”，任一时刻只有一个（或一行）LED 真正通电，靠视觉暂留；拍照/摄像时会出现扫描条纹；
- 矩阵 `onoff` 只改内存位图，必须先 `start()` 才会真正刷新到引脚。
