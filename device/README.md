# device 统一设备接口

板级硬件与上层业务之间的中间层。上层只认设备名和接口命令，不直接操作寄存器；换 MCU 只需换 `drv_xxx` 实现，业务代码不动。

## 1. 设备模型

```c
typedef struct htd_dev_s {
    uint32_t magic;                 // = HTD_DEV_MAGIC_MASK | 设备类型号
    const char* p_name;             // 设备名，如 "uart1"
    void* p_object;                 // 驱动私有对象
    int32_t (*ctrl_handle)(void* p_handle, uint32_t cmd, void* p_param, uint32_t param_len);
} htd_dev_t;

#define HTD_DEV_REGISTER(name, identify, ctrl_func, object)
#define HTD_DEV_MAGIC_MASK              0x95ad0000
```

同一种设备有固定的 `identify`（类型号，低 16 位区分设备类），`htd_dev_find(name, identify)` 同时按名字和类型匹配，避免 `uart1` 与 `timer1` 重名冲突。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_dev_t* htd_dev_find(const char* p_name, uint32_t identify_number)` | 设备 / `NULL` | 按名字 + 类型号查找 |
| `int32_t htd_dev_init(void)` | `0` | 遍历 `htd_init_device` 段，按注册顺序调用各驱动的初始化函数 |
| `void htd_dev_list(void)` | — | 打印所有已注册设备（名字 + 类型） |
| `void htd_dev_evt_broadcast(htd_dev_evt_t evt, void* p_param, uint32_t param_len)` | — | 广播设备事件到 `htd_broadcast_section` 段 |

事件定义：`HTD_DEV_EVT_NONE`(0)、`HTD_DEV_EVT_SDCARD_PLUG`(1，参数 `uint8_t`，插拔状态)。订阅方式：

```c
static void on_sdcard(void* p_param, uint32_t param_len)
{
    bool inserted = *(uint8_t*)p_param;
}

HTD_EVT_BROADCAST_HANDLE_REGISTER(HTD_DEV_EVT_SDCARD_PLUG, on_sdcard);
```

驱动初始化注册：

```c
static int uart1_init(void) { /* 注册 uart1 设备 */ return 0; }
DEVICE_INIT_FUNC_REGISTER(uart1_init);      // 放进 htd_init_device 段
```

`htd_dev_init()` 按链接顺序执行，依赖关系（先 GPIO 时钟再串口等）由各驱动自己保证；注册顺序由链接器决定，不要依赖“谁先谁后”。

## 2. 接口头文件

| 头文件 | 设备 | 类型号（`HTD_DEV_MAGIC_MASK | x`） | 主要接口 |
| ---- | ---- | ---- | ---- |
| `htd_dev_aes.h` | AES 加解密 | — | 由软件实现 `htd_sfw_aes128` 提供 |
| `htd_dev_crc.h` | CRC | — | `htd_sfw_crc` 软件实现，硬件可覆盖 |
| `htd_dev_delay.h` | 延时 | — | `htd_delay_us/ms` |
| `htd_dev_gpio.h` | GPIO | — | 引脚配置/读写/中断 |
| `htd_dev_info.h` | 芯片信息 | — | 型号、UID、Flash 大小 |
| `htd_dev_i2cm.h` | I2C 主机 | — | 读写寄存器、时序参数 |
| `htd_dev_spim.h` | SPI 主机 | — | 全双工传输、片选/时序 |
| `htd_dev_adc.h` | ADC | — | 单次/连续采样、通道配置 |
| `htd_dev_inflash.h` | 内部 Flash | — | 读/写/擦，供 `htd_flash` 当后端 |
| `htd_dev_pm.h` | 电源管理 | — | 低功耗模式、唤醒源 |
| `htd_dev_rng.h` | 随机数 | — | 真随机/伪随机 |
| `htd_dev_timer.h` | 基础定时器 | — | 计数、周期中断 |
| `htd_dev_timer_occ.h` | 定时器 OCC | — | 输出比较 |
| `htd_dev_timer_pwm.h` | 定时器 PWM | — | 占空比、频率 |
| `htd_dev_serial.h` | 串口 | `0xa5ff` | 见下 |
| `htd_dev_wdt.h` | 看门狗 | — | 喂狗、超时配置 |
| `htd_dev_rtc.h` | RTC | — | 时间设置/读取、闹钟 |
| `htd_dev_hash.h` | 哈希 | — | SHA1/SHA256/MD5 硬件加速 |
| `htd_dev_sdio.h` | SDIO | — | SD 卡底层传输 |
| `htd_dev_usbd.h` | USB Device | — | CDC/自定义端点 |

串口是最典型的例子：

```c
typedef struct {
    pin_num_t pin_tx, pin_rx;
    uint32_t baudrate;
    htd_data_bits_t data_bits;
    htd_stop_bits_t stop_bits;
    htd_parity_t parity;
    htd_oversample_t oversample;
    bool is_bit_order_msb;
    htd_hwfc_t hwfc;
    uint16_t wfifo_buffer_len, rfifo_buffer_len;
    serial_evt_notify_func_t evt_notify_func;
} htd_serial_param_t;

#define HTD_SERIAL_CONFIG_DEF(tx, rx, baud, evt) { ... }
```

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_serial_handle_t* htd_serial_open(const char* p_name, const htd_serial_param_t* p_user_config)` | 句柄 / `NULL` | 打开并配置；内部按需分配 FIFO 缓冲 |
| `int32_t htd_serial_close(htd_serial_handle_t* p_handle)` | `0` | 关闭，引脚恢复浮空 |
| `int32_t htd_serial_read(htd_serial_handle_t* p_handle, uint8_t* p_data, int32_t data_len, uint32_t timeout_ms)` | 实读长度 | 从接收 FIFO 取数据 |
| `int32_t htd_serial_write(htd_serial_handle_t* p_handle, const uint8_t* p_data, int32_t data_len)` | 实写长度 | — |
| `int32_t htd_serial_ctrl(htd_serial_handle_t* p_handle, htd_serial_cmd_t cmd, void* p_param, uint32_t param_len)` | `0` / 负值 | 命令见 `htd_dev_serial.h`（如 `HTD_SERIAL_CMD_WRITE_FLUSH`） |

接收事件 `HTD_SERIAL_EVT_RX` 在中断里通告，`from_irq=true` 时回调内不能阻塞；回调给了 `p_data` 就直接用，否则回调里再 `htd_serial_read`。

## 3. 软件实现

硬件没有对应外设时，用软件实现顶上，接口与硬件版一致：

| 文件 | 内容 |
| ---- | ---- |
| `htd_sfw_aes128.c` | AES-128 ECB/CBC |
| `htd_sfw_crc.c` | CRC8/16/32 |
| `htd_sfw_md5.c` / `htd_sfw_sha1.c` / `htd_sfw_sha256.c` | 摘要算法 |
| `htd_sfw_i2cm.c` | GPIO 模拟 I2C |
| `htd_sfw_spim.c` | GPIO 模拟 SPI |

## 4. 芯片支持

| 系列 | 目录 | 型号 |
| ---- | ---- | ---- |
| STM32 | `drv_stm32fxxx` | F0 / F1 / F2 / F3 / F4 / F7 |
| GD32 | `drv_gd32fxxx` | F1 / F2 / F3 / F4 |
| PY32 | `drv_py32fxxx` | PY32F4 |
| Win32 | `drv_win32` | 仿真（common + console） |
| UF2 | `boot_uf2` | UF2 启动/转换 |

目录内是“驱动实现 + 芯片启动文件 + 链接脚本 + Kconfig”，每个系列按 `drv_xxx_<外设>.c` 组织，只实现芯片实际有的外设。

## 5. 新增一颗芯片

1. 在 `device/` 下建 `drv_<系列>` 目录，放启动文件、链接脚本、`Kconfig`；
2. 按 `htd_dev_xxx.h` 的接口实现 `ctrl_handle`，用 `HTD_DEV_REGISTER(name, HTD_DEV_MAGIC_MASK|类型号, ctrl, object)` 注册；
3. 写一个 `xxx_init()` 并在同一个文件里 `DEVICE_INIT_FUNC_REGISTER(xxx_init)`；
4. 在 `examples/` 下建最小工程验证串口 + GPIO + Flash；
5. 跑 PC 侧单元测试（软件实现部分）和板上回归。

## 6. 注意

- `p_object` 的生命周期由驱动管理，`htd_dev_find` 返回的是 const 语义的全局表项，不要释放；
- 设备名区分大小写，命名统一小写（`uart1`、`spi2`、`adc1`）；
- 中断上下文只做投递，读写在任务里做；
- 仿真工程用 `drv_win32`，同一套上层代码可直接在 PC 上跑。
