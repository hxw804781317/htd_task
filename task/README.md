# task 任务调度与内核抽象

本目录提供三种运行模式（裸机 / FreeRTOS / 调度器线程化）、统一同步原语、通用工具和内存堆。上层的 `htd_task_load_*` 接口在三种模式下保持一致。

## 1. 裸机调度器

核心文件 `htd_task_sch.c`，单上下文运行，靠“定时器链表 + 待处理队列”驱动。

```c
int32_t htd_task_sch_init(uint8_t mq_count);                      // 初始化，mq_count 为内部消息队列数量
void htd_task_sch_loop(htd_task_sleep_handle_t sleep_handle);      // 主循环，不返回
```

`sleep_handle` 类型为 `uint32_t (*)(uint32_t timeout_ms)`：主循环空闲时调用它，返回值可用来补偿实际睡眠时长；可传 `NULL`（忙等）。

### 1.1 投递接口

| 原型 | 参数 | 返回 | 说明 |
| ---- | ---- | ---- | ---- |
| `bool htd_task_load_timer_function(bool is_repeat, uint32_t timeout_ms, htd_task_timeout_handle_t handle, void* arg)` | `is_repeat` 周期/单次；`timeout_ms` 延时，`0` 时 `is_repeat` 必须为 `false` | `true` 挂载成功 | 软件定时回调，不在中断调用 |
| `void htd_task_unload_timer_function(htd_task_timeout_handle_t handle)` | 回调函数地址（按函数指针匹配） | — | 注销该回调的所有定时任务 |
| `void htd_task_load_urgent_function(htd_task_timeout_handle_t handle, void* arg)` | — | — | 插入紧急队列，下一轮优先执行 |
| `void htd_task_load_idle_function(htd_task_timeout_handle_t handle, void* arg)` | — | — | 插入空闲队列，无其它任务时执行 |
| `bool htd_task_load_function(htd_task_timeout_handle_t handle, void* arg)` | — | `true` 入队成功 | 普通任务投递 |
| `bool htd_task_load_function_fisr(htd_task_timeout_handle_t handle, void* arg)` | — | `true` 入队成功 | 中断安全版本 |
| `bool htd_task_load_function_data(htd_task_data_handle_t handle, const void* p_data, uint16_t data_len)` | 回调签名 `void(const uint8_t*, uint16_t)` | `true` 入队成功 | 数据被拷贝进队列，调用后可释放 |
| `bool htd_task_load_function_type_data(htd_task_data_type_handle_t handle, uint16_t type, const uint8_t* p_data, uint16_t data_len)` | 回调签名 `void(uint16_t, const uint8_t*, uint16_t)` | `true` 入队成功 | 带类型字段的数据投递 |

队列长度由 `htd_task_sch_init(mq_count)` 决定；队列满时 `load_function*` 返回 `false`，调用方要自行重试或降频。

典型用法：

```c
void tick_task(void* arg)
{
    htd_task_load_timer_function(false, 3000, tick_task, NULL);   // 3 秒后再次挂载
    app_led_blink();
}

int main(void)
{
    app_board_init();                    // HAL → heap → console → RTC → PM → sch_init → dev_init
    htd_task_load_function(tick_task, NULL);
    htd_task_sch_loop(app_sleep_func);   // sleep_handle 由平台提供，可在这里进低功耗
}
```

推荐初始化顺序：`HAL_Init` → 时钟 → `app_heap_init` → `app_console_init` → RTC/PM → `htd_task_sch_init` → `htd_dev_init` → `app_console_read_start`。

## 2. 三种运行模式

| 模式 | 开关 | 特点 |
| ---- | ---- | ---- |
| 裸机 | `HTD_TASK_NONOS` | 单上下文，软件定时器 + 队列；信号量 / 互斥锁 / 定时器为裸机实现；**消息队列与线程接口是 `ASSERT(0)` 占位，不可用**（需要线程能力请用 FreeRTOS 或 `htd_task_thread_sch.c`） |
| FreeRTOS | `HTD_TASK_FREERTOS` | 同步原语、队列、定时器、线程映射到 FreeRTOS，`htd_task_load_*` 调度接口不变 |
| 线程化 | `htd_task_thread_sch.c` | 调度器跑在独立线程，`htd_os_sch_init()` 可创建多个实例，适合“一个模块一个调度上下文” |

PC 端口 `htd_task_win32_sdl2.c` 提供 Win32/SDL2 下的时基、信号量、互斥锁、消息队列、定时器和线程。

### 2.1 线程化调度接口

```c
void* htd_os_sch_init(const char* p_name, uint8_t mq_count, uint8_t thread_priority, uint32_t thread_stack_size);
void  htd_os_sch_uninit(void* p_object);
```

返回的 `p_object` 是后续所有 `htd_os_load_*` 的第一个参数，代表一个独立调度实例（独立线程 + 独立队列）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `bool htd_os_load_timer_function(void* p_object, bool is_repeat, uint32_t timeout_ms, void (*timeout_cb)(void*), void* arg)` | `true` 成功 | 只能在 `p_object` 对应线程内调用 |
| `void htd_os_unload_timer_function(void* p_object, void (*timeout_cb)(void*))` | — | 按回调地址注销 |
| `void htd_os_load_urgent_function(void* p_object, void (*fun)(void*), void* arg)` | — | 紧急队列 |
| `void htd_os_load_idle_function(void* p_object, void (*fun)(void*), void* arg)` | — | 空闲队列 |
| `bool htd_os_load_function(void* p_object, void (*fun)(void*), void* arg)` | `true` 入队成功 | 普通投递 |
| `bool htd_os_load_function_fisr(void* p_object, void (*fun)(void*), void* arg)` | `true` 入队成功 | 中断安全 |
| `bool htd_os_load_function_data(void* p_object, void (*fun)(const uint8_t*, uint16_t), const void* p_data, uint16_t data_len)` | `true` 入队成功 | 数据拷贝 |
| `bool htd_os_load_function_type_data(void* p_object, void (*fun)(uint16_t, const uint8_t*, uint16_t), uint16_t type, const uint8_t* p_data, uint16_t data_len)` | `true` 入队成功 | 类型 + 数据 |

## 3. 同步原语、定时器与线程

### 3.1 信号量

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_sem_t* htd_sem_create(const char* p_name, uint32_t init_count, uint32_t max_count)` | 句柄 / `NULL` | FreeRTOS 下 `max<=1` 建二值、`max>1` 建计数；NONOS 下为静态池实例 |
| `bool htd_sem_destroy(htd_sem_t* sem)` | 成功 `true` | NONOS 下成功返回 `true` |
| `int32_t htd_sem_init(htd_sem_t* sem, const char* p_name, uint32_t init_count, uint32_t max_count)` | `0` 成功 | 静态对象初始化（NONOS） |
| `int32_t htd_sem_deinit(htd_sem_t* sem)` | `0` 成功 | 静态对象去初始化 |
| `bool htd_sem_take(htd_sem_t* sem, uint32_t wait_ms)` | `true` 取到 | `0` 不等待，`0xFFFFFFFF` 永久等待 |
| `bool htd_sem_give(htd_sem_t* sem)` | `true` 成功 | 任务上下文 |
| `bool htd_sem_give_fisr(htd_sem_t* sem)` | `true` 成功 | 中断上下文，返回真实结果 |
| `void htd_sem_reset(htd_sem_t* sem)` | — | 清空计数到 0 |

### 3.2 计数锁与互斥锁

计数锁是“初值为 1 的计数信号量”，可重入计数；互斥锁是二值锁，带持有者语义（FreeRTOS 原生 mutex）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_sem_lock_t* htd_sem_lock_create(const char* p_name)` | 句柄 / `NULL` | 创建计数锁 |
| `void htd_sem_lock_destroy(htd_sem_lock_t* p_sem_lock)` | — | 销毁 |
| `void htd_sem_lock(htd_sem_lock_t* p_sem_lock)` | — | 减一，拿不到则等待 |
| `void htd_sem_unlock(htd_sem_lock_t* p_sem_lock)` | — | 加一 |
| `htd_mutex_lock_t* htd_mutex_lock_create(const char* p_name)` | 句柄 / `NULL` | 动态创建（NONOS 下每次返回独立实例） |
| `void htd_mutex_lock_destroy(htd_mutex_lock_t* p_lock)` | — | 动态实例销毁；静态实例只复位 |
| `bool htd_mutex_lock_init(htd_mutex_lock_t* p_lock, const char* p_name)` | `true` 成功 | 静态对象初始化 |
| `int32_t htd_mutex_lock_deinit(htd_mutex_lock_t* p_lock)` | `0` 成功 | 只去初始化，不删除静态锁 |
| `void htd_mutex_lock(htd_mutex_lock_t* p_lock)` | — | 加锁（永久等待） |
| `void htd_mutex_unlock(htd_mutex_lock_t* p_lock)` | — | 解锁 |

### 3.3 软件定时器

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `void* htd_timer_create(const char* name, unsigned int timeout_ms, bool is_repeat, htd_task_timeout_handle_t cb, void* param)` | 句柄 / `NULL` | FreeRTOS 下要求 `configUSE_TIMERS=1` |
| `int htd_timer_start(void* handle)` | `0` 成功 / `-1` 失败 | FreeRTOS 用 `xTimerStart(...,0)`，不阻塞 |
| `void htd_timer_restart(void* handle, unsigned int ms)` | — | 改周期并重启 |
| `void htd_timer_stop(void* handle)` | — | 暂停 |
| `void htd_timer_destroy(void* handle)` | — | 销毁并释放 |
| `void htd_timer_delete(void* handle)` | — | 删除（FreeRTOS 下与 destroy 等价） |
| `bool htd_timer_is_active(void* handle)` | `true` 运行中 | — |
| `void* htd_timer_param_get(void* param)` | 用户参数 | 在回调里用回调入参取回创建时传的 `param` |

### 3.4 消息队列与线程（仅 FreeRTOS / WIN32）

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_mq_t htd_mq_create(const char* name, uint32_t msg_size, uint32_t max_msgs)` | 句柄 / `NULL` | 不能在中断调用 |
| `int32_t htd_mq_destroy(htd_mq_t mq)` | `0` | — |
| `int32_t htd_mq_send(htd_mq_t mq, void* buffer, uint32_t size)` | `0` 成功 / `-1` 满 | 不等待 |
| `int32_t htd_mq_send_wait(htd_mq_t mq, void* buffer, uint32_t size, uint32_t timeout_ms)` | `0` / `-1` | `timeout_ms=0xFFFFFFFF` 永久等待 |
| `int32_t htd_mq_send_fisr(htd_mq_t mq, void* buffer, uint32_t size)` | `0` / `-1` | 中断上下文 |
| `int32_t htd_mq_urgent(htd_mq_t mq, void* buffer, uint32_t size)` | `0` / `-1` | 插到队首 |
| `int32_t htd_mq_recv(htd_mq_t mq, void* buffer, uint32_t size, int32_t timeout_ms)` | `0` / `-1` | `-1` 永久等待 |
| `int32_t htd_mq_control(htd_mq_t mq, int cmd, void* arg)` | `0` | 预留，FreeRTOS 下空实现 |
| `bool htd_mq_is_empty(htd_mq_t mq)` | `true` 空 | — |

线程接口：`htd_thread_create(name, entry, parameter, stack_size, priority, tick)`（`stack_size` 单位为字节，内部按 `sizeof(StackType_t)` 换算；`priority` 数值越大优先级越高）、`htd_thread_startup`、`htd_thread_destroy`、`htd_thread_self`、`htd_thread_is_self`、`htd_thread_find`、`htd_thread_exit`（FreeRTOS 下为 `ASSERT(0)`，用 `htd_thread_destroy(NULL)` 退出）、`htd_thread_scheduler_start`。

NONOS 模式下 `htd_mq_*` / `htd_thread_*` 全部展开为 `ASSERT(0)` 占位，链接可用但调用即断言。

## 4. 接口契约与平台限制

以下语义是当前代码的真实行为（经过 PC 侧全量白盒测试与 P0/P1/P2 修复），接入时按这份说明用。

通用契约：

| 接口 | 契约 |
| ---- | ---- |
| `htd_strcasecmp(v1, v2)` | 返回 `int32_t` 有符号差值，可直接排序（旧版返回 `uint32_t`，负差值回绕，只能判等） |
| `htd_base64_encode(src, len, dst, dst_size)` | 返回编码字符数（不含 NUL）；只有 `dst_size` 足够时才补 NUL。按 `返回值-1` 当有效长度会少一个字符 |
| `htd_base32_encode(...)` | 只返回编码字符数、不写终止 NUL，需要字符串时调用方自己补 |
| `htd_base16_decode(...)` | 只接受 `0-9 / A-F / a-f`，遇非法字符返回 0（不返回半成品长度） |
| `htd_tlv_token_parser_one(...)` | 返回真实消耗字节数 = key 变长字节 + len 变长字节 + value 长度 |
| `htd_timestamps_distance(ts, hour, minute)` | 当前时刻与目标时刻相同时返回 0（旧版返回 86400）；要“明天同一时刻”自行加 `ONEDAY_SECONDS` |
| `htd_fifo_read/peek` | 用 `(wpos - rpos)` 判长度，写指针 32 位回绕后仍能读；`wpos == rpos` 才是空 |
| `htd_slist_replace(...)` | 替换后链表长度不变，返回被摘下的旧节点，新节点占用原位置 |

NONOS（`HTD_TASK_NONOS`）：

- `htd_mutex_lock_create()` 每次返回独立实例（旧版所有 create 共用一把全局锁，多把锁互相串锁）；`htd_mutex_lock_destroy()` 对 create 出来的实例会 `htd_free`，对 `htd_mutex_lock_init()` 初始化的静态对象只复位 `val`；
- `htd_sem_destroy()` 成功返回 `true`（旧版恒 `false`）；
- `htd_sem_lock()` 为永久等待：拿不到锁按 1ms 轮询，并每隔约 1 秒打一条 `sem take waiting too long` 告警，便于发现 NONOS 下的死锁；
- `htd_task_step_tick(sleep_ms)` 累加软件毫秒计数；若用户没有提供强符号 `htd_time_ms_get()`，port 层弱实现返回该计数，可用作纯软件时基。

port 层（`htd_task_port.c`）：

- `htd_assert_failed()` 打印一次 `assert: file=..., line=...` 后停机；不想死等可定义 `HTD_ASSERT_HALT=0`（只打印并返回）；
- `htd_delay_us()` 是弱实现且为空函数，裸机必须用定时器 / DWT 提供强符号覆盖，否则依赖微秒时序的外设会失效（如 NOR Flash 复位、I2C 起停）。

FreeRTOS：

- `htd_sem_create(name, init, max)`：`max <= 1` 建二值信号量，`init > 0` 时补一次 give；`max > 1` 建计数信号量，需 `configUSE_COUNTING_SEMAPHORES = 1`，否则打印 error 并退化为二值；
- `htd_sem_give_fisr()` 返回真实 give 结果（旧版恒 `true`，中断里队列满时看不出失败）；
- `htd_mutex_lock_deinit()` 不 `vSemaphoreDelete`（静态创建的锁不允许删除），只做去初始化；动态创建的用 `htd_mutex_lock_destroy()`；
- `htd_time_ms_get()` / `htd_time_ms_get_fisr()` 启动初期返回 0 是正常值；
- `freertos_msgqueue_register()` 的挂链在临界区完成，与 `freertos_timer_register` 一致。

WIN32/SDL2 端口：

- `htd_sem_create()` 的 `max_count` 被忽略——SDL 信号量没有上限，超发不报错，需要上限请在业务层约束；
- `htd_time_ms_get()` 基于 `GetTickCount()`，49.7 天回绕，长跑用 `htd_time_ms_diff()` 做差值比较；
- `htd_mq_control()` 为空实现，任何 cmd 返回 0，需要队列控制命令时自己补；
- 一次性定时器到期后自动清标志；`htd_timer_destroy()` 对未 start 或已到期的句柄（内部 id 为 0）不再断言，直接释放。

## 5. 子模块

- 通用工具：[`common/README.md`](common/README.md)
- 内存堆：[`memheap/README.md`](memheap/README.md)

## 6. 测试

`task` 目录做过 330+ 项断言、MSVC x64/x86 双架构白盒回归（调度器、NONOS、线程调度、FreeRTOS 适配、port 层），0 失败。
