/* Bump allocator for large, explicitly non-secret SDRAM working buffers. */

#include <string.h>
#include "py/obj.h"
#include "py/runtime.h"
#include "py/mperrno.h"
#include "py/binary.h"

#define SDRAM_ALLOC_BASE ((size_t)0xC0F00000)
#define SDRAM_ALLOC_SIZE ((size_t)(1024 * 1024))

static size_t sdram_alloc_offset;
static uint32_t sdram_alloc_generation = 1;

typedef struct {
    mp_obj_base_t base;
    uint8_t *data;
    size_t len;
    uint32_t generation;
} sdram_alloc_buf_t;

static mp_obj_t sdram_alloc_buf_make_new(const mp_obj_type_t *type,
    size_t n_args, size_t n_kw, const mp_obj_t *args) {
    mp_arg_check_num(n_args, n_kw, 0, 0, false);
    sdram_alloc_buf_t *o = m_new_obj(sdram_alloc_buf_t);
    o->base.type = type;
    o->data = NULL;
    o->len = 0;
    o->generation = 0;
    return MP_OBJ_FROM_PTR(o);
}

static void sdram_alloc_buf_check_valid(const sdram_alloc_buf_t *self) {
    if (self->data == NULL || self->generation != sdram_alloc_generation) {
        mp_raise_msg(&mp_type_RuntimeError, "SDRAM buffer was reset");
    }
}

static mp_obj_t sdram_alloc_buf_unary(mp_unary_op_t op, mp_obj_t self_in) {
    sdram_alloc_buf_t *self = MP_OBJ_TO_PTR(self_in);
    sdram_alloc_buf_check_valid(self);
    if (op == MP_UNARY_OP_LEN) {
        return MP_OBJ_NEW_SMALL_INT(self->len);
    }
    return MP_OBJ_NULL;
}

static mp_obj_t sdram_alloc_buf_subscr(mp_obj_t self_in, mp_obj_t index, mp_obj_t value) {
    sdram_alloc_buf_t *self = MP_OBJ_TO_PTR(self_in);
    sdram_alloc_buf_check_valid(self);
    mp_int_t i = mp_obj_get_int(index);
    if (i < 0) {
        i += self->len;
    }
    if (i < 0 || (size_t)i >= self->len) {
        mp_raise_msg(&mp_type_IndexError, "index out of range");
    }
    if (value == MP_OBJ_SENTINEL) {
        return MP_OBJ_NEW_SMALL_INT(self->data[i]);
    }
    if (value != MP_OBJ_NULL) {
        self->data[i] = (uint8_t)mp_obj_get_int(value);
    }
    return MP_OBJ_NULL;
}

static mp_int_t sdram_alloc_buf_getbuffer(mp_obj_t obj_in,
    mp_buffer_info_t *bufinfo, mp_uint_t flags) {
    (void)flags;
    sdram_alloc_buf_t *self = MP_OBJ_TO_PTR(obj_in);
    sdram_alloc_buf_check_valid(self);
    bufinfo->buf = self->data;
    bufinfo->len = self->len;
    bufinfo->typecode = 'B';
    return 0;
}

static const mp_rom_map_elem_t sdram_alloc_buf_locals_table[] = {};
static MP_DEFINE_CONST_DICT(sdram_alloc_buf_locals, sdram_alloc_buf_locals_table);

static const mp_obj_type_t sdram_alloc_buf_type = {
    { &mp_type_type },
    .name = MP_QSTR_SDRAMBuf,
    .make_new = sdram_alloc_buf_make_new,
    .unary_op = sdram_alloc_buf_unary,
    .subscr = sdram_alloc_buf_subscr,
    .buffer_p = { .get_buffer = sdram_alloc_buf_getbuffer },
    .locals_dict = (void *)&sdram_alloc_buf_locals,
};

static mp_obj_t sdram_alloc_alloc(mp_obj_t size_in) {
    mp_int_t size = mp_obj_get_int(size_in);
    if (size <= 0) {
        mp_raise_ValueError("size must be positive");
    }
    if ((size_t)size > SDRAM_ALLOC_SIZE - 7) {
        mp_raise_OSError(MP_ENOMEM);
    }
    size = (size + 7) & ~7;
    if (sdram_alloc_offset + (size_t)size > SDRAM_ALLOC_SIZE) {
        mp_raise_OSError(MP_ENOMEM);
    }
    uint8_t *data = (uint8_t *)(SDRAM_ALLOC_BASE + sdram_alloc_offset);
    memset(data, 0, (size_t)size);
    sdram_alloc_offset += (size_t)size;
    sdram_alloc_buf_t *o = m_new_obj(sdram_alloc_buf_t);
    o->base.type = &sdram_alloc_buf_type;
    o->data = data;
    o->len = (size_t)size;
    o->generation = sdram_alloc_generation;
    return MP_OBJ_FROM_PTR(o);
}
static MP_DEFINE_CONST_FUN_OBJ_1(sdram_alloc_alloc_obj, sdram_alloc_alloc);

static mp_obj_t sdram_alloc_reset(void) {
    memset((void *)SDRAM_ALLOC_BASE, 0, sdram_alloc_offset);
    sdram_alloc_offset = 0;
    sdram_alloc_generation += 1;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(sdram_alloc_reset_obj, sdram_alloc_reset);

static mp_obj_t sdram_alloc_pool_size(void) {
    return mp_obj_new_int_from_uint(SDRAM_ALLOC_SIZE);
}
static MP_DEFINE_CONST_FUN_OBJ_0(sdram_alloc_pool_size_obj, sdram_alloc_pool_size);

static mp_obj_t sdram_alloc_pool_used(void) {
    return mp_obj_new_int_from_uint(sdram_alloc_offset);
}
static MP_DEFINE_CONST_FUN_OBJ_0(sdram_alloc_pool_used_obj, sdram_alloc_pool_used);

static mp_obj_t sdram_alloc_pool_free(void) {
    return mp_obj_new_int_from_uint(SDRAM_ALLOC_SIZE - sdram_alloc_offset);
}
static MP_DEFINE_CONST_FUN_OBJ_0(sdram_alloc_pool_free_obj, sdram_alloc_pool_free);

static const mp_rom_map_elem_t sdram_alloc_module_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_sdram_alloc) },
    { MP_ROM_QSTR(MP_QSTR_alloc), MP_ROM_PTR(&sdram_alloc_alloc_obj) },
    { MP_ROM_QSTR(MP_QSTR_reset), MP_ROM_PTR(&sdram_alloc_reset_obj) },
    { MP_ROM_QSTR(MP_QSTR_pool_size), MP_ROM_PTR(&sdram_alloc_pool_size_obj) },
    { MP_ROM_QSTR(MP_QSTR_pool_used), MP_ROM_PTR(&sdram_alloc_pool_used_obj) },
    { MP_ROM_QSTR(MP_QSTR_pool_free), MP_ROM_PTR(&sdram_alloc_pool_free_obj) },
};
static MP_DEFINE_CONST_DICT(sdram_alloc_module_globals, sdram_alloc_module_table);

const mp_obj_module_t sdram_alloc_user_cmodule = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&sdram_alloc_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR_sdram_alloc, sdram_alloc_user_cmodule, MODULE_SDRAM_ALLOC_ENABLED);
