#ifndef __PY32_ASSERT_H
#define __PY32_ASSERT_H

#include "py32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif


#ifndef Error_Handler
    void htd_assert_failed(const char* file, uint32_t line);
    #define Error_Handler()     htd_assert_failed(__FUNCTION__, __LINE__)
#endif


#ifdef __cplusplus
}
#endif
#endif /* __PY32_ASSERT_H */

