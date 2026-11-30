#ifndef _HTD_DRV_COMMON_H_
#define _HTD_DRV_COMMON_H_

#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include "app_board.h"
#include "htd_drv_config.h"

#ifdef __cplusplus
extern "C" {
#endif


// @brief 申请内存
void* htd_drv_malloc(uint32_t size);
// @brief 释放内存
void htd_drv_free(void* p_ptr);


#ifdef __cplusplus
extern "C" {
#endif
#endif /*_HTD_DRV_COMMON_H_*/

