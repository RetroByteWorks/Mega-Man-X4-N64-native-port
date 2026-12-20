#include <stdarg.h>

#include "libdragon.h"

void debugf(const char *format, ...)
{
    (void)format;
}

void rdpq_set_prim_color(color_t color)
{
    (void)color;
}

void rdpq_text_printf(const void *parms, uint16_t font_id,
                      float x, float y, const char *format, ...)
{
    (void)parms;
    (void)font_id;
    (void)x;
    (void)y;
    (void)format;
}

void rdpq_text_print(const void *parms, uint16_t font_id,
                     float x, float y, const char *text)
{
    (void)parms;
    (void)font_id;
    (void)x;
    (void)y;
    (void)text;
}
