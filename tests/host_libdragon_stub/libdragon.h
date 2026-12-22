#ifndef MMX4_HOST_LIBDRAGON_H
#define MMX4_HOST_LIBDRAGON_H

#include <stdint.h>

typedef struct sprite_s {
    uint16_t width;
    uint16_t height;
} sprite_t;

void sprite_free(sprite_t *sprite);

void *asset_load(const char *path, int *size);
void debugf(const char *format, ...);

#endif
