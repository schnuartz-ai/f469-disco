#ifndef SPECTER_F469_DIRTY_REGIONS_H
#define SPECTER_F469_DIRTY_REGIONS_H

#include <stdbool.h>
#include <stdint.h>
#include "sdram_layout.h"

#define F469_DIRTY_CAPACITY 8u

typedef struct {
    uint16_t x1, y1, x2, y2;
} f469_dirty_rect_t;

typedef struct {
    uint8_t count;
    f469_dirty_rect_t rects[F469_DIRTY_CAPACITY];
} f469_dirty_regions_t;

static inline void f469_dirty_reset(f469_dirty_regions_t *dirty) {
    dirty->count = 0;
}

static inline bool f469_dirty_valid(int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    return x1 >= 0 && y1 >= 0 && x2 >= x1 && y2 >= y1 &&
        x2 < (int32_t)F469_LCD_WIDTH && y2 < (int32_t)F469_LCD_HEIGHT;
}

static inline void f469_dirty_full(f469_dirty_regions_t *dirty) {
    dirty->count = 1;
    dirty->rects[0] = (f469_dirty_rect_t){0, 0, F469_LCD_WIDTH - 1, F469_LCD_HEIGHT - 1};
}

/* Merge overlaps, or adjacent strips of the same width/height. If the
 * bounded list fills, copying the entire screen is always safe. */
static inline bool f469_dirty_mergeable(f469_dirty_rect_t a, f469_dirty_rect_t b) {
    if (a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2) {
        return true;
    }
    return (a.x1 == b.x1 && a.x2 == b.x2 &&
            (a.y2 + 1 == b.y1 || b.y2 + 1 == a.y1)) ||
           (a.y1 == b.y1 && a.y2 == b.y2 &&
            (a.x2 + 1 == b.x1 || b.x2 + 1 == a.x1));
}

static inline bool f469_dirty_add(f469_dirty_regions_t *dirty,
                                  int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    if (!f469_dirty_valid(x1, y1, x2, y2)) {
        return false;
    }
    f469_dirty_rect_t rect = {(uint16_t)x1, (uint16_t)y1, (uint16_t)x2, (uint16_t)y2};
    for (uint8_t i = 0; i < dirty->count;) {
        f469_dirty_rect_t other = dirty->rects[i];
        if (!f469_dirty_mergeable(rect, other)) {
            ++i;
            continue;
        }
        if (other.x1 < rect.x1) rect.x1 = other.x1;
        if (other.y1 < rect.y1) rect.y1 = other.y1;
        if (other.x2 > rect.x2) rect.x2 = other.x2;
        if (other.y2 > rect.y2) rect.y2 = other.y2;
        dirty->rects[i] = dirty->rects[--dirty->count];
        i = 0; /* The expanded bounding rectangle may now overlap others. */
    }
    if (dirty->count == F469_DIRTY_CAPACITY) {
        f469_dirty_full(dirty);
        return true;
    }
    dirty->rects[dirty->count++] = rect;
    return true;
}

#endif
