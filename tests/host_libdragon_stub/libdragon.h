#ifndef MMX4_HOST_LIBDRAGON_H
#define MMX4_HOST_LIBDRAGON_H

#include <stdint.h>

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} color_t;

#define RGBA16(rx, gx, bx, ax) ((color_t){ \
    .r = (uint8_t)(((rx) << 3) | ((rx) >> 3)), \
    .g = (uint8_t)(((gx) << 3) | ((gx) >> 3)), \
    .b = (uint8_t)(((bx) << 3) | ((bx) >> 3)), \
    .a = (uint8_t)((ax) ? 0xFF : 0) \
})

#define RGBA32(rx, gx, bx, ax) ((color_t){ \
    .r = (uint8_t)(rx), .g = (uint8_t)(gx), \
    .b = (uint8_t)(bx), .a = (uint8_t)(ax) \
})

static inline uint16_t color_to_packed16(color_t color)
{
    return (uint16_t)(((uint16_t)(color.r >> 3) << 11) |
                      ((uint16_t)(color.g >> 3) << 6) |
                      ((uint16_t)(color.b >> 3) << 1) |
                      (uint16_t)(color.a >> 7));
}

typedef struct sprite_s {
    uint16_t width;
    uint16_t height;
} sprite_t;

typedef struct {
    int unused;
} rdpq_trifmt_t;

static const rdpq_trifmt_t TRIFMT_FILL = { 0 };

extern unsigned host_rdpq_mode_push_count;
extern unsigned host_rdpq_mode_pop_count;
extern unsigned host_rdpq_mode_stack_depth;
extern unsigned host_rdpq_triangle_count;

#define RDPQ_COMBINER_FLAT 0
#define RDPQ_BLENDER_MULTIPLY 0

static inline void rdpq_mode_push(void)
{
    host_rdpq_mode_push_count++;
    host_rdpq_mode_stack_depth++;
}
static inline void rdpq_mode_pop(void)
{
    host_rdpq_mode_pop_count++;
    host_rdpq_mode_stack_depth--;
}
static inline void rdpq_set_mode_standard(void) {}
static inline void rdpq_mode_combiner(int mode) { (void)mode; }
static inline void rdpq_mode_blender(int mode) { (void)mode; }
static inline void rdpq_mode_alphacompare(int mode) { (void)mode; }
static inline void rdpq_set_prim_color(color_t color) { (void)color; }
static inline void rdpq_triangle(const rdpq_trifmt_t *format,
                                 const float *v0, const float *v1,
                                 const float *v2)
{
    host_rdpq_triangle_count++;
    (void)format;
    (void)v0;
    (void)v1;
    (void)v2;
}

void sprite_free(sprite_t *sprite);

void *asset_load(const char *path, int *size);
void debugf(const char *format, ...);
void data_cache_hit_writeback(volatile const void *address,
                              unsigned long length);

#endif
