#include <stdlib.h>

/* Defining MPU_WRAPPERS_INCLUDED_FROM_API_FILE prevents task.h from redefining
 * all the API functions to use the MPU wrappers.  That should only be done when
 * task.h is included from an application file. */
#define MPU_WRAPPERS_INCLUDED_FROM_API_FILE
#include "FreeRTOS.h"
#include "task.h"
#undef MPU_WRAPPERS_INCLUDED_FROM_API_FILE

#if ( configSUPPORT_DYNAMIC_ALLOCATION == 0 )
    #error This file must not be used if configSUPPORT_DYNAMIC_ALLOCATION is 0
#endif


#include "htd_heap_sram_dev.h"


// @brief 申请内存
void *pvPortMalloc(size_t xWantedSize)
{
    void* pvReturn = htd_heap_sram_malloc(xWantedSize, (void*)MEM_RET_ADDR);
#if (configUSE_MALLOC_FAILED_HOOK == 1)
    if( pvReturn == NULL ) {
        vApplicationMallocFailedHook();
    }
#endif
    return pvReturn;
}

// @brief 释放内存
void vPortFree(void * pv)
{
    htd_heap_sram_free(pv);
}

// @brief 申请内存
void * pvPortCalloc(size_t xNum, size_t xSize)
{
    return htd_heap_sram_calloc(xNum, xSize, (void*)MEM_RET_ADDR);
}

// @brief 
size_t xPortGetFreeHeapSize(void)
{
    return 0;
}

// @brief 
size_t xPortGetMinimumEverFreeHeapSize(void)
{
    ASSERT(0);
    return 0;
}

// @brief 
void xPortResetHeapMinimumEverFreeHeapSize(void)
{
    ASSERT(0);
}

// @brief 
void vPortInitialiseBlocks(void)
{
    ASSERT(0);
}



