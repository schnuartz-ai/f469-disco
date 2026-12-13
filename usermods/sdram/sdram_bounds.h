#ifndef MICROPY_INCLUDED_USERMOD_SDRAM_BOUNDS_H
#define MICROPY_INCLUDED_USERMOD_SDRAM_BOUNDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline bool sdram_get_block_start(size_t allowed_start, size_t allowed_end,
                                         size_t start, size_t len, size_t block_size,
                                         int64_t block_num, size_t buffer_len,
                                         size_t *address) {
    if (block_size == 0 || start < allowed_start || start > allowed_end ||
        len > allowed_end - start || block_num < 0 ||
        buffer_len % block_size != 0) {
        return false;
    }

    size_t block_count = len / block_size;
    size_t block_offset = (size_t)block_num;
    size_t buffer_blocks = buffer_len / block_size;
    if (block_offset > block_count || buffer_blocks > block_count - block_offset) {
        return false;
    }

    *address = start + block_offset * block_size;
    return true;
}

#endif
