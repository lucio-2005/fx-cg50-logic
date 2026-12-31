/* The _logic module: logic.py uses it to get the functions in module.c */
#include "py/dynruntime.h"

/* load(globals): what "import" does with a native module */
static mp_obj_t load(mp_obj_t dict)
{
    mp_obj_dict_t *old = mp_globals_get();
    mp_globals_set(MP_OBJ_TO_PTR(dict));
    mpy_init(NULL, 0, 0, NULL);
    mp_globals_set(old);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(load_obj, load);

/* no_memory(n): the n-th request for memory from now fails. Returns how many
   were still missing from the last time. */
static int until_failure;

int test_no_memory(void)
{
    return until_failure > 0 && --until_failure == 0;
}
static mp_obj_t no_memory(mp_obj_t n)
{
    int left = until_failure;
    until_failure = mp_obj_get_int(n);
    return mp_obj_new_int(left);
}
static MP_DEFINE_CONST_FUN_OBJ_1(no_memory_obj, no_memory);

static mp_rom_map_elem_t const table[] = {
    { MP_ROM_QSTR(MP_QSTR_no_memory), MP_ROM_PTR(&no_memory_obj) },
    { MP_ROM_QSTR(MP_QSTR_load), MP_ROM_PTR(&load_obj) },
};
static MP_DEFINE_CONST_DICT(globals, table);
mp_obj_module_t const logic_module = {
    .base = { &mp_type_module }, .globals = (mp_obj_dict_t *)&globals,
};
MP_REGISTER_MODULE(MP_QSTR__logic, logic_module);

/* The calculator's functions that the module uses */
#include "ports/sh/native_api.h"

static void delay_ms(int ms)
{
    mp_handle_pending(true);
}

pe_native_api_t const *pe_native_api_get(void)
{
    static pe_native_api_t const api = { delay_ms };
    return &api;
}
