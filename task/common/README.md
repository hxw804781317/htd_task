# task/common 通用工具

无操作系统依赖的基础工具集，供 `task`、`components`、`device`、`peripherals` 共用。所有接口都不分配堆内存，缓冲区由调用方提供。

| 文件 | 内容 |
| ---- | ---- |
| `htd_fifo.c` / `.h` | 环形 FIFO，读写指针回绕安全 |
| `htd_list.c` / `.h` | 双向循环链表 |
| `htd_slist.c` / `.h` | 单向链表 |
| `htd_bitmap.c` / `.h` | 位图置位/清位/查找、popcount |
| `htd_base16.c` / `htd_base32.c` / `htd_base64.c` | 编解码 |
| `htd_tlv.c` / `.h` | TLV 组包/解析 |
| `htd_printf_fmt.c` / `.h` | 轻量格式化输出 |
| `htd_time.c` / `.h` | 时间戳转换、时刻比较 |
| `htd_log.c` / `.h` | 分级日志 |
| `htd_section.c` / `.h` | section 段定义与遍历 |
| `htd_compiler.h` | 编译期宏、对齐、`ASSERT` 等公共定义 |

## 1. FIFO

`htd_fifo_t` 结构字段：`p_name`（调试名）、`p_buff`（用户缓冲）、`buf_size_mask`（`buff_size-1`）、`read_pos`、`write_pos`。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int32_t htd_fifo_init(htd_fifo_t* p_fifo, const char* p_name, uint8_t* p_buff, uint16_t buff_size)` | `0` 成功 | `buff_size` **必须是 2 的幂**，否则打印错误并返回 `-1`（debug 版还会断言） |
| `void htd_fifo_flush(htd_fifo_t* p_fifo)` | — | 读写指针同时归零 |
| `uint32_t htd_fifo_length(const htd_fifo_t* p_fifo)` | 当前数据字节数 | 用 `(write_pos - read_pos)` 计算，指针回绕安全 |
| `uint32_t htd_fifo_remain_len(const htd_fifo_t* p_fifo)` | 剩余空间 | `buff_size - length` |
| `int32_t htd_fifo_read(htd_fifo_t* p_fifo, uint8_t* p_buff, uint32_t buff_size)` | 实读字节数 | 数据被移出 |
| `int32_t htd_fifo_peek(htd_fifo_t* p_fifo, uint8_t* p_buff, uint32_t buff_size)` | 实读字节数 | 只查看，不移出 |
| `int32_t htd_fifo_write(htd_fifo_t* p_fifo, const uint8_t* p_buff, uint32_t buff_len)` | 实写字节数 | 空间不足时只写剩余空间，不覆盖旧数据 |
| `int32_t htd_fifo_put(htd_fifo_t* p_fifo, uint8_t byte)` | `1` 成功 / `0` 满 | 单字节写入 |
| `int32_t htd_fifo_get(htd_fifo_t* p_fifo, uint8_t* p_byte)` | `1` 成功 / `0` 空 | 单字节读出 |

`read` / `peek` 在空队列时返回 0，不区分“空”和“参数错”。

## 2. 链表

### 2.1 双向链表 `htd_list`

节点 `htd_list_node_t { next, prev }`，头节点自身构成环（空链表 `next == prev == head`）。

| 原型 | 说明 |
| ---- | ---- |
| `void htd_list_head_init(htd_list_node_t* p_node)` | 初始化头节点 |
| `void htd_list_node_init(htd_list_node_t* p_node)` | 初始化普通节点 |
| `void htd_list_insert_before(htd_list_node_t* p_new, htd_list_node_t* p_node)` | 插到 `p_node` 前 |
| `void htd_list_insert_after(htd_list_node_t* p_new, htd_list_node_t* p_node)` | 插到 `p_node` 后 |
| `void htd_list_del(htd_list_node_t* p_node)` | 摘除并把节点复位成自环 |
| `void htd_list_replace(htd_list_node_t* p_old, htd_list_node_t* p_new)` | 原位替换 |
| `int htd_list_is_empty(const htd_list_node_t* p_head)` | 非 0 为空 |
| `int htd_list_is_last(const htd_list_node_t* p_list, const htd_list_node_t* p_head)` | 非 0 为最后节点 |

遍历宏：`htd_list_for_each(pos, head)`；删除场景用 `htd_list_for_each_safe(pos, n, head)`；`htd_list_entry(node, type, member)` 取宿主结构。

### 2.2 单链表 `htd_slist`

节点只有 `next`，头节点是哑节点（不存数据）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `void htd_slist_init(htd_slist_t* p_slist)` | — | `next = NULL` |
| `void htd_slist_append(htd_slist_t* p_slist, htd_slist_node_t* p_new_node)` | — | 尾插，**O(n)**，频繁追加建议自己维护尾指针 |
| `void htd_slist_insert(htd_slist_node_t* p_node, htd_slist_node_t* p_new_node)` | — | 插到指定节点之后，O(1) |
| `unsigned int htd_slist_len(const htd_slist_t* p_slist)` | 节点数 | O(n)，不含头节点 |
| `void htd_slist_remove(htd_slist_t* p_slist, htd_slist_t* p_remove_node)` | — | 按地址查找并摘除，O(n)；节点不存在时静默返回 |
| `htd_slist_t* htd_slist_replace(htd_slist_t* p_slist, htd_slist_t* p_replace_node, bool (*compare)(htd_slist_t*, htd_slist_t*))` | 被替换下来的旧节点 / `NULL` | 长度不变；`compare` 返回 `true` 的第一个节点被换掉 |
| `htd_slist_t* htd_slist_first(htd_slist_t* p_slist)` | 首节点 / `NULL` | — |
| `htd_slist_t* htd_slist_tail(htd_slist_t* p_slist)` | 尾节点（空链表返回头节点） | O(n) |
| `htd_slist_t* htd_slist_next(htd_slist_t* p_node)` | 下一节点 | — |
| `int htd_slist_is_empty(htd_slist_t* p_slist)` | 非 0 为空 | — |

遍历宏：`htd_slist_for_each(pos, head)`、`htd_slist_for_each_entry(pos, head, member)`、`htd_slist_first_entry` / `tail_entry`、`htd_container_of` / `htd_slist_entry`。

## 3. 位图

位图按 `uint32_t` 数组组织，`count` 是 **32 位字的个数**（不是 bit 数）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `void htd_bitmap_pos_set(uint32_t* p_table, uint32_t count, uint16_t pos, bool is_enable)` | — | `pos` 为 bit 下标，越界直接返回 |
| `uint32_t htd_bitmap_pos_get(uint32_t* p_table, uint32_t count, uint32_t pos, uint8_t len)` | 取出的位段 | `len` 1~32，`pos` 为起始 bit，跨字时自动拼接 |
| `bool htd_bitmap_pos_is_set(const uint32_t* p_table, uint32_t count, uint16_t pos)` | `true` 置位 | — |
| `uint16_t htd_bitmap_unused_pos_get(uint32_t* p_table, uint32_t count)` | 第一个 0 位下标 / `0xFFFF` | 全满返回 `0xFFFF` |
| `int htd_popcount(uint32_t v)` | 二进制 1 的个数 | 单字 |
| `uint32_t htd_bitmap_popcount(uint32_t* p_table, uint32_t count)` | 总置位数 | — |

## 4. 编解码

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `int htd_base64_encode(const uint8_t* p_src, uint32_t src_len, uint8_t* p_dst, int dst_size)` | 编码字符数（不含 NUL）/ `-1` | `p_dst` 不足时**截断输出**并返回已写字符数（不报错）；只有空指针或 `dst_size<=0` 返回 `-1`。只有还有剩余空间时才补 NUL，按 `返回值-1` 取有效长度会少一个字符 |
| `int htd_base64_decode(const uint8_t* p_src, uint32_t src_len, uint8_t* p_dst, uint32_t dst_size)` | 解码字节数 / `-1` | 忽略 `\r\n`；`dst_size` 不足时截断，不报错；空指针或 `dst_size=0` 返回 `-1` |
| `int htd_base32_encode(const uint8_t* in, int in_len, char* out, int out_size)` | 字符数 / `0` | **不写终止 NUL**，需要字符串时调用方自己补 |
| `int htd_base32_decode(const char* in, int in_len, uint8_t* out, int out_size)` | 字节数 / `0` | 失败返回 0 |
| `int htd_base16_encode(const uint8_t* p_in, uint32_t in_len, uint8_t* p_out, uint32_t out_size)` | 字符数 | 输出小写；`out_size` 必须 ≥ `in_len*2`，不足时只有 `ASSERT`，release 版会越界写，调用方自己保证 |
| `int htd_base16_decode(const uint8_t* p_in, uint32_t in_len, uint8_t* p_out, uint32_t out_size)` | 字节数 / `0` | 只接受 `0-9 / A-F / a-f`，遇非法字符立即返回 0 |

## 5. TLV

数据结构：

```c
typedef uint16_t tlv_int_t;             // key/len 的整数类型，可改
#define HTD_TLV_KEY_MAX         0x7fff

typedef struct {
    tlv_int_t len;
    tlv_int_t key;
    const void* p_val;
} htd_tlv_token_t;
```

在线格式为 `[key 变长][len 变长][value len 字节]`，key 与 len 都用 UTF-8 风格的 1~3 字节变长编码（`0xxxxxxx` / `110xxxxx xxxxxxxx` / `1110xxxx ...`）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_tlv_token_t htd_tlv_token_find(tlv_int_t find_key, const uint8_t* p_in, uint32_t in_len)` | token；未找到时 `len=0` | 只找第一个匹配项，`p_val` 指向输入缓冲内部，不拷贝 |
| `uint32_t htd_tlv_token_parser(htd_tlv_token_t* p_token, uint32_t token_count, const uint8_t* p_in, uint32_t in_len, uint32_t* out_len)` | 实际解析出的 token 数 | `p_token` 为输出数组；`out_len` 返回消耗的输入字节数，可传 `NULL`；遇到截断的 key/len/value 立即停止 |
| `uint32_t htd_tlv_token_serialize(const htd_tlv_token_t* p_token, uint32_t token_count, uint8_t* p_out, uint32_t out_size)` | 实际写入字节数 | 空间不足时**整条 token 不写**并停止，不会写半条 |
| `uint32_t htd_tlv_token_parser_one(htd_tlv_token_t* p_token, const uint8_t* p_in, uint32_t in_len)` | 消耗字节数 / `0` | 单条解析，便于流式遍历 |
| `uint32_t htd_tlv_token_serialize_one(const htd_tlv_token_t* p_token, uint8_t* p_out, uint32_t out_size)` | 写入字节数 | 单条序列化 |
| `int32_t htd_tlv_token_intval_get(const htd_tlv_token_t* p_token)` | 有符号整数值 / `0` | 只支持 `len=1/2/4`，其它长度打印错误并返回 0 |

使用要点：

- `p_val` 指向输入缓冲，解析后输入缓冲不能提前释放或改写；
- `len` 字段是 `tlv_int_t`，单条 value 上限 65535，实际业务建议 ≤ 512；
- 编码时 key 上限 `HTD_TLV_KEY_MAX`，超过会断言（release 版断言被编掉，行为未定义）。

## 6. 时间

结构体 `htd_time_t` 使用位域压缩：`year:12`（`BASE_YEAR+`）、`month:4`、`day:5`、`hour:5`、`min:6`，另有 `second`、`wday`（0=周日）。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `uint8_t htd_month_days(uint8_t lpyr, uint8_t mon)` | 当月天数 | `lpyr` 非 0 表示闰年 |
| `htd_time_t htd_timestamps2time(uint32_t timestamps, htd_time_t* p_time)` | 结构体副本 | Unix 秒 → 年月日时分秒 |
| `uint32_t htd_time2timestamps(htd_time_t* p_time)` | Unix 秒 | 年月日时分秒 → 时间戳 |
| `void htd_timestamps2ymd(uint32_t timestamps, uint16_t* p_year, uint8_t* p_month, uint8_t* p_day)` | — | 只取年月日 |
| `uint32_t htd_today_first_timestamps(uint32_t timestamps)` | 当天 00:00:00 | — |
| `uint8_t htd_timestamps2week(uint32_t timestamps)` | 0~6，0=周日 | — |
| `uint32_t htd_timestamps2day(uint32_t timestamps)` | 1970 起的天数 | — |
| `uint8_t htd_timestamps2hour / _minute(uint32_t)` | 时 / 分 | — |
| `bool htd_timestamps_is_in_range(uint32_t ts, uint8_t sh, uint8_t sm, uint8_t eh, uint8_t em)` | 是否在当天区间内 | 起止时刻按“今天”解释 |
| `uint32_t htd_timestamps_distance(uint32_t ts, uint8_t hour, uint8_t minute)` | 距目标时刻的秒数 | **相同时刻返回 0**；要“明天同一时刻”自行加 `ONEDAY_SECONDS` |
| `htd_time_t htd_time_after_nday_get(const htd_time_t* p_time, int16_t n)` | 新时间 | `n` 可为负 |
| `int htd_date_compare(const htd_time_t* p_fst, const htd_time_t* p_snd)` | `<0 / 0 / >0` | 只比到天 |
| `bool htd_timestamps_is_same_week(uint32_t t1, uint32_t t2, uint8_t week_start)` | 同一周 | `week_start`：0=周日 … 6=周六 |
| `bool htd_timestamps_is_same_day(uint32_t t1, uint32_t t2)` | 同一天 | — |

## 7. 日志与打印

`htd_log.h` 提供分级宏，级别由 `DEBUG_LVL` 控制：`1` error、`2` warning、`3` debug、`4` log；`DEBUG_TAG` 作为模块前缀。

| 宏 | 说明 |
| ---- | ---- |
| `print_error(fmt, ...)` / `gui_error` | 红色，`DEBUG_LVL >= 1` 才编译 |
| `print_warning(fmt, ...)` / `gui_warning` | 黄色，`DEBUG_LVL >= 2` |
| `print_debug(fmt, ...)` / `gui_debug` | `DEBUG_LVL >= 3` 且非 `HTD_VER_RELEASE` |
| `print_log(fmt, ...)` / `gui_log` | `DEBUG_LVL >= 4` 且非 `HTD_VER_RELEASE` |
| `print_hex(tag, buff, len)` / `gui_print_hex` | 十六进制打印 |
| `htd_print(fmt, ...)` | 输出后端：`HTD_CONSOLE_ENABLE` 走控制台、`HTD_LIB_USE_SEGGER_RTT` 走 RTT、否则回落 `printf` |

`htd_print_hex(p_tag, p_buff, buff_len)` 与 `htd_hexdump(p_data, data_len)` 为函数实现；`htd_hexdump` 带地址与 ASCII 对照。

格式化输出能力由 `HTD_PRINTF_SUPPORT_FLOAT` 等宏裁剪，浮点大量程场景精度有限（已知限制，未改）。

## 8. section 遍历

`htd_section.h` 适配 ARMCC / ARMCLANG / GCC / IAR / MSVC，提供 `HTD_SECTION`、`HTD_SECTION_ITEM_REGISTER`、`HTD_SECTION_START_ADDR/END_ADDR`、`HTD_SECTION_ITEM_COUNT` 等。

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `const uint32_t* htd_section_first_item_get(const uint32_t* p_start, const uint32_t* p_end)` | 首个非空条目 / `NULL` | MSVC 下 section 有 0 填充，需要跳过；其它工具链直接返回 `p_start` |
| `const uint32_t* htd_section_next_item_get(const uint32_t* p_item, const uint32_t* p_end, uint32_t item_size)` | 下一条目 / `NULL` | **`item_size` 是条目字节大小**，内部按字节步长前进，32/64 位通用；MSVC 下跳过 0 填充 |

注意：`item_size` 必须传 `sizeof(条目类型)`，不要再按“元素个数 × 指针宽度”计算。

## 9. 测试

fifo、list/slist、bitmap、base16/32/64、tlv、时间、printf 均有 PC 侧全量用例，x64/x86 双架构 0 失败；TLV 单独复测 344 项、0 失败。
