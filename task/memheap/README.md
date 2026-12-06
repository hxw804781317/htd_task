# task/memheap 内存堆

分两层：

- `htd_memheap_ff.c`：首次适配（first-fit）的堆算法，管理一段连续内存；
- `htd_memheap_sram_dev.c`：在多块内存上做“设备注册 + 路由 + 全局锁”，并给出 `htd_malloc / htd_free` 这套宏。

## 1. 数据结构

```c
typedef struct htd_memheap_dev_s htd_memheap_dev_t;

typedef void* (*memheap_alloc_handle_t)(htd_memheap_dev_t* p_dev, size_t size, void* func);
typedef void* (*memheap_realloc_handle_t)(htd_memheap_dev_t* p_dev, void* ptr, size_t newsize, void* fun);
typedef void  (*memheap_free_handle_t)(void* ptr);
typedef int32_t (*memheap_ctrl_handle_t)(htd_memheap_dev_t* p_dev, htd_heap_cmd_t cmd, void* param, uint32_t param_len);

struct htd_memheap_dev_s {
    void* p_heap;                          // 堆私有上下文（首次适配层自己分配）
    memheap_alloc_handle_t alloc_handle;
    memheap_realloc_handle_t realloc_handle;
    memheap_free_handle_t free_handle;
    memheap_ctrl_handle_t ctrl_handle;
};
```

控制命令（`ctrl_handle` 的 `cmd`）：`HTD_MEMHEAP_CMD_DUMP`（打印布局）、`HTD_MEMHEAP_CMD_INFO`（取统计）、`HTD_MEMHEAP_CMD_PTR_TEST`（按地址判断是否属于本堆）。`htd_memheap_sram_dump()` 会对每个注册设备发 `DUMP`。

## 2. 接口

| 原型 | 返回 | 说明 |
| ---- | ---- | ---- |
| `htd_memheap_dev_t* htd_memheap_ff_init(void* start_addr, size_t size)` | 堆设备句柄 / `NULL` | 用一段连续内存建堆；空间不够或地址未对齐返回 `NULL` |
| `int32_t htd_memheap_sram_dev_add(htd_memheap_dev_t* p_dev)` | `0` 成功 / `-1` 失败 | 注册设备，默认最多 `HTD_MEMHEAP_SRAM_DEV_COUNT`=2 个；重复注册返回 0；表满返回 -1 |
| `int32_t htd_memheap_sram_dev_del(htd_memheap_dev_t* p_dev)` | `0` / `-1` | 注销设备（不释放堆内存） |
| `void* htd_memheap_sram_malloc(size_t size, void* fun)` | 指针 / `NULL` | 按注册顺序逐个设备尝试；`fun` 只用于调试追踪（通常传 `__func__`） |
| `void* htd_memheap_sram_calloc(uint32_t count, size_t size, void* fun)` | 指针 / `NULL` | 申请后清零，并做乘法溢出检查 |
| `void* htd_memheap_sram_realloc(void* p_ptr, size_t newsize, void* fun)` | 新指针 / `NULL` | 在原设备内扩缩容；`newsize=0` 等价 free；失败时原块保留 |
| `void htd_memheap_sram_free(const void* p_ptr)` | — | 按地址范围找归属设备再释放；`NULL` 直接忽略 |
| `void htd_memheap_sram_dump(void)` | — | 打印所有设备的堆布局与统计 |
| `htd_malloc(size)` / `htd_calloc(count, size)` / `htd_realloc(p, newsize)` / `htd_free(p)` | 同底层 | 宏，自动把 `__func__` 作为 `fun` 传入 |

## 3. 使用要点

- 池地址按指针宽度对齐（4 / 8 字节），大小至少“头部开销 + 2 个块头”：32 位实测最小 80 字节可用，64 位 160 字节；
- 块头 12 字节（32 位）/ 24 字节（64 位），最小分配块 32 字节；小池子效率低（1024 字节的池，32 位只能分出 21 个 32 字节块），建议池 ≥ 1KB；
- 全局锁保护（`htd_sem_lock`），**不要在中断里调用**；
- 设备按注册顺序回落：第一个池不够就试下一个；`realloc` 只能留在原设备，跨设备扩容失败返回 `NULL`（原指针仍有效）；
- `malloc` 空间不足返回 `NULL`；`realloc` 失败返回 `NULL` 且原块不动（数据不丢）；
- `free` 只按地址范围找设备，不做归属校验，传野指针 / 非本堆指针会崩，双重 free 也不拦（release 版 `ASSERT` 会被编掉），调用方要自己保证；
- 裸机版只有“多个内存设备”的概念，没有多调度实例；线程化多实例属于 `htd_os_*` 调度层，不是 memheap 的能力。

## 4. 示例

```c
static uint32_t m_heap_pool[4 * 1024];                  // 16KB 池，天然 4 字节对齐
static htd_memheap_dev_t* m_heap_dev;

void heap_init(void)
{
    m_heap_dev = htd_memheap_ff_init(m_heap_pool, sizeof(m_heap_pool));
    ASSERT(m_heap_dev);
    htd_memheap_sram_dev_add(m_heap_dev);               // 注册后 htd_malloc 才可用
}

void demo(void)
{
    void* p = htd_malloc(128);                          // = htd_memheap_sram_malloc(128, __func__)
    ASSERT(p);
    p = htd_realloc(p, 256);                            // 同设备内扩容
    htd_free(p);
}
```

## 5. 测试

双架构全量验证：32 位 139383 项检查 0 失败，64 位 136619 项检查 0 失败（另含 20 万次随机压力）。
