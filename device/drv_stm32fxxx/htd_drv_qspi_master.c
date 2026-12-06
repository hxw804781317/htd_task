// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL   4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG   "drv.qspim"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_drv_gpio.h"

#if defined(BSP_USING_QSPIM1) && defined(QUADSPI)
//////////////////////////////////////////////////////////////////////
/*
 * STM32F4/F7 QUADSPI(间接模式) 总线驱动
 *
 * 和普通 SPI 驱动的主要差别：
 * 1. 一次事务 = HAL_QSPI_Command() + HAL_QSPI_Transmit()/HAL_QSPI_Receive()。
 *    命令/地址/dummy/数据这四段是由硬件按 CCR 里的 IMODE/ADMODE/DCYC/DMODE 自动拼出来的，
 *    正好对上 spim_lines_xfer_t 的语义，所以 htd_spim_xfer_lines() 可以零拷贝映射过来。
 * 2. NCS 由外设硬件控制：事务开始时自动拉低、传输结束自动拉高。GPIO 语义的 pin_cs 在这里
 *    只用来校验接法是否和硬件 NCS 脚一致，不会把该脚配成普通输出（那样会破坏复用）。
 * 3. 一条间接事务只能单方向（写或读）；tx 和 rx 同时给会返回 -ERROR_CODE_INVALID_PARAM。
 * 4. 目前是轮询(阻塞)收发，没有走 DMA；FIFO 阈值固定 4 字节。
 * 5. F4/F7 全系只有一个 QUADSPI 实例，所以这里只注册 qspim1；H7 那种双 QUADSPI 的
 *    芯片要用另一份驱动(HAL 接口不同)。
 *
 * 时钟：QUADSPI_CK = QUADSPI 内核时钟 / (ClockPrescaler + 1)。内核时钟默认取 HCLK，
 *      如果板级代码通过 RCC_DCKCFGR2(或 F4 的 DCKCFGR) 把 QSPISEL 切到 PLL48CLK，
 *      需要同步修改 qspim_clock_freq_get()，否则分频算出来的实际频率会偏。
 * 采样：Init 里固定 HALFCYCLE，速度高时比 NOCYCLE 稳；若器件手册给的 dummy 数是
 *      按 NOCYCLE 定义的，切到 HALFCYCLE 后一般要减 1 个 dummy。
 */
#define QSPIM_TIMEOUT_MS            2000            // 单次 HAL 调用超时(ms)
#define QSPIM_FIFO_THRESHOLD        4               // 间接模式 FIFO 阈值，范围 1~32
#define QSPIM_DUMMY_CLOCKS_MAX      31              // DCYC 只有 5 bit
#define QSPIM_INVALID_MODE          0xFFFFFFFFUL

// 默认 FLASH 容量(字节)，只影响 FSIZE 字段；间接模式访问不受 FSIZE 限制，
// 32MB 足够覆盖常见 SPI NAND/NOR。需要更精确可按板子覆盖该宏。
#ifndef BSP_QSPIM_FLASH_SIZE
    #define BSP_QSPIM_FLASH_SIZE    0x2000000UL
#endif

enum {
    QSPIM1_INDEX,
    QSPIM_ENABLE_COUNT,
};

typedef struct {
    QUADSPI_TypeDef *Instance;
    pin_num_t pin_clk;                          // CLK
    pin_num_t pin_ncs;                          // 硬件 NCS(BK1_NCS)
    pin_num_t pin_io0;                          // IO0(DQ0)
    pin_num_t pin_io1;                          // IO1(DQ1)
    pin_num_t pin_io2;                          // IO2(DQ2)
    pin_num_t pin_io3;                          // IO3(DQ3)
    uint32_t flash_size;                        // FLASH 容量(字节)，用于算 FSIZE
    int32_t (*pin_af_handle)(pin_num_t pin_clk, pin_num_t pin_ncs, pin_num_t pin_io0,
                             pin_num_t pin_io1, pin_num_t pin_io2, pin_num_t pin_io3);
}stm_qspim_config_t;

typedef struct {
    uint8_t reference;                          // 打开引用计数
    uint8_t max_lines;                          // 该总线允许的最大线宽 1/2/4
}stm_qspim_info_t;

typedef struct {
    QSPI_HandleTypeDef handle;                  // 这个变量必须放在最前面
    spim_handle_t* who;
    const stm_qspim_config_t* qspim_config;
    stm_qspim_info_t* p_info;
    htd_mutex_lock_t *lock;
}qspim_object_t;
static qspim_object_t m_qspim_object[QSPIM_ENABLE_COUNT];

//////////////////////////////////////////////////////////////////////
// @brief 获取 QUADSPI 的输入时钟频率(AHB)
static uint32_t qspim_clock_freq_get(void)
{
    return HAL_RCC_GetHCLKFreq();
}

// @brief 根据目标频率算分频系数; QUADSPI_CK = AHB / (ClockPrescaler + 1)
static uint32_t qspim_prescaler_get(uint32_t freq_hz)
{
    uint32_t qspi_clock = qspim_clock_freq_get();
    if (freq_hz == 0 || qspi_clock == 0) {
        return 0;
    }
    for (uint32_t prescaler = 0; prescaler <= 0xFF; ++prescaler) {
        if ((qspi_clock / (prescaler + 1)) <= freq_hz) {
            return prescaler;
        }
    }
    return 0xFF;
}

// @brief FLASH 容量(字节) 换算 FSIZE；容量 = 2^(FSIZE+1)
static uint32_t qspim_flash_size_to_fsize(uint32_t flash_size)
{
    uint32_t fsize = 0;
    if (flash_size <= 2) {
        return 0;
    }
    while (fsize < 31) {
        if (((uint32_t)1 << (fsize + 1)) >= flash_size) {
            break;
        }
        fsize++;
    }
    return fsize;
}

// @brief 线宽 -> 命令阶段模式(命令阶段只支持单线)
static uint32_t qspim_instruction_mode_get(uint8_t lines)
{
    switch (lines) {
        case SPIM_LINE_SINGLE:  return QSPI_INSTRUCTION_1_LINE;
        case SPIM_LINE_DUAL:    return QSPI_INSTRUCTION_2_LINES;
        case SPIM_LINE_QUAD:    return QSPI_INSTRUCTION_4_LINES;
        default:                return QSPIM_INVALID_MODE;
    }
}

// @brief 线宽 -> 地址阶段模式
static uint32_t qspim_address_mode_get(uint8_t lines)
{
    switch (lines) {
        case SPIM_LINE_SINGLE:  return QSPI_ADDRESS_1_LINE;
        case SPIM_LINE_DUAL:    return QSPI_ADDRESS_2_LINES;
        case SPIM_LINE_QUAD:    return QSPI_ADDRESS_4_LINES;
        default:                return QSPIM_INVALID_MODE;
    }
}

// @brief 线宽 -> 数据阶段模式
static uint32_t qspim_data_mode_get(uint8_t lines)
{
    switch (lines) {
        case SPIM_LINE_SINGLE:  return QSPI_DATA_1_LINE;
        case SPIM_LINE_DUAL:    return QSPI_DATA_2_LINES;
        case SPIM_LINE_QUAD:    return QSPI_DATA_4_LINES;
        default:                return QSPIM_INVALID_MODE;
    }
}

// @brief 地址字节数 -> 地址长度
static uint32_t qspim_address_size_get(uint8_t addr_bytes)
{
    switch (addr_bytes) {
        case 1:  return QSPI_ADDRESS_8_BITS;
        case 2:  return QSPI_ADDRESS_16_BITS;
        case 3:  return QSPI_ADDRESS_24_BITS;
        case 4:  return QSPI_ADDRESS_32_BITS;
        default: return QSPIM_INVALID_MODE;
    }
}

// @brief 把 spim_lines_xfer_t 翻译成 QSPI_CommandTypeDef
// @return 0 成功; 负的错误码
static int32_t qspim_command_build(qspim_object_t* p_object, const spim_lines_xfer_t* p_xfer,
                                   QSPI_CommandTypeDef* p_cmd)
{
    uint32_t data_len = 0;

    ASSERT(p_object);
    ASSERT(p_xfer);
    ASSERT(p_cmd);
    ASSERT(p_object->p_info);

    // 命令阶段固定单线（器件侧约定）；cmd_lines == 0 表示这次事务没有命令阶段
    if (p_xfer->cmd_lines == 0) {
        // 无命令阶段：driver 内部 spim_xfer 兼容路径用
    } else if (p_xfer->cmd_lines != SPIM_LINE_SINGLE) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    if (p_xfer->addr_bytes > 4) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    if (p_xfer->dummy_clocks > QSPIM_DUMMY_CLOCKS_MAX) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    // 一条间接事务只能单向传输
    if (p_xfer->tx_len && p_xfer->rx_len) {
        return -ERROR_CODE_INVALID_PARAM;
    }
    if (p_xfer->tx_len) {
        if (p_xfer->tx == NULL) {
            return -ERROR_CODE_INVALID_PARAM;
        }
        data_len = p_xfer->tx_len;
    } else if (p_xfer->rx_len) {
        if (p_xfer->rx == NULL) {
            return -ERROR_CODE_INVALID_PARAM;
        }
        data_len = p_xfer->rx_len;
    }

    // 线宽不能超过该总线的能力
    if ((p_xfer->addr_lines > p_object->p_info->max_lines) ||
        (p_xfer->data_lines > p_object->p_info->max_lines)) {
        return -ERROR_CODE_NOT_SUPPORTED;
    }

    htd_memset(p_cmd, 0, sizeof(QSPI_CommandTypeDef));

    p_cmd->Instruction = p_xfer->command;
    if (p_xfer->cmd_lines == 0) {
        p_cmd->InstructionMode = QSPI_INSTRUCTION_NONE;
    } else {
        p_cmd->InstructionMode = qspim_instruction_mode_get(p_xfer->cmd_lines);
        if (p_cmd->InstructionMode == QSPIM_INVALID_MODE) {
            return -ERROR_CODE_INVALID_PARAM;
        }
    }

    p_cmd->Address = p_xfer->address;
    if (p_xfer->addr_bytes) {
        p_cmd->AddressSize = qspim_address_size_get(p_xfer->addr_bytes);
        p_cmd->AddressMode = qspim_address_mode_get(p_xfer->addr_lines);
        if (p_cmd->AddressSize == QSPIM_INVALID_MODE || p_cmd->AddressMode == QSPIM_INVALID_MODE) {
            return -ERROR_CODE_INVALID_PARAM;
        }
    } else {
        // 没有地址阶段时 HAL 不校验 AddressSize，给个合法值即可
        p_cmd->AddressSize = QSPI_ADDRESS_8_BITS;
        p_cmd->AddressMode = QSPI_ADDRESS_NONE;
    }

    p_cmd->AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
    p_cmd->AlternateBytesSize = QSPI_ALTERNATE_BYTES_8_BITS;
    p_cmd->AlternateBytes = 0;
    p_cmd->DummyCycles = p_xfer->dummy_clocks;

    if (data_len) {
        p_cmd->DataMode = qspim_data_mode_get(p_xfer->data_lines);
        if (p_cmd->DataMode == QSPIM_INVALID_MODE) {
            return -ERROR_CODE_INVALID_PARAM;
        }
        p_cmd->NbData = data_len;
    } else {
        p_cmd->DataMode = QSPI_DATA_NONE;
        p_cmd->NbData = 0;
    }

    p_cmd->DdrMode = QSPI_DDR_MODE_DISABLE;
    p_cmd->DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY;
    p_cmd->SIOOMode = QSPI_SIOO_INST_EVERY_CMD;
    return 0;
}

// @brief 执行一条完整事务(命令 + 地址 + dummy + 数据)
// @return 成功返回读到的字节数(没有读数据为 0)，失败返回负的错误码
static int32_t qspim_transaction_exec(qspim_object_t* p_object, const spim_lines_xfer_t* p_xfer)
{
    QSPI_CommandTypeDef cmd;
    int32_t ret = qspim_command_build(p_object, p_xfer, &cmd);
    if (ret != 0) {
        return ret;
    }

    if (HAL_OK != HAL_QSPI_Command(&p_object->handle, &cmd, QSPIM_TIMEOUT_MS)) {
        print_error("qspi command failed. cmd=0x%02x", p_xfer->command);
        HAL_QSPI_Abort(&p_object->handle);
        return -ERROR_CODE_FAILED;
    }

    // 只有命令/地址、没有数据段时，HAL 在 Command 里已经等到了 TC
    if (cmd.DataMode == QSPI_DATA_NONE) {
        return 0;
    }

    if (p_xfer->tx_len) {
        if (HAL_OK != HAL_QSPI_Transmit(&p_object->handle, (uint8_t*)p_xfer->tx, QSPIM_TIMEOUT_MS)) {
            print_error("qspi write failed. cmd=0x%02x, len=%u", p_xfer->command, p_xfer->tx_len);
            HAL_QSPI_Abort(&p_object->handle);
            return -ERROR_CODE_FAILED;
        }
        return 0;
    }

    if (HAL_OK != HAL_QSPI_Receive(&p_object->handle, p_xfer->rx, QSPIM_TIMEOUT_MS)) {
        print_error("qspi read failed. cmd=0x%02x, len=%u", p_xfer->command, p_xfer->rx_len);
        HAL_QSPI_Abort(&p_object->handle);
        return -ERROR_CODE_FAILED;
    }
    return (int32_t)p_xfer->rx_len;
}

// @brief 打开
static int32_t drv_qspim_open(spim_handle_t *p_handle)
{
    ASSERT(p_handle != NULL);

    qspim_object_t* p_object = (qspim_object_t*)p_handle->p_dev->p_object;
    if (p_object->lock == NULL) {
        p_object->lock = htd_mutex_lock_create(p_handle->p_dev->p_name);
        ASSERT(p_object->lock);
    }

    htd_mutex_lock(p_object->lock);
    const spim_user_config_t* p_user_config = p_handle->p_user_config;

    // QUADSPI 只支持 8bit、MSB first、CKMODE 0/3
    if (p_user_config->data_width != 8) {
        print_error("qspi only support 8bit data width. width=%u", p_user_config->data_width);
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    if (p_user_config->is_bit_order_msb == false) {
        print_error("qspi only support msb first.");
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_NOT_SUPPORTED;
    }
    if (p_user_config->mode == SPIM_MODE_1 || p_user_config->mode == SPIM_MODE_2) {
        print_error("qspi only support mode 0/3. mode=%u", p_user_config->mode);
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_NOT_SUPPORTED;
    }

    // NCS 由硬件驱动，pin_cs 只做接法校验
    if (p_user_config->pin_cs != PIN_NUM_INVALID &&
        p_user_config->pin_cs != p_object->qspim_config->pin_ncs) {
        print_warning("qspi ncs is driven by hardware, ignore pin_cs=%u", p_user_config->pin_cs);
    }

    spim_handle_t* p_prev = p_object->who;
    if (p_prev) {
        ASSERT(p_object->p_info);
        if (p_prev == p_handle) {
            print_error("qspi slave device is opened.");
            htd_mutex_unlock(p_object->lock);
            return -ERROR_CODE_INVALID_STATE;
        }
        p_object->p_info->reference++;
        htd_mutex_unlock(p_object->lock);
        return 0;
    }

    // 引脚优先用上层配置，没填则用驱动内默认值
    const stm_qspim_config_t* p_config = p_object->qspim_config;
    pin_num_t pin_clk = (p_user_config->pin_sck != PIN_NUM_INVALID) ? p_user_config->pin_sck : p_config->pin_clk;
    pin_num_t pin_ncs = (p_user_config->pin_cs != PIN_NUM_INVALID) ? p_user_config->pin_cs : p_config->pin_ncs;
    pin_num_t pin_io0 = (p_user_config->pin_mosi != PIN_NUM_INVALID) ? p_user_config->pin_mosi : p_config->pin_io0;
    pin_num_t pin_io1 = (p_user_config->pin_miso != PIN_NUM_INVALID) ? p_user_config->pin_miso : p_config->pin_io1;
    pin_num_t pin_io2 = (p_user_config->pin_io2 != PIN_NUM_INVALID) ? p_user_config->pin_io2 : p_config->pin_io2;
    pin_num_t pin_io3 = (p_user_config->pin_io3 != PIN_NUM_INVALID) ? p_user_config->pin_io3 : p_config->pin_io3;
    uint8_t max_lines = p_user_config->max_lines ? p_user_config->max_lines : SPIM_LINE_SINGLE;
    if (max_lines != SPIM_LINE_SINGLE && max_lines != SPIM_LINE_DUAL && max_lines != SPIM_LINE_QUAD) {
        print_error("invalid max_lines=%u", max_lines);
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_INVALID_PARAM;
    }
    // 四线必须把 IO2/IO3 接出来
    if (max_lines == SPIM_LINE_QUAD && (pin_io2 == PIN_NUM_INVALID || pin_io3 == PIN_NUM_INVALID)) {
        print_error("quad mode need io2/io3 pin.");
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_INVALID_PARAM;
    }
    if (pin_clk == PIN_NUM_INVALID || pin_ncs == PIN_NUM_INVALID || pin_io0 == PIN_NUM_INVALID) {
        print_error("qspi clk/ncs/io0 pin is not configured.");
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_INVALID_PARAM;
    }

    // 使能时钟 + 复用引脚
    drv_clock_qspi_enable(p_config->Instance, true);
    if (p_config->pin_af_handle &&
        p_config->pin_af_handle(pin_clk, pin_ncs, pin_io0, pin_io1, pin_io2, pin_io3) < 0) {
        print_warning("qspi pin af config failed, check BSP_QSPIM1_PIN_*.");
    }

    QSPI_HandleTypeDef* p_qspi_handle = &p_object->handle;
    htd_memset(p_qspi_handle, 0, sizeof(QSPI_HandleTypeDef));
    p_qspi_handle->Instance = p_config->Instance;
    p_qspi_handle->Init.ClockPrescaler = qspim_prescaler_get(p_user_config->freq_hz);
    p_qspi_handle->Init.FifoThreshold = QSPIM_FIFO_THRESHOLD;
    // 高速时用 1/2 周期采样，抵消外部走线延迟
    p_qspi_handle->Init.SampleShifting = QSPI_SAMPLE_SHIFTING_HALFCYCLE;
    p_qspi_handle->Init.FlashSize = qspim_flash_size_to_fsize(p_config->flash_size);
    // CS 拉高至少要 2 个时钟，部分 SPI NAND 要求更久，可按器件手册改成 3~8
    p_qspi_handle->Init.ChipSelectHighTime = QSPI_CS_HIGH_TIME_2_CYCLE;
    p_qspi_handle->Init.ClockMode = (p_user_config->mode == SPIM_MODE_3) ? QSPI_CLOCK_MODE_3 : QSPI_CLOCK_MODE_0;
    p_qspi_handle->Init.FlashID = QSPI_FLASH_ID_1;
    p_qspi_handle->Init.DualFlash = QSPI_DUALFLASH_DISABLE;
    p_qspi_handle->State = HAL_QSPI_STATE_RESET;
    print_debug("qspi prescaler=%u, fsize=%u, mode=%u, max_lines=%u",
                p_qspi_handle->Init.ClockPrescaler, p_qspi_handle->Init.FlashSize,
                p_qspi_handle->Init.ClockMode, max_lines);
    if (HAL_QSPI_Init(p_qspi_handle) != HAL_OK) {
        drv_clock_qspi_enable(p_config->Instance, false);
        print_error("qspi init failed.");
        htd_mutex_unlock(p_object->lock);
        return -ERROR_CODE_FAILED;
    }

    p_object->p_info = (stm_qspim_info_t*)htd_drv_malloc(sizeof(stm_qspim_info_t));
    ASSERT(p_object->p_info);
    htd_memset(p_object->p_info, 0, sizeof(stm_qspim_info_t));
    p_object->p_info->reference = 1;
    p_object->p_info->max_lines = max_lines;
    p_object->who = p_handle;
    htd_mutex_unlock(p_object->lock);
    return 0;
}

// @brief 关闭
static int32_t drv_qspim_close(spim_handle_t *p_handle)
{
    int32_t ret = ERROR_CODE_SUCCESS;
    qspim_object_t* p_object = (qspim_object_t*)p_handle->p_dev->p_object;
    if (p_object->lock == NULL) {
        return -ERROR_CODE_INVALID_STATE;
    }
    htd_mutex_lock(p_object->lock);
    stm_qspim_info_t* p_info = p_object->p_info;
    if (p_info) {
        if (p_info->reference <= 1) {
            HAL_QSPI_Abort(&p_object->handle);
            HAL_QSPI_DeInit(&p_object->handle);
            // 禁用时钟
            drv_clock_qspi_enable(p_object->qspim_config->Instance, false);
            p_object->who = NULL;
            p_info->reference = 0;
            htd_drv_free(p_info);
            p_object->p_info = NULL;
        } else {
            p_info->reference--;
            ret = -ERROR_CODE_COMPLETED;
        }
    }
    htd_mutex_unlock(p_object->lock);
    return ret;
}

// @brief 按线宽收发一条完整事务(命令 + 地址 + dummy + 数据)
static int32_t drv_qspim_xfer_lines(spim_handle_t* p_handle, const spim_lines_xfer_t* p_xfer)
{
    ASSERT(p_handle != NULL);
    if (p_xfer == NULL) {
        return -ERROR_CODE_INVALID_PARAM;
    }

    qspim_object_t* p_object = (qspim_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->who == NULL) {
        print_error("qspi bus is not opened.");
        return -ERROR_CODE_INVALID_STATE;
    }

    htd_mutex_lock(p_object->lock);
    int32_t ret = qspim_transaction_exec(p_object, p_xfer);
    htd_mutex_unlock(p_object->lock);
    return ret;
}

// @brief 收发控制, 返回发送的个数
// @note  QSPI 的 NCS 由硬件按事务自动拉高，无法跨 msg 一直保持低电平；
//        需要"命令+地址+数据"连在一起发请用 htd_spim_xfer_lines()
static int32_t drv_qspim_xfer(spim_handle_t* p_handle, spim_msg_t* p_msg, uint32_t msg_count)
{
    ASSERT(p_handle != NULL);
    ASSERT(p_msg != NULL);

    qspim_object_t* p_object = (qspim_object_t*)p_handle->p_dev->p_object;
    if (p_object->p_info == NULL || p_object->who == NULL) {
        print_error("qspi bus is not opened.");
        return -ERROR_CODE_INVALID_STATE;
    }

    int32_t ret = (int32_t)msg_count;
    htd_mutex_lock(p_object->lock);
    while (msg_count--) {
        spim_lines_xfer_t xfer;
        htd_memset(&xfer, 0, sizeof(spim_lines_xfer_t));
        xfer.cmd_lines = 0;                     // 没有命令阶段
        xfer.addr_bytes = 0;
        xfer.addr_lines = SPIM_LINE_SINGLE;
        xfer.data_lines = SPIM_LINE_SINGLE;
        xfer.dummy_clocks = 0;
        if (p_msg->flags & SPIM_MSG_FLAG_TX) {
            xfer.tx = p_msg->buff;
            xfer.tx_len = p_msg->len;
        } else {
            xfer.rx = p_msg->buff;
            xfer.rx_len = p_msg->len;
        }
        int32_t err = qspim_transaction_exec(p_object, &xfer);
        if (err < 0) {
            ret = err;
            break;
        }
        p_msg++;
    }
    htd_mutex_unlock(p_object->lock);
    return ret;
}

// @brief 控制句柄
int32_t drv_qspim_ctrl(void* handle, uint32_t cmd, void* p_param, uint32_t param_len)
{
    spim_handle_t* p_handle = (spim_handle_t*)handle;
    if (cmd == HTD_SPIM_CMD_OPEN) {
        return drv_qspim_open(p_handle);
    } else if (cmd == HTD_SPIM_CMD_CLOSE) {
        return drv_qspim_close(p_handle);
    } else if (cmd == HTD_SPIM_CMD_XFER) {
        return drv_qspim_xfer(p_handle, (spim_msg_t*)p_param, param_len);
    } else if (cmd == HTD_SPIM_CMD_XFER_LINES) {
        return drv_qspim_xfer_lines(p_handle, (const spim_lines_xfer_t*)p_param);
    } else {
        return (-ERROR_CODE_NOT_FOUND);
    }
}


//////////////////////////////////////////////////////////////////////
// QUADSPI1 的引脚默认按 STM32F4/F7 评估板接法，实际板子不一样时用下面的宏覆盖
#ifndef BSP_QSPIM1_PIN_CLK
    #define BSP_QSPIM1_PIN_CLK      PIN_NUM_GET(B, 2)
#endif
#ifndef BSP_QSPIM1_PIN_NCS
    #define BSP_QSPIM1_PIN_NCS      PIN_NUM_GET(B, 6)
#endif
#ifndef BSP_QSPIM1_PIN_IO0
    #define BSP_QSPIM1_PIN_IO0      PIN_NUM_GET(D, 11)
#endif
#ifndef BSP_QSPIM1_PIN_IO1
    #define BSP_QSPIM1_PIN_IO1      PIN_NUM_GET(D, 12)
#endif
#ifndef BSP_QSPIM1_PIN_IO2
    #define BSP_QSPIM1_PIN_IO2      PIN_NUM_GET(D, 13)
#endif
#ifndef BSP_QSPIM1_PIN_IO3
    #define BSP_QSPIM1_PIN_IO3      PIN_NUM_GET(E, 2)
#endif

const static stm_qspim_config_t m_qspim1_config = {
    .Instance = QUADSPI,
    .pin_clk = BSP_QSPIM1_PIN_CLK,
    .pin_ncs = BSP_QSPIM1_PIN_NCS,
    .pin_io0 = BSP_QSPIM1_PIN_IO0,
    .pin_io1 = BSP_QSPIM1_PIN_IO1,
    .pin_io2 = BSP_QSPIM1_PIN_IO2,
    .pin_io3 = BSP_QSPIM1_PIN_IO3,
    .flash_size = BSP_QSPIM_FLASH_SIZE,
    .pin_af_handle = drv_pin_af_qspi1,
};
HTD_DEV_REGISTER(qspim1, HTD_SPIM_DEV_IDENTIFY, drv_qspim_ctrl, &m_qspim_object[QSPIM1_INDEX]);


// @brief 驱动初始化(只清对象，真正配置在 open 里做)
static int32_t drv_qspim_init(void)
{
    for (uint32_t i = 0; i < ARRAY_COUNT(m_qspim_object); ++i) {
        htd_memset(&m_qspim_object[i], 0, sizeof(qspim_object_t));
    }
    m_qspim_object[QSPIM1_INDEX].qspim_config = &m_qspim1_config;
    print_debug("drv qspim init.");
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_qspim_init);
#endif /*defined(BSP_USING_QSPIM1) && defined(QUADSPI)*/
