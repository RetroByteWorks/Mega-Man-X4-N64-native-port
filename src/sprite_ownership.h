#ifndef MMX4_SPRITE_OWNERSHIP_H
#define MMX4_SPRITE_OWNERSHIP_H

#include <libdragon.h>

static inline void sprite_free_and_clear(sprite_t **sprite)
{
    if (sprite && *sprite) {
        sprite_free(*sprite);
        *sprite = NULL;
    }
}

#endif
