# htd_console 命令行控制台

命令通过链接段自动注册，不维护命令表；组件本身提供行编辑和历史记录。输出统一走可替换的 `write_handle`，因此同一套命令既能跑在串口上，也能跑在 RTT / 仿真终端上。

## 1. 命令注册

```c
#include "htd_console_process.h"

static int my_cmd(int argc, char **argv)
{
    htd_print("argc=%d, argv[0]=%s\r\n", argc, argv[0]);
    return 0;
}
CONSOLE_CMD_EXPORT(my_cmd, mycmd);      // 命令名 mycmd，最多 7 个参数
```

`CONSOLE_CMD_EXPORT(name, cmd)` 把 `csl_cmd_cb_t` 放进 `htd_console` 段：

- `p_name` 由 `STRINGIFY(CONCAT_2(_cmd_, cmd))` 生成，即 `"_cmd_mycmd"`，查找时按 `_cmd_` 前缀匹配并去掉前缀；
- `func` 是 `int (*)(int argc, char **argv)`，返回 0 表示成功，非 0 只用于打印/调试，控制台不解释；
- `HTD_CONSOLE_ENABLE` 或 `HTD_CONSOLE_SUPPORT_CMD` 关闭时宏展开为空，命令不参与链接。

### 1.1 回调约定

| 参数 | 说明 |
| ---- | ---- |
| `argc` | 参数个数，含命令名；上限 `HTD_CONSOLE_ARG_MAX`=8，超限打印 `Too many args!` 且不执行 |
| `argv[0]` | 命令名（已去掉 `_cmd_` 前缀） |
| `argv[1..]` | 以空格分隔的参数；支持双引号包住含空格的字符串，`\"` 可转义 |

## 2. 功能与限制

- 命令行缓冲默认 48 字节（`HTD_CONSOLE_CMD_SIZE`，允许 32~256）；
- 参数上限 `HTD_CONSOLE_ARG_MAX` 默认 8，含命令名，即命令名 + 7 个参数；
- 支持双引号字符串参数，`\"` 可转义；
- 行编辑：左右方向键、退格、删除；上下键调历史；
- **不支持** Home / End / Tab 补全，也没有 Ctrl+A/E 之类的行首行尾跳转；
- 历史默认保留 5 条（`HTD_CONSOLE_HISTORY_LINES`，允许 3~32）；
- 内置命令：`help`（列出所有已注册命令）、`clear`（清屏）；
- 每条命令执行完自动回显提示符，提示符由 `HTD_CONSOLE_NAME`（默认 `htd`）决定，形如 `htd>`；
- 输入字节由 port 层串口接收回调逐字节喂给 `htd_console_process_loop()`，不要在主循环里一次塞整包。

## 3. 接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_console_process_init(htd_csl_write_handle_t write_handle)` | `0` | 绑定输出回调，只初始化一次；回调签名 `void(const uint8_t* p_data, uint32_t len)` |
| `void htd_console_process_loop(uint8_t ch)` | — | 喂入一个接收字节，内部完成编辑、解析、执行 |
| `int32_t htd_print(const char* fmt, ...)` | 格式化字符数 | 未初始化时返回 0；输出经 `write_handle` 分块发送 |
| `uint32_t htd_console_fprintf(const char* p_fmt, va_list* p_args)` | 字符数 | `va_list` 版本，方便封装自己的日志函数 |
| `htd_console_print(fmt, ...)` | 同 `htd_print` | 兼容宏 |

未打开 `HTD_CONSOLE_SUPPORT_CMD` 时，`htd_console_process_loop()` 不解析命令，只保留打印能力；此时 `htd_console_process_init()` 只登记输出回调。

## 4. port 层

`htd_console_port.h` 依赖 `HTD_TASK_ENABLE`（需要 device 层的 `htd_serial_*`）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t app_console_init(void)` | `0` 成功 / `-1` 串口打开失败 | 按 `HTD_CONSOLE_SERIAL_*` 打开串口，内部调用 `htd_console_process_init()`；**依赖 `htd_malloc`，必须在堆初始化之后调用** |
| `int32_t app_console_uninit(void)` | `0` | 关闭串口 |
| `void app_console_read_start(void)` | — | 启动串口接收，之后字节由中断/任务回调进控制台 |
| `int32_t app_console_tx_flush(uint32_t waite_timeout_ms)` | `0` 已发完 / `>0` 还有多少字节 | 内部发 `HTD_SERIAL_CMD_WRITE_FLUSH`，用于复位前确保日志发完 |

初始化顺序参考：`app_heap_init()` → `app_console_init()` → `htd_task_sch_init()` → `htd_dev_init()` → `app_console_read_start()`。

## 5. 配置项

| 宏 | 默认 | 说明 |
| ---- | ---- | ---- |
| `HTD_CONSOLE_ENABLE` | y | 组件总开关 |
| `HTD_CONSOLE_NAME` | `htd` | 控制台名称（提示符） |
| `HTD_CONSOLE_SUPPORT_CMD` | y | 命令输入 |
| `HTD_CONSOLE_SUPPORT_CMD_HISTORY` | y | 历史记录 |
| `HTD_CONSOLE_HISTORY_LINES` | 5 | 历史条数 3~32 |
| `HTD_CONSOLE_CMD_SIZE` | 48 | 命令行长度 32~256 |
| `HTD_CONSOLE_ARG_MAX` | 8 | 参数个数上限（含命令名） |
| `HTD_CONSOLE_SERIAL_NAME` | `uart1` | 控制台串口设备名 |
| `HTD_CONSOLE_SERIAL_TX_PINNUM` | `0x09` | TX 引脚编号 |
| `HTD_CONSOLE_SERIAL_RX_PINNUM` | `0x0A` | RX 引脚编号 |
| `HTD_CONSOLE_SERIAL_BAUDRATE` | 115200 | 波特率 |

## 6. 测试

PC 侧白盒回归：核心 141 项、port 44 项、printf 963 项，MSVC x64/x86 双架构 0 失败。覆盖命令解析、引号/转义、参数上限、历史回滚、退格/删除、超长行截断和未初始化时打印返回 0。
