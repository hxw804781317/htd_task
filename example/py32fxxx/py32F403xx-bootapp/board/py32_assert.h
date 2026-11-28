#ifndef __PY32_ASSERT_H
#define __PY32_ASSERT_H

#include "py32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#if (defined(USE_FULL_ASSERT) && (USE_FULL_ASSERT == 1))
    //void htd_assert_failed(const char* file, uint32_t line);
    //#define assert_param(expr) ((expr) ? (void)0U : htd_assert_failed(__FILE__, __LINE__))
#else
    //#define assert_param(expr) ((void)0U)
#endif /* USE_FULL_ASSERT */


#ifndef Error_Handler
    void htd_assert_failed(const char* file, uint32_t line);
    #define Error_Handler()     htd_assert_failed(__FUNCTION__, __LINE__)
#endif


#ifdef __cplusplus
}
#endif
#endif /* __PY32_ASSERT_H */

