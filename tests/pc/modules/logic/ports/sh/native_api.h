/* Replaces PythonExtra+'s header, with only what the module uses */
#pragma once
#include "py/dynruntime.h"
typedef struct {
    void (*delay_ms)(int ms);
} pe_native_api_t;
pe_native_api_t const *pe_native_api_get(void);
