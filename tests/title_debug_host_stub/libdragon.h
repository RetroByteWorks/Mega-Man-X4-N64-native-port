#ifndef MMX4_TITLE_DEBUG_HOST_LIBDRAGON_H
#define MMX4_TITLE_DEBUG_HOST_LIBDRAGON_H

#include <stdint.h>

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} color_t;

#define RGBA32(r, g, b, a) ((color_t){(uint8_t)(r), (uint8_t)(g), \
                                      (uint8_t)(b), (uint8_t)(a)})

void debugf(const char *format, ...);
void rdpq_set_prim_color(color_t color);
void rdpq_text_printf(const void *parms, uint16_t font_id,
                      float x, float y, const char *format, ...);
void rdpq_text_print(const void *parms, uint16_t font_id,
                     float x, float y, const char *text);

#endif
