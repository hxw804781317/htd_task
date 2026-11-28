// Copyright (c) 2026 Daven <804781317@qq.com>
// SPDX-License-Identifier: MIT
#define DEBUG_LVL       4       // 1:error; 2:warning; 3:debug; 4:log
#define DEBUG_TAG       "usbd.cherry"
#include "htd_device.h"
#include "htd_drv_common.h"
#include "htd_drv_clock.h"
#include "htd_dev_usbd.h"



//////////////////////////////////////////////////////////////////////
// 厂商名称
#ifndef BSP_USBD_MENUFATURER_NAME
    #define BSP_USBD_MENUFATURER_NAME   "HTD"
#endif
// 产品名称
#ifndef BSP_USBD_PRODUCT_NAME
    #define BSP_USBD_PRODUCT_NAME       "USBD"
#endif
// 厂商 ID
#ifndef BSP_USBD_VID
    #define BSP_USBD_VID                0x0483
#endif
// 产品 ID
#ifndef BSP_USBD_PID
    #define BSP_USBD_PID                0xFFFF
#endif 


#define USBD_MAX_POWER                  100



#if defined(BSP_USING_USB_DEVICE) && defined(HTD_USING_CHERRYUSB) && 1
//////////////////////////////////////////////////////////////////////
#include "usbd_core.h"
#include "usbd_cdc.h"

#ifndef USB_ENDPOINTS_NUM
    #define USB_ENDPOINTS_NUM           8
#endif
#ifdef CONFIG_USB_HS
    #define CDC_MAX_MPS                 512
#else
    #define CDC_MAX_MPS                 64
#endif
// 节点序号
#define OUT_EP_IDX                      0
#define IN_EP_IDX                       1
#define IRQ_EP_IDX                      2

typedef struct {
    uint8_t dtr_enable;
    uint8_t rts_enable;
    uint32_t baudrate;                      // 波特率
    htd_data_bits_t data_bits;              // 数据位
    htd_stop_bits_t stop_bits;              // 停止位
    htd_parity_t parity;                    // 奇偶校验 UART_PARITY_ODD
    usbd_evt_notify_t evt_notify_handle;    // 通告事件
    
    uint8_t read_buff[CDC_MAX_MPS];
    uint8_t write_buff[CDC_MAX_MPS];
    htd_fifo_t rfifo;
    htd_fifo_t wfifo;
}usbd_cdc_acm_info_t;

typedef struct {
    uint32_t addr;
    usbd_evt_notify_t evt_notify_handle;    // 通告事件
} usbd_dfu_info_t;

typedef struct {
    uint32_t block_count[BSP_USBD_MSC_DEV_COUNT];                 // 块数量
    uint32_t block_size[BSP_USBD_MSC_DEV_COUNT];                  // 块大小
    usbd_evt_notify_t evt_notify_handle;    // 通告事件
} usbd_msc_info_t;

// 
typedef struct {
    usbd_evt_notify_t evt_notify_handle;    // 通告事件
} usbd_mtp_info_t;

#define USBD_INIT_FLAG                  0xA577
typedef struct {
    htd_slist_node_t head;
    uint32_t ep_use_flag;                   // 节点占用标记
    uint32_t class_support;
    uint8_t busid;
    uint16_t init_flag;
    uint8_t* config_descriptor;
#if defined(BSP_USING_USBD_DFU)
    htd_usbd_handle_t* p_dfu;
#endif
} usbd_cherry_object_t;
static usbd_cherry_object_t m_usbd_object;



//////////////////////////////////////////////////////////////////////
// @brief 节点对比
static bool usbd_node_compare(htd_slist_t * p_node1, htd_slist_t * p_node2)
{
    htd_usbd_handle_t* p_handle1 = htd_slist_entry(p_node1, htd_usbd_handle_t, node);
    htd_usbd_handle_t* p_handle2 = htd_slist_entry(p_node2, htd_usbd_handle_t, node);
    return (p_handle1->p_dev == p_handle2->p_dev);
}

// @brief 获取节点序号
static bool usbd_valid_ep_idx_get(usbd_cherry_object_t* p_object, uint8_t *ep_idx, uint32_t count)
{
    uint32_t i;
    uint32_t valid_count = 0;
    for (i=0; i<USB_ENDPOINTS_NUM; ++i) {
        if (__GET_BIT(p_object->ep_use_flag, i) == 0) {
            valid_count++;
        }
    }
    if (count > valid_count) {
        return false;
    }
    
    uint32_t offset = 0;
    for (i=0; i<USB_ENDPOINTS_NUM; ++i) {
        if (__GET_BIT(p_object->ep_use_flag, i) == 0) {
            __SET_BIT(p_object->ep_use_flag, i);
            ep_idx[offset++] = i + 1;
            if (offset >= count) {
                break;
            }
        }
    }
    return true;
}

// @brief 通过接口序号查找
static htd_usbd_handle_t* usbd_handle_find_by_interface_num(usbd_cherry_object_t* p_object, uint8_t interface_num)
{
    uint32_t i;
    htd_usbd_handle_t* who;
    htd_slist_node_t* pos;
    struct usbd_interface* p_intf;
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        p_intf = (struct usbd_interface*)who->interface_info;
        if (p_intf && who->interface_num) {
            for (i=0; i<who->interface_num; ++i) {
                if (p_intf[i].intf_num == interface_num) {
                    return who;
                }
            }
        }
    }
    return NULL;
}

// @brief 通过ep序号查找
static htd_usbd_handle_t* usbd_handle_find_by_ep(usbd_cherry_object_t* p_object, uint8_t ep)
{
    if (ep == 0) {
        return NULL;
    }
    uint32_t i;
    htd_usbd_handle_t* who;
    htd_slist_node_t* pos;
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        for (i=0; i<ARRAY_COUNT(who->ep); ++i) {
            if (who->ep[i] == ep) {
                return who;
            }
        }
    }
    return NULL;
}

// @brief 设备描述符
static const uint8_t *cherryusb_device_descriptor_callback(uint8_t speed)
{
    print_debug("descriptor: device. speed=%d", speed);
    static const uint8_t device_descriptor[] = {
        USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0xEF, 0x02, 0x01, BSP_USBD_VID, BSP_USBD_PID, 0x0100, 0x01)
    };
    return device_descriptor;
}

// @brief 配置描述符
static const uint8_t *cherryusb_config_descriptor_callback(uint8_t speed)
{
    print_debug("descriptor: config");
    return m_usbd_object.config_descriptor;
}

// @brief 设备限定描述符，作用是告知主机，设备在切换到另一种速度时，其设备描述符中的哪些字段会发生变化
static const uint8_t *cherryusb_device_quality_descriptor_callback(uint8_t speed)
{
    print_debug("descriptor: quality");
    // 设备支持高速模式时，发生变化的设备描述符
    static const uint8_t device_quality_descriptor[] = {
        0x0a,
        USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
        0x00,
        0x02,
        0x00,
        0x00,
        0x00,
        CDC_MAX_MPS,
        0x00,
        0x00,
    };
    return device_quality_descriptor;
}

// @brief 字符描述
// @param index 不同值的意思
//        0: 语言ID
//        1: 厂商名称
//        2: 产品名称
//        3: 序列号
static const char *cherryusb_string_descriptor_callback(uint8_t speed, uint8_t index)
{
    //static const char langid_desc[] = { 0x09, 0x04 };
    static const char *string_descriptors[] = {
        "\x09\x04", //langid_desc,                    /* Langid */
        BSP_USBD_MENUFATURER_NAME,      /* Manufacturer */
        BSP_USBD_PRODUCT_NAME,          /* Product */
        "2022123456",                   /* Serial Number */
    };
    print_debug("descriptor: string[%d]", index);
    if (index >= ARRAY_COUNT(string_descriptors)) {
        return NULL;
    }
    return string_descriptors[index];
}


// @brief 更新配置描述符
static void cherryusb_config_descriptor_update(usbd_cherry_object_t* p_object)
{
    uint8_t intf_num = 0;
    uint8_t config_head[9] = {USB_CONFIG_DESCRIPTOR_INIT(0, 0, 0x01, USB_CONFIG_SELF_POWERED, USBD_MAX_POWER)};
    uint16_t config_len = sizeof(config_head);
    
    htd_usbd_handle_t* who;
    htd_slist_node_t* pos;
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        if (who->p_config_descriptor && who->config_descriptor_len) {
            config_len += who->config_descriptor_len;
            intf_num += who->interface_num;
        }
    }
    // 修改长度
    config_head[2] = (config_len) & 0xFF;
    config_head[3] = ((config_len) >> 8) & 0xFF;
    // 修改 intf_num
    config_head[4] = intf_num;

    uint32_t offset = 0;
    uint8_t* p_config_descriptor = htd_drv_malloc(config_len);
    ASSERT(p_config_descriptor);
    htd_memcpy(&p_config_descriptor[offset], config_head, sizeof(config_head));
    offset += sizeof(config_head);
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        if (who->p_config_descriptor && who->config_descriptor_len) {
            htd_memcpy(&p_config_descriptor[offset], who->p_config_descriptor, who->config_descriptor_len);
            offset += who->config_descriptor_len;
        }
    }
    //print_debug("offset=%d, config_len=%d", offset, config_len);
    
    if (p_object->config_descriptor) {
        htd_free(p_object->config_descriptor);
    }
    p_object->config_descriptor = p_config_descriptor;
}

// @brief 配置完成事件处理
static void cherryusb_usbd_configured_evt_handle(usbd_cherry_object_t* p_object)
{
    htd_usbd_handle_t* who;
    htd_slist_node_t* pos;
    usbd_cdc_acm_info_t* p_cdc_acm;
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        if (who->type == HTD_USBD_TYPE_CDC_ACM) {
            who->tx_busy_flag = false;
            p_cdc_acm = (usbd_cdc_acm_info_t*)who->param;
            if (p_cdc_acm) {
                usbd_ep_start_read(p_object->busid, who->ep[OUT_EP_IDX], p_cdc_acm->read_buff, sizeof(p_cdc_acm->read_buff));
            }
        }
    }
}


#if 0
const uint8_t *WINUSB_IFx_WCIDProperties[] = {
    WINUSB_IF0_WCIDProperties,
};

struct usb_msosv1_descriptor msosv1_desc = {
    .string = WCID_StringDescriptor_MSOS,
    .vendor_code = WCID_VENDOR_CODE,
    .compat_id = WINUSB_WCIDDescriptor,
    .comp_id_property = WINUSB_IFx_WCIDProperties,
};
    
const uint8_t bos_descriptor[] = {
    0x05, 0x0f, 0x16, 0x00, 0x02,
    0x07, 0x10, 0x02, 0x06, 0x00, 0x00, 0x00,
    0x0a, 0x10, 0x03, 0x00, 0x0f, 0x00, 0x01, 0x01, 0xf4, 0x01
};
#endif

// 配置
static const struct usb_descriptor m_usbd_descriptor = {
    .device_descriptor_callback = cherryusb_device_descriptor_callback,
    .config_descriptor_callback = cherryusb_config_descriptor_callback,
    .device_quality_descriptor_callback = cherryusb_device_quality_descriptor_callback,
    .string_descriptor_callback = cherryusb_string_descriptor_callback,
    //.bos_descriptor = ,
    //.msosv1_descriptor = ,
};

// @brief 事件回调
static void cherryusb_usbd_event_handler(uint8_t busid, uint8_t event)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    ASSERT(p_object->busid == busid);
    print_debug("---event=%d", event);
    switch (event) {
        case USBD_EVENT_RESET:
            print_warning("evt: reset");
            break;
        case USBD_EVENT_CONNECTED:
            print_debug("---connected---");
            break;
        case USBD_EVENT_DISCONNECTED:
            print_debug("---disconnected---");
            break;
        case USBD_EVENT_RESUME:
            print_debug("--resume--");
            break;
        case USBD_EVENT_SUSPEND:
            print_debug("--suspend--");
            break;
        case USBD_EVENT_CONFIGURED:
            cherryusb_usbd_configured_evt_handle(p_object);
            break;
        case USBD_EVENT_SET_REMOTE_WAKEUP:
            break;
        case USBD_EVENT_CLR_REMOTE_WAKEUP:
            break;
        default:
            break;
    }
}

// @brief 初始化
static void cherryusb_usbd_init(usbd_cherry_object_t* p_object)
{
    if (p_object->init_flag == USBD_INIT_FLAG) {
        return;
    }
    p_object->init_flag = USBD_INIT_FLAG;
    
    print_debug("cherryUSB init.");
    usbd_desc_register(p_object->busid, &m_usbd_descriptor);
    usbd_initialize(p_object->busid, 0x40005C00, cherryusb_usbd_event_handler);
    
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    SET_BIT(RCC->CFGR1, RCC_CFGR1_USBSELHSI48_Msk);
    __HAL_RCC_USB_CLK_ENABLE();
    /* Enable USB interrupt */
    NVIC_EnableIRQ(USBD_IRQn);
}

// @brief 去初始化
static void cherryusb_usbd_deinit(usbd_cherry_object_t* p_object)
{
    htd_usbd_handle_t* p_who;
    htd_slist_node_t* pos;
    htd_slist_for_each(pos, &p_object->head) {
        p_who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        if (p_who->param) {
            return;
        }
    }

    print_debug("cherryUSB deinit.");
    usbd_deinitialize(p_object->busid);
    NVIC_DisableIRQ(USBD_IRQn);
    __HAL_RCC_USB_CLK_DISABLE();
    
    // 销毁 p_object
    pos = &p_object->head;
    while (pos->next) {
        p_who = htd_slist_entry(pos->next, htd_usbd_handle_t, node);
        // 删除 p_who 节点
        pos->next = pos->next->next;
        // 销毁 p_who 节点
        if (p_who->interface_info) {
            htd_drv_free(p_who->interface_info);
            p_who->interface_info = NULL;
            p_who->interface_num = 0;
        }
        if (p_who->param) {
            htd_drv_free(p_who->param);
            p_who->param = NULL;
        }
        pos->next = pos->next->next;
        p_who->destroy_handle(p_who);
    }
    p_object->head.next = NULL;
    if (p_object->config_descriptor) {
        htd_drv_free(p_object->config_descriptor);
        p_object->config_descriptor = NULL;
    }
    p_object->init_flag = 0;
}

// @brief 关闭
static int32_t usbd_close(htd_usbd_handle_t *p_handle)
{
    usbd_dfu_info_t* p_info = p_handle->param;
    if (p_info) {
        htd_drv_free(p_info);
        p_handle->param = NULL;
    }
    if (p_handle->p_config_descriptor) {
        htd_drv_free(p_handle->p_config_descriptor);
        p_handle->p_config_descriptor = NULL;
    }
    p_handle->config_descriptor_len = 0;
    cherryusb_config_descriptor_update((usbd_cherry_object_t*)p_handle->p_dev->p_object);

    // 去初始化CherryUSB
    cherryusb_usbd_deinit((usbd_cherry_object_t*)p_handle->p_dev->p_object);
    return ERROR_CODE_SUCCESS;
}


#if defined(BSP_USING_USBD_CDC_ACM)
//////////////////////////////////////////////////////////////////////
// @brief 发送数据
static int32_t cherryusb_cdc_acm_write(htd_usbd_handle_t *p_handle)
{
    usbd_cherry_object_t* p_object = (usbd_cherry_object_t*)p_handle->p_dev->p_object;
    if (p_handle->tx_busy_flag) {
        return -ERROR_CODE_BUSY;
    }
    
    usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_handle->param;
    int32_t write_len = htd_fifo_read(&p_info->wfifo, p_info->write_buff, sizeof(p_info->write_buff));
    if (write_len) {
        p_handle->tx_busy_flag = true;
        usbd_ep_start_write(p_object->busid, p_handle->ep[2], p_info->write_buff, write_len);
        print_debug("tx busy flag. write_len=%d", write_len);
        return write_len;
    }
    return 0;
}

// @brief cdc_acm 吐出数据(PC端下发数据)
static void cherryusb_cdc_acm_bulk_out(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    print_debug("actual out len:%d", (unsigned int)nbytes);
    usbd_cherry_object_t* p_object = &m_usbd_object;
    ASSERT(p_object->busid == busid);
    
    htd_usbd_handle_t* p_who = usbd_handle_find_by_ep(p_object, ep);
    if (p_who == NULL) {
        print_error("ep find failed. ep=%d", ep);
        return;
    }
    
    usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_who->param;
    htd_fifo_write(&p_info->rfifo, p_info->read_buff, nbytes);
    usbd_ep_start_read(busid, p_who->ep[OUT_EP_IDX], p_info->read_buff, sizeof(p_info->read_buff));
    if (p_info->evt_notify_handle) {
        p_info->evt_notify_handle(p_who, HTD_USBD_EVT_RX, NULL, 0, true);
    }
}

// @brief 向 cdc_acm 发送数据(PC端会收到数据)
static void cherryusb_cdc_acm_bulk_in(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    ASSERT(p_object->busid == busid);
    
    print_debug("actual in len:%d, ep=%d", (unsigned int)nbytes, ep);
    htd_usbd_handle_t* p_who = usbd_handle_find_by_ep(p_object, ep);
    if (p_who == NULL) {
        print_error("ep find failed. ep=%d", ep);
        return;
    }
    if ((nbytes % usbd_get_ep_mps(busid, ep)) == 0 && nbytes) {
        usbd_ep_start_write(busid, p_who->ep[IN_EP_IDX], NULL, 0);
    } else {
        // 继续发送
        p_who->tx_busy_flag = false;
        cherryusb_cdc_acm_write(p_who);
    }
}

// @brief 配置波特率等参数
void usbd_cdc_acm_set_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    print_debug("busid=%d, intf=%d", busid, intf);
    print_debug("DateRate=%d, charFormat=%d, parityType=%d, DataBits=%d", 
        line_coding->dwDTERate, line_coding->bCharFormat, line_coding->bParityType, line_coding->bDataBits);
    
    usbd_cherry_object_t* p_object = &m_usbd_object;
    if (p_object->busid != busid) {
        return;
    }
    htd_usbd_handle_t* p_find = usbd_handle_find_by_interface_num(p_object, intf);
    if (p_find == NULL || p_find->param == NULL) {
        return;
    }
    
    usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_find->param;
    p_info->baudrate = line_coding->dwDTERate;
    p_info->data_bits = line_coding->bDataBits;
    p_info->parity = line_coding->bParityType;
    p_info->stop_bits = line_coding->bCharFormat;
}

// @brief 获取波特率等参数
void usbd_cdc_acm_get_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    if (p_object->busid == busid) {
        htd_usbd_handle_t* p_find = usbd_handle_find_by_interface_num(p_object, intf);
        if (p_find != NULL && p_find->param != NULL) {
            usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_find->param;
            line_coding->dwDTERate = p_info->baudrate;
            line_coding->bDataBits = p_info->data_bits;
            line_coding->bParityType = p_info->parity;
            line_coding->bCharFormat = p_info->stop_bits;
            return;
        }
    }
    
    line_coding->dwDTERate = 1000000;
    line_coding->bDataBits = 8;
    line_coding->bParityType = 0;
    line_coding->bCharFormat = 0;
}

// @brief 数据终端就绪，可以发送数据了
// 当上位机软件（如串口助手）打开一个虚拟COM口时，通常会自动将DTR信号置为有效
void usbd_cdc_acm_set_dtr(uint8_t busid, uint8_t intf, bool dtr)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    if (p_object->busid == busid) {
        htd_usbd_handle_t* p_find = usbd_handle_find_by_interface_num(p_object, intf);
        if (p_find != NULL && p_find->param != NULL) {
            usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_find->param;
            p_info->dtr_enable = !!dtr;
            return;
        }
    }
}

// @brief 主机向设备发送的信号。它是硬件流控的一部分，用于指示主机是否“准备好接收数据”。当主机的接收缓冲区快满时，会通过将RTS置为无效来通知设备暂停发送
void usbd_cdc_acm_set_rts(uint8_t busid, uint8_t intf, bool rts)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    if (p_object->busid == busid) {
        htd_usbd_handle_t* p_find = usbd_handle_find_by_interface_num(p_object, intf);
        if (p_find != NULL && p_find->param != NULL) {
            usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_find->param;
            p_info->rts_enable = !!rts;
            return;
        }
    }
}

// @brief 打开 CDC_ACM
int32_t usbd_cdc_acm_open(htd_usbd_handle_t* p_handle, const htd_usbd_cdc_acm_param_t* p_param)
{
    usbd_cherry_object_t* p_object = (usbd_cherry_object_t*)p_handle->p_dev->p_object;
    p_handle->type = HTD_USBD_TYPE_CDC_ACM;
    cherryusb_usbd_init(p_object);
    
    // CherryUSB 是静态打开，已经打开了，引用之前打开的设备
    htd_usbd_handle_t* p_prev = NULL;
    htd_slist_node_t* p_node = htd_slist_replace(&p_object->head, &p_handle->node, usbd_node_compare);
    if (p_node == NULL) {
        if (! usbd_valid_ep_idx_get(p_object, p_handle->ep, sizeof(p_handle->ep))) {
            print_error("has not enough endpoint.");
            return (-ERROR_CODE_NO_SPACE);
        }
        p_handle->ep[IRQ_EP_IDX] |= 0x80;
        p_handle->ep[IN_EP_IDX] |= 0x80;
    } else {
        p_prev = htd_slist_entry(p_node, htd_usbd_handle_t, node);
        htd_memcpy(p_handle->ep, p_prev->ep, sizeof(p_handle->ep));
        p_handle->interface_info = p_prev->interface_info;
        p_handle->interface_num = p_prev->interface_num;
        p_prev->interface_info = NULL;
        p_prev->interface_num = 0;
    }
    
    uint8_t* p_ptr;
    usbd_cdc_acm_info_t* p_info = htd_drv_malloc(sizeof(usbd_cdc_acm_info_t) + \
                                        p_param->rfifo_buffer_len + p_param->wfifo_buffer_len + \
                                        CDC_ACM_DESCRIPTOR_LEN);
    ASSERT(p_info);
    p_ptr = (uint8_t*)(p_info + 1);
    htd_memset(p_info, 0, sizeof(usbd_cdc_acm_info_t));
    htd_fifo_init(&p_info->rfifo, "cdc_acm_rfifo", p_ptr, p_param->rfifo_buffer_len);
    p_ptr += p_param->rfifo_buffer_len;
    htd_fifo_init(&p_info->wfifo, "cdc_acm_wfifo", p_ptr, p_param->wfifo_buffer_len);
    p_ptr += p_param->wfifo_buffer_len;
    p_info->baudrate = p_param->baudrate;
    p_info->data_bits = p_param->data_bits;
    p_info->stop_bits = p_param->stop_bits;
    p_info->parity = p_param->parity;
    p_info->evt_notify_handle = p_param->evt_notify_handle;

    struct usbd_interface* p_intf = (struct usbd_interface*)p_handle->interface_info;
    uint8_t busid = p_object->busid;
    if (p_node == NULL) {
        p_intf = htd_drv_malloc(sizeof(struct usbd_interface) * 2);
        ASSERT(p_intf);
        usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &p_intf[0]));
        usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &p_intf[1]));
        p_handle->interface_num = 2;
        p_handle->interface_info = p_intf;
    }
    p_handle->param = p_info;
    
    // 修改配置描述符
    uint8_t buff[CDC_ACM_DESCRIPTOR_LEN] = {CDC_ACM_DESCRIPTOR_INIT(p_intf->intf_num, p_handle->ep[IRQ_EP_IDX], p_handle->ep[OUT_EP_IDX], p_handle->ep[IN_EP_IDX], CDC_MAX_MPS, 0x02)};
    htd_memcpy(p_ptr, buff, sizeof(buff));
    p_handle->config_descriptor_len = sizeof(buff);
    p_handle->p_config_descriptor = p_ptr;
    
    // 增加节点
    if (p_node == NULL) {
        htd_slist_append(&p_object->head, &p_handle->node);
        cherryusb_config_descriptor_update(p_object);
        
        struct usbd_endpoint cdc_ep;
        cdc_ep.ep_addr = p_handle->ep[OUT_EP_IDX];
        cdc_ep.ep_cb = cherryusb_cdc_acm_bulk_out;
        usbd_add_endpoint(busid, &cdc_ep);
        cdc_ep.ep_addr = p_handle->ep[IN_EP_IDX];
        cdc_ep.ep_cb = cherryusb_cdc_acm_bulk_in;
        usbd_add_endpoint(busid, &cdc_ep);
    } else {
        cherryusb_config_descriptor_update(p_object);
        p_prev->destroy_handle(p_prev);
    }
    print_debug("%p open cdc-acm. tx_busy_flag=%d", p_handle, p_handle->tx_busy_flag);
    return ERROR_CODE_SUCCESS;
}

// @brief 发送数据
static int32_t usbd_cdc_acm_write(htd_usbd_handle_t* p_handle, const uint8_t* p_data, uint32_t data_len, uint32_t timeout_ms)
{
    ASSERT(p_handle && p_handle->param);
    ASSERT(p_data);
    ASSERT(data_len);

    int32_t write_len;
    const uint8_t* p_start = p_data;
    uint32_t start_ms = htd_time_ms_get();
    usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_handle->param;
    if (p_info->dtr_enable == false) {
        return 0;
    }
    
    while (data_len) {
        write_len = htd_fifo_write(&p_info->wfifo, p_data, data_len);
        if (write_len == 0) {
            cherryusb_cdc_acm_write(p_handle);
            if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
                break;
            }
            continue;
        }
        p_data += write_len;
        data_len -= write_len;
    }
    cherryusb_cdc_acm_write(p_handle);
    return p_data - p_start;
}

// @brief 读取数据
static int32_t usbd_cdc_acm_read(htd_usbd_handle_t* p_handle, uint8_t* p_data, uint32_t data_size, uint32_t timeout_ms)
{
    ASSERT(p_handle && p_handle->param);
    ASSERT(p_data);
    ASSERT(data_size);

    uint32_t read_len;
    uint8_t* p_start = p_data;
    uint32_t start_ms = htd_time_ms_get();
    usbd_cdc_acm_info_t* p_info = (usbd_cdc_acm_info_t*)p_handle->param;
    while (data_size) {
        read_len = htd_fifo_read(&p_info->rfifo, p_data, data_size);
        if (read_len == 0) {
            if (htd_time_ms_diff(htd_time_ms_get(), start_ms) >= timeout_ms) {
                break;
            }
            htd_sleep_ms(1);
            continue;
        }
        p_data += read_len;
        data_size -= read_len;
    }
    return p_data - p_start;
}

// @brief 控制指令
static int32_t usbd_cdc_acm_ctrl_handle(void* handle, htd_usbd_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_usbd_handle_t* p_handle = (htd_usbd_handle_t*)handle;
    if (cmd == HTD_USBD_CMD_OPEN) {
        return usbd_cdc_acm_open(p_handle, (const htd_usbd_cdc_acm_param_t*)p_param);
    } else if (cmd == HTD_USBD_CMD_CLOSE) {
        return usbd_close(p_handle);
    } else if (cmd == HTD_USBD_CMD_WRITE) {
        htd_usbd_xfer_t *p_xfer = (htd_usbd_xfer_t*)p_param;
        return usbd_cdc_acm_write(p_handle, p_xfer->p_data, p_xfer->data_len, p_xfer->timeout_ms);
    } else if (cmd == HTD_USBD_CMD_READ) {
        htd_usbd_xfer_t *p_xfer = (htd_usbd_xfer_t*)p_param;
        return usbd_cdc_acm_read(p_handle, p_xfer->p_data, p_xfer->data_len, p_xfer->timeout_ms);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}
HTD_DEV_REGISTER(cdc_acm0, HTD_USBD_DEV_IDENTIFY, usbd_cdc_acm_ctrl_handle, &m_usbd_object);
HTD_DEV_REGISTER(cdc_acm1, HTD_USBD_DEV_IDENTIFY, usbd_cdc_acm_ctrl_handle, &m_usbd_object);


// @brief 中断接收到数据了
static int32_t serial_evt_notify_handle(htd_usbd_handle_t* p_handle, htd_usbd_evt_t evt, uint8_t* p_param, uint32_t param_len, bool from_irq)
{
    htd_serial_handle_t * p_serial = p_handle->serial;
    htd_serial_evt_t serial_evt = HTD_SERIAL_EVT_NONE;
    if (evt == HTD_USBD_EVT_RX) {
        serial_evt = HTD_SERIAL_EVT_RX;
    } else {
        print_warning("cdc-acm event: evt=%d", evt);
        return 0;
    }
    print_debug("usbd rx evt.");
    p_serial->p_user_config->evt_notify_func(p_serial, serial_evt, p_param, param_len, from_irq);
    return 0;
}

// @brief 串行接口打开
static int32_t serial_cdc_acm_open_handle(htd_serial_handle_t* p_handle)
{
    const char* p_name = (const char*)p_handle->p_dev->p_object;
    if (p_name == NULL) {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
    const htd_serial_param_t* p_user_config = p_handle->p_user_config;
    htd_usbd_cdc_acm_param_t param = {
        .baudrate = p_user_config->baudrate,
        .data_bits = p_user_config->data_bits,
        .stop_bits = p_user_config->stop_bits,
        .parity = p_user_config->parity,
        .wfifo_buffer_len = p_user_config->wfifo_buffer_len,
        .rfifo_buffer_len = p_user_config->rfifo_buffer_len,
        .evt_notify_handle = serial_evt_notify_handle,
    };
    htd_usbd_handle_t* p_usbd = htd_usbd_open(p_name, &param);
    if (p_usbd == NULL) {
        return (-ERROR_CODE_FAILED);
    }
    // 关联
    p_handle->p_cdc = p_usbd;
    p_usbd->serial = p_handle;
    return ERROR_CODE_SUCCESS;
}

// @brief 串口控制指令
static int32_t serial_cdc_acm_ctrl_handle(void* handle, htd_serial_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_serial_handle_t* p_handle = (htd_serial_handle_t*)handle;
    if (cmd == HTD_SERIAL_CMD_OPEN) {
        return serial_cdc_acm_open_handle(p_handle);
    } else if (cmd == HTD_SERIAL_CMD_CLOSE) {
        return htd_usbd_close((htd_usbd_handle_t*)p_handle->p_cdc);
    } else if (cmd == HTD_SERIAL_CMD_READ) {
        htd_serial_xfer_t* p_xfer = (htd_serial_xfer_t*)p_param;
        return htd_usbd_read((htd_usbd_handle_t*)p_handle->p_cdc, p_xfer->p_data, p_xfer->data_len, p_xfer->timeout_ms);
    } else if (cmd == HTD_SERIAL_CMD_WRITE) {
        htd_serial_xfer_t* p_xfer = (htd_serial_xfer_t*)p_param;
        return htd_usbd_write((htd_usbd_handle_t*)p_handle->p_cdc, p_xfer->p_data, p_xfer->data_len, p_xfer->timeout_ms);
    }
    return (-ERROR_CODE_NOT_SUPPORTED);
}
HTD_DEV_REGISTER(vcom0, HTD_SERIAL_DEV_IDENTIFY, serial_cdc_acm_ctrl_handle, "cdc_acm0");
HTD_DEV_REGISTER(vcom1, HTD_SERIAL_DEV_IDENTIFY, serial_cdc_acm_ctrl_handle, "cdc_acm1");
#endif


#if defined(BSP_USING_USBD_DFU)
//////////////////////////////////////////////////////////////////////
#include "usb_dfu.h"
#include "usbd_dfu.h"

// @brief 打开 DFU
int32_t usbd_dfu_open(htd_usbd_handle_t* p_handle, const htd_usbd_dfu_param_t* p_param) 
{
    usbd_cherry_object_t* p_object = (usbd_cherry_object_t*)p_handle->p_dev->p_object;
    cherryusb_usbd_init(p_object);
    
    uint8_t* p_ptr;
    usbd_dfu_info_t* p_info = htd_drv_malloc(sizeof(usbd_dfu_info_t) + DFU_DESCRIPTOR_LEN);
    ASSERT(p_info);
    p_ptr = (uint8_t*)(p_info + 1);
    htd_memset(p_info, 0, sizeof(usbd_dfu_info_t));
    p_info->evt_notify_handle = p_param->evt_notify_handle;

    uint8_t busid = p_object->busid;
    if (p_object->p_dfu == NULL) {
        p_handle->interface_info = htd_drv_malloc(sizeof(struct usbd_interface));
        ASSERT(p_handle->interface_info);
        usbd_dfu_init_intf((struct usbd_interface*)p_handle->interface_info);
    } else {
        htd_slist_replace(&p_object->head, &p_handle->node, usbd_node_compare);
        p_handle->interface_info = p_object->p_dfu->interface_info;
        p_handle->interface_num = p_object->p_dfu->interface_num;
        p_object->p_dfu->interface_info = NULL;
        p_object->p_dfu->interface_num = 0;
        p_object->p_dfu->destroy_handle(p_object->p_dfu);
        p_object->p_dfu = p_handle;
    }
    p_handle->param = p_info;
    
    // 修改配置描述符
    uint8_t buff[DFU_DESCRIPTOR_LEN] = {DFU_DESCRIPTOR_INIT(4)};
    htd_memcpy(p_ptr, buff, sizeof(buff));
    p_handle->config_descriptor_len = sizeof(buff);
    p_handle->p_config_descriptor = p_ptr;
    p_handle->type = HTD_USBD_TYPE_DFU;
    
    if (p_object->p_dfu == NULL) {
        p_object->p_dfu = p_handle;
        cherryusb_config_descriptor_update(p_object);
        usbd_add_interface(busid, (struct usbd_interface*)p_handle->interface_info);
        p_handle->interface_num = 1;
        htd_slist_append(&p_object->head, &p_handle->node);
    } else {
        cherryusb_config_descriptor_update(p_object);
    }
    print_debug("%p open dfu. tx_busy_flag=%d", p_handle, p_handle->tx_busy_flag);
    return ERROR_CODE_SUCCESS;
}

// @brief 开始
void usbd_dfu_begin_load(void)
{
    ASSERT(m_usbd_object.p_dfu);
    ASSERT(m_usbd_object.p_dfu->param);
    usbd_dfu_info_t* p_info = (usbd_dfu_info_t*)m_usbd_object.p_dfu->param;
    p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_START, NULL, 0, true);
}

// @brief 结束
void usbd_dfu_end_load(void)
{
    ASSERT(m_usbd_object.p_dfu);
    ASSERT(m_usbd_object.p_dfu->param);
    usbd_dfu_info_t* p_info = (usbd_dfu_info_t*)m_usbd_object.p_dfu->param;
    p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_END, NULL, 0, true);
}

// @brief 复位
void usbd_dfu_reset(void)
{
    ASSERT(m_usbd_object.p_dfu);
    ASSERT(m_usbd_object.p_dfu->param);
    usbd_dfu_info_t* p_info = (usbd_dfu_info_t*)m_usbd_object.p_dfu->param;
    p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_RESET, NULL, 0, true);
}

// @brief 写数据
int usbd_dfu_write(uint16_t block_num, const uint8_t *data, uint16_t length)
{
    ASSERT(m_usbd_object.p_dfu);
    ASSERT(m_usbd_object.p_dfu->param);
    if (data == NULL || length == 0) {
        return (-1);
    }
    
    usbd_dfu_info_t* p_info = (usbd_dfu_info_t*)m_usbd_object.p_dfu->param;
    if (block_num == 0) {
        if (length < sizeof(uint32_t)) {
            return (-1);
        }
        if (data[0] == DFU_SPECIAL_CMD_SET_ADDRESS_POINTER) {
            htd_memcpy(&p_info->addr, data, sizeof(uint32_t));
            print_debug("set addr: 0x%08x", p_info->addr);
        } else if (data[0] == DFU_SPECIAL_CMD_ERASE) {
            htd_memcpy(&p_info->addr, data, sizeof(uint32_t));
            p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_ERASE, (uint8_t*)&p_info->addr, sizeof(uint32_t), true);
            print_debug("erase: 0x%08x", p_info->addr);
        }
    } else {
        htd_usbd_dfu_xfer_t xfer;
        xfer.addr = (block_num - 1) * CONFIG_USBDEV_REQUEST_BUFFER_LEN + p_info->addr;
        xfer.p_data = (uint8_t*)data;
        xfer.data_len = length;
        p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_WRITE, (uint8_t*)&xfer, sizeof(htd_usbd_dfu_xfer_t), true);
        print_debug("write: block_num=%d, length=%d", block_num, length);
    }
    return 0;
}

// @brief 读数据
int usbd_dfu_read(uint16_t block_num, uint8_t *data, uint16_t length, uint16_t *actual_length)
{
    ASSERT(m_usbd_object.p_dfu);
    ASSERT(m_usbd_object.p_dfu->param);
    
    usbd_dfu_info_t* p_info = (usbd_dfu_info_t*)m_usbd_object.p_dfu->param;
    htd_usbd_dfu_xfer_t xfer;
    xfer.addr = (block_num - 1) * CONFIG_USBDEV_REQUEST_BUFFER_LEN + p_info->addr;
    xfer.p_data = (uint8_t*)data;
    xfer.data_len = length;
    int32_t ret = p_info->evt_notify_handle(m_usbd_object.p_dfu, HTD_USBD_EVT_DFU_READ, (uint8_t*)&xfer, sizeof(htd_usbd_dfu_xfer_t), true);
    if (ret > 0) {
        *actual_length = ret;
        return 0;
    }
    return -1;
}

// @brief 控制指令
static int32_t usbd_dfu_ctrl_handle(void* handle, htd_usbd_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_usbd_handle_t* p_handle = (htd_usbd_handle_t*)handle;
    if (cmd == HTD_USBD_CMD_OPEN) {
        return usbd_dfu_open(p_handle, (const htd_usbd_dfu_param_t*)p_param);
    } else if (cmd == HTD_USBD_CMD_CLOSE) {
        return usbd_close(p_handle);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}
HTD_DEV_REGISTER(usbd_dfu, HTD_USBD_DEV_IDENTIFY, usbd_dfu_ctrl_handle, &m_usbd_object);
#endif



#if defined(BSP_USING_USBD_MSC)
//////////////////////////////////////////////////////////////////////
#include "usb_msc.h"
#include "usbd_msc.h"

// @brief 
static htd_usbd_handle_t* usbd_msc_handle_find(usbd_cherry_object_t* p_object)
{
    htd_usbd_handle_t* who;
    htd_slist_node_t* pos;
    htd_slist_for_each(pos, &p_object->head) {
        who = htd_slist_entry(pos, htd_usbd_handle_t, node);
        if (who->type == HTD_USBD_TYPE_MSC) {
            return who;
        }
    }
    return NULL;
}

// @brief 
void usbd_msc_polling_func(void* arg)
{
    usbd_msc_polling(0);
}

// @brief 打开 MSC
static int32_t usbd_msc_open(htd_usbd_handle_t* p_handle, const htd_usbd_msc_param_t* p_param) 
{
    usbd_cherry_object_t* p_object = (usbd_cherry_object_t*)p_handle->p_dev->p_object;
    p_handle->type = HTD_USBD_TYPE_MSC;
    cherryusb_usbd_init(p_object);
    
    // CherryUSB 是静态打开，已经打开了，引用之前打开的设备
    htd_usbd_handle_t* p_prev = NULL;
    htd_slist_node_t* p_node = htd_slist_replace(&p_object->head, &p_handle->node, usbd_node_compare);
    if (p_node == NULL) {
        if (! usbd_valid_ep_idx_get(p_object, p_handle->ep, 2)) {
            print_error("has not enough endpoint.");
            return (-ERROR_CODE_NO_SPACE);
        }
        p_handle->ep[IN_EP_IDX] |= 0x80;
    } else {
        p_prev = htd_slist_entry(p_node, htd_usbd_handle_t, node);
        htd_memcpy(p_handle->ep, p_prev->ep, sizeof(p_handle->ep));
        p_handle->interface_info = p_prev->interface_info;
        p_handle->interface_num = p_prev->interface_num;
        p_prev->interface_info = NULL;
        p_prev->interface_num = 0;
    }
    
    uint8_t* p_ptr;
    usbd_msc_info_t* p_info = htd_drv_malloc(sizeof(usbd_msc_info_t) + MSC_DESCRIPTOR_LEN);
    ASSERT(p_info);
    p_ptr = (uint8_t*)(p_info + 1);
    htd_memset(p_info, 0, sizeof(usbd_msc_info_t));
    p_info->evt_notify_handle = p_param->evt_notify_handle;
    htd_memcpy(p_info->block_count, p_param->block_count, sizeof(p_info->block_count));
    htd_memcpy(p_info->block_size, p_param->block_size, sizeof(p_info->block_size));
    p_handle->param = p_info;
    
    struct usbd_interface* p_intf = (struct usbd_interface*)p_handle->interface_info;
    if (p_node == NULL) {
        htd_slist_append(&p_object->head, &p_handle->node);
        p_intf = htd_drv_malloc(sizeof(struct usbd_interface));
        ASSERT(p_intf);
        usbd_msc_init_intf(p_object->busid, p_intf, p_handle->ep[OUT_EP_IDX], p_handle->ep[IN_EP_IDX]);
        usbd_add_interface(p_object->busid, p_intf);
        p_handle->interface_num = 1;
        p_handle->interface_info = p_intf;
    }
    
    // 修改配置描述符 
    uint8_t buff[MSC_DESCRIPTOR_LEN] = {MSC_DESCRIPTOR_INIT(p_intf->intf_num, p_handle->ep[OUT_EP_IDX], p_handle->ep[IN_EP_IDX], CDC_MAX_MPS, 0x02)};
    htd_memcpy(p_ptr, buff, sizeof(buff));
    p_handle->config_descriptor_len = sizeof(buff);
    p_handle->p_config_descriptor = p_ptr;
    
    cherryusb_config_descriptor_update(p_object);
    if (p_node) {
        p_prev->destroy_handle(p_prev);
    }
    htd_task_load_timer_function(true, 1, usbd_msc_polling_func, NULL);
    
    print_debug("%p open msc. tx_busy_flag=%d", p_handle, p_handle->tx_busy_flag);
    return ERROR_CODE_SUCCESS;
}

// @brief 获取容量信息
void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    htd_usbd_handle_t* p_handle = usbd_msc_handle_find(p_object);
    if (p_object->busid != busid || p_handle == NULL) {
        print_error("get capatily failed. busid=%d, lun=%d", busid, lun);
        return;
    }
    
    usbd_msc_info_t* p_info = (usbd_msc_info_t*)p_handle->param;
    *block_num = p_info->block_count[lun]; 
    *block_size = p_info->block_size[lun];
    print_debug("lun=%d, block_num=%d, size=%d", lun, *block_num, *block_size);
}

// @brief 读扇区数据
int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t buffer_len)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    htd_usbd_handle_t* p_handle = usbd_msc_handle_find(p_object);
    if (p_object->busid != busid || p_handle == NULL) {
        return -1;
    }
    
    usbd_msc_info_t* p_info = (usbd_msc_info_t*)p_handle->param;
    htd_usbd_msc_xfer_t xfer;
    xfer.idx = lun;
    xfer.sector = sector;
    xfer.p_data = buffer;
    xfer.sector_count = buffer_len / CONFIG_USBDEV_MSC_MAX_BUFSIZE;
    p_info->evt_notify_handle(p_handle, HTD_USBD_EVT_MSC_READ, (uint8_t*)&xfer, sizeof(htd_usbd_msc_xfer_t), true);
    return 0;
}

// @brief 写扇区数据
int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t buffer_len)
{
    usbd_cherry_object_t* p_object = &m_usbd_object;
    htd_usbd_handle_t* p_handle = usbd_msc_handle_find(p_object);
    if (p_object->busid != busid || p_handle == NULL) {
        return -1;
    }
    
    usbd_msc_info_t* p_info = (usbd_msc_info_t*)p_handle->param;
    htd_usbd_msc_xfer_t xfer;
    xfer.idx = lun;
    xfer.sector = sector;
    xfer.p_data = buffer;
    xfer.sector_count = buffer_len / CONFIG_USBDEV_MSC_MAX_BUFSIZE;
    p_info->evt_notify_handle(p_handle, HTD_USBD_EVT_MSC_WRITE, (uint8_t*)&xfer, sizeof(htd_usbd_msc_xfer_t), true);
    return 0;
}

// @brief 控制指令
static int32_t usbd_msc_ctrl_handle(void* handle, htd_usbd_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_usbd_handle_t* p_handle = (htd_usbd_handle_t*)handle;
    if (cmd == HTD_USBD_CMD_OPEN) {
        return usbd_msc_open(p_handle, (const htd_usbd_msc_param_t*)p_param);
    } else if (cmd == HTD_USBD_CMD_CLOSE) {
        return usbd_close(p_handle);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}
HTD_DEV_REGISTER(msc, HTD_USBD_DEV_IDENTIFY, usbd_msc_ctrl_handle, &m_usbd_object);
#endif


#if defined(BSP_USING_USBD_MTP) && 0    // 目前不支持，CherryUSB 的 MTP 功能是商用的
//////////////////////////////////////////////////////////////////////
// @brief 打开
static int32_t htd_usbd_mtp_open(htd_usbd_handle_t* p_handle, const htd_usbd_mtp_param_t* p_param) 
{
    usbd_cherry_object_t* p_object = (usbd_cherry_object_t*)p_handle->p_dev->p_object;
    p_handle->type = HTD_USBD_TYPE_MTP;
    cherryusb_usbd_init(p_object);
    
    // CherryUSB 是静态打开，已经打开了，引用之前打开的设备
    htd_usbd_handle_t* p_prev = NULL;
    htd_slist_node_t* p_node = htd_slist_replace(&p_object->head, &p_handle->node, usbd_node_compare);
    if (p_node == NULL) {
        if (! usbd_valid_ep_idx_get(p_object, p_handle->ep, 2)) {
            print_error("has not enough endpoint.");
            return (-ERROR_CODE_NO_SPACE);
        }
        p_handle->ep[IN_EP_IDX] |= 0x80;
        p_handle->ep[IRQ_EP_IDX] |= 0x80;
    } else {
        p_prev = htd_slist_entry(p_node, htd_usbd_handle_t, node);
        htd_memcpy(p_handle->ep, p_prev->ep, sizeof(p_handle->ep));
        p_handle->interface_info = p_prev->interface_info;
        p_handle->interface_num = p_prev->interface_num;
        p_prev->interface_info = NULL;
        p_prev->interface_num = 0;
    }
    
    usbd_mtp_info_t* p_info = htd_drv_malloc(sizeof(usbd_mtp_info_t) + MTP_DESCRIPTOR_LEN);
    ASSERT(p_info);
    uint8_t* p_ptr = (uint8_t*)(p_info + 1);
    htd_memset(p_info, 0, sizeof(usbd_msc_info_t));
    p_info->evt_notify_handle = p_param->evt_notify_handle;
    p_handle->param = p_info;
    
    struct usbd_interface* p_intf = (struct usbd_interface*)p_handle->interface_info;
    if (p_node == NULL) {
        htd_slist_append(&p_object->head, &p_handle->node);
        p_intf = htd_drv_malloc(sizeof(struct usbd_interface) * 2);
        ASSERT(p_intf);
        usbd_mtp_init_intf(p_intf, p_handle->ep[OUT_EP_IDX], p_handle->ep[IN_EP_IDX], p_handle->ep[IRQ_EP_IDX]);
        usbd_add_interface(p_object->busid, p_intf);
        p_handle->interface_num = 1;
        p_handle->interface_info = p_intf;
    }
    
    // 修改配置描述符 
    uint8_t buff[MTP_DESCRIPTOR_LEN] = {MTP_DESCRIPTOR_INIT(p_intf->intf_num, p_handle->ep[OUT_EP_IDX], p_handle->ep[IN_EP_IDX], p_handle->ep[IRQ_EP_IDX], CDC_MAX_MPS, 0x02)};
    htd_memcpy(p_ptr, buff, sizeof(buff));
    p_handle->config_descriptor_len = sizeof(buff);
    p_handle->p_config_descriptor = p_ptr;
    
    cherryusb_config_descriptor_update(p_object);
    if (p_node) {
        p_prev->destroy_handle(p_prev);
    }
    
    print_debug("%p open mtp. tx_busy_flag=%d", p_handle, p_handle->tx_busy_flag);
    return ERROR_CODE_SUCCESS;
}

// @brief 控制指令
static int32_t usbd_mtp_ctrl_handle(void* handle, htd_usbd_cmd_t cmd, void* p_param, uint32_t param_len)
{
    htd_usbd_handle_t* p_handle = (htd_usbd_handle_t*)handle;
    if (cmd == HTD_USBD_CMD_OPEN) {
        return htd_usbd_mtp_open(p_handle, (const htd_usbd_mtp_param_t*)p_param);
    } else if (cmd == HTD_USBD_CMD_CLOSE) {
        return usbd_close(p_handle);
    } else {
        return (-ERROR_CODE_NOT_SUPPORTED);
    }
}
HTD_DEV_REGISTER(mtp, HTD_USBD_DEV_IDENTIFY, usbd_mtp_ctrl_handle, &m_usbd_object);
#endif



//////////////////////////////////////////////////////////////////////






//////////////////////////////////////////////////////////////////////
// @brief USB 中断
void USB_IRQHandler(void)
{
    USBD_IRQHandler(0);
}

// @brief 初始化
static int32_t drv_usbd_init(void)
{
    htd_memset(&m_usbd_object, 0, sizeof(usbd_cherry_object_t));
    m_usbd_object.busid = 0;
    return 0;
}
DEVICE_INIT_FUNC_REGISTER(drv_usbd_init);
#endif /**/

