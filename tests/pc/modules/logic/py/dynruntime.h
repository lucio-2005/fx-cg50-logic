/* Replaces MicroPython's header for native modules, to compile the same code
   into MicroPython for a computer */
#pragma once
#include "py/runtime.h"
#include "py/gc.h"
#include "py/objfun.h"
#include "py/objstr.h"
#include "py/objlist.h"
#include <string.h>

#undef m_malloc
#undef m_realloc
#undef m_free
#undef mp_obj_get_int
#define mp_obj_get_int(o) ((mp_uint_t)(mp_obj_get_int)(o))

/* For the tests: 1 if this request for memory should fail */
int test_no_memory(void);

/* These don't raise MemoryError in native modules */
#define m_malloc(size)       (test_no_memory() ? NULL : gc_alloc(size, 0))
#define m_realloc(ptr, size) (test_no_memory() ? NULL : \
    gc_realloc(ptr, size, true))
#define m_free(ptr)          gc_free(ptr)

#undef mp_store_global
#define mp_store_global(name, obj) (mp_store_global)(name, obj)

static struct {
    void *(*memmove_)(void *, void const *, size_t);
    void *(*memset_)(void *, int, size_t);
} const mp_fun_table __attribute__((unused)) = { memmove, memset };

#define MP_DYNRUNTIME_INIT_ENTRY (void)self; (void)n_args; (void)n_kw; (void)args;
#define MP_DYNRUNTIME_INIT_EXIT return mp_const_none;
mp_obj_t mpy_init(mp_obj_fun_bc_t *, size_t, size_t, mp_obj_t *);
