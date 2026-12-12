#include "stage_searchlight.h"

#include <libdragon.h>

#define STAGE_SEARCHLIGHT_EFFECT_ID 7u
#define STAGE_SEARCHLIGHT_QUAD_ID 0u
#define STAGE_SEARCHLIGHT_ALPHA 128u
#define STAGE_SEARCHLIGHT_REFERENCE_CAMERA_X 40
#define STAGE_SEARCHLIGHT_REFERENCE_CAMERA_Y 256

typedef struct {
    uint8_t type;
    int16_t x;
    int16_t y;
} stage_searchlight_spawner_t;

typedef struct {
    int16_t vertices[8];
    uint16_t extent;
} stage_searchlight_shape_t;

/* This is the original ST00_00 search_light_spawners table.  The final entry
 * in the PS1 table is its 0xFF sentinel and is not needed by this fixed pass. */
static const stage_searchlight_spawner_t st00_searchlight_spawners[] = {
    { 0, 1072, 512 },
    { 0, 2457, 512 },
    { 2,    0, 512 },
    { 3,  245, 512 },
    { 2,  738, 512 },
    { 2, 1093, 512 },
    { 3, 1712, 512 },
    { 4,  128, 336 },
    { 4,  736, 336 },
    { 5, 1136, 336 },
    { 4, 1696, 336 },
};

/* Original quad_00_search_light.c shape data, in vertex order 0, 1, 2, 3. */
static const stage_searchlight_shape_t st00_searchlight_shapes[6] = {
    { {    0, -0x100,  0x80, -0x100,  0x28, 0, 0, 0 }, 0x60 },
    { { -0x80, -0x100,    0, -0x100,  0x28, 0, 0, 0 }, 0x60 },
    { {    0, -0x100,  0x50, -0x100,  0x10, 0, 0, 0 }, 0x80 },
    { { -0x50, -0x100,    0, -0x100,  0x10, 0, 0, 0 }, 0x80 },
    { {    0,  -0x50,  0x10,  -0x50,   0x2, 0, 0, 0 }, 0x30 },
    { {  -0x10, -0x50,    0,  -0x50,   0x2, 0, 0, 0 }, 0x30 },
};

/* Original non-Saturn PS1 direct color words.  Type pairs 0/1, 2/3, and 4/5
 * select entries 0, 1, and 2 respectively. */
static const uint16_t st00_searchlight_colors[3] = {
    0x33FF,
    0x179E,
    0x0E9C,
};

static uint8_t expand_5_to_8(uint8_t value)
{
    return (uint8_t)(value * 8u + (value >> 2));
}

static color_t searchlight_color(uint16_t ps1_word)
{
    /* quad_00_search_light.c extracts these direct words as five-bit R, G, B
     * channels.  Preserve that ordering when creating the N64 color. */
    uint8_t red = (uint8_t)(ps1_word & 0x1Fu);
    uint8_t green = (uint8_t)((ps1_word >> 5) & 0x1Fu);
    uint8_t blue = (uint8_t)((ps1_word >> 10) & 0x1Fu);

    return RGBA32(expand_5_to_8(red), expand_5_to_8(green),
                  expand_5_to_8(blue), STAGE_SEARCHLIGHT_ALPHA);
}

static bool searchlight_intersects_viewport(const stage_searchlight_t *renderer,
                                            const stage_searchlight_spawner_t *spawner,
                                            const stage_searchlight_shape_t *shape)
{
    int left = spawner->x - renderer->origin_x;
    int top = spawner->y - renderer->origin_y;
    int right = left;
    int bottom = top;

    for (int index = 0; index < 4; index++) {
        int x = left + shape->vertices[index * 2];
        int y = top + shape->vertices[index * 2 + 1];
        if (x < left) left = x;
        if (x > right) right = x;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
    }

    /* The public viewport constants are unsigned for asset dimensions.  Cast
     * them here so negative screen-space coordinates remain valid when a beam
     * enters from the left or top edge. */
    return right > 0 && left < (int)STAGE_SEARCHLIGHT_VIEWPORT_WIDTH &&
           bottom > 0 && top < (int)STAGE_SEARCHLIGHT_VIEWPORT_HEIGHT;
}

static void draw_searchlight_quad(const stage_searchlight_t *renderer,
                                  const stage_searchlight_spawner_t *spawner,
                                  const stage_searchlight_shape_t *shape,
                                  color_t color)
{
    float vertex0[2] = {
        (float)(spawner->x - renderer->origin_x + shape->vertices[0]),
        (float)(spawner->y - renderer->origin_y + shape->vertices[1]),
    };
    float vertex1[2] = {
        (float)(spawner->x - renderer->origin_x + shape->vertices[2]),
        (float)(spawner->y - renderer->origin_y + shape->vertices[3]),
    };
    float vertex2[2] = {
        (float)(spawner->x - renderer->origin_x + shape->vertices[4]),
        (float)(spawner->y - renderer->origin_y + shape->vertices[5]),
    };
    float vertex3[2] = {
        (float)(spawner->x - renderer->origin_x + shape->vertices[6]),
        (float)(spawner->y - renderer->origin_y + shape->vertices[7]),
    };

    /* The PS1 emits vertices 0, 1, 3, 2 for its POLY_F4. */
    rdpq_set_prim_color(color);
    rdpq_triangle(&TRIFMT_FILL, vertex0, vertex1, vertex3);
    rdpq_triangle(&TRIFMT_FILL, vertex0, vertex3, vertex2);
}

void stage_searchlight_init(stage_searchlight_t *searchlight)
{
    if (!searchlight) {
        return;
    }

    *searchlight = (stage_searchlight_t){
        .origin_x = STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_X,
        .origin_y = STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_Y,
        .initialized = true,
    };

    debugf("stage searchlight: fixed ST00_00 effect=%u quad=%u origin=(%d,%d)\n",
           STAGE_SEARCHLIGHT_EFFECT_ID, STAGE_SEARCHLIGHT_QUAD_ID,
           searchlight->origin_x, searchlight->origin_y);
}

void stage_searchlight_set_camera(stage_searchlight_t *searchlight,
                                  int16_t camera_world_x,
                                  int16_t camera_world_y)
{
    if (!searchlight) {
        return;
    }
    searchlight->origin_x = STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_X +
        camera_world_x - STAGE_SEARCHLIGHT_REFERENCE_CAMERA_X;
    searchlight->origin_y = STAGE_SEARCHLIGHT_DEFAULT_ORIGIN_Y +
        camera_world_y - STAGE_SEARCHLIGHT_REFERENCE_CAMERA_Y;
}

void stage_searchlight_draw(stage_searchlight_t *searchlight)
{
    if (!searchlight || !searchlight->initialized) {
        return;
    }

    uint8_t visible_count = 0;

    if (!searchlight->diagnostics_logged) {
        debugf("stage searchlight: first draw begin spawners=%u\n",
               (unsigned)(sizeof(st00_searchlight_spawners) /
                          sizeof(st00_searchlight_spawners[0])));
    }

    /* The original effect is a semitransparent untextured quad.  The N64
     * equivalent uses the flat combiner plus alpha blending.  A fixed alpha is
     * used here because the PS1 GPU draw-mode blend equation is not encoded in
     * the STG0 asset; sweeping and intensity animation are deliberately deferred. */
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_alphacompare(0);

    for (uint32_t index = 0;
         index < sizeof(st00_searchlight_spawners) /
                     sizeof(st00_searchlight_spawners[0]);
         index++) {
        const stage_searchlight_spawner_t *spawner =
            &st00_searchlight_spawners[index];
        const stage_searchlight_shape_t *shape =
            &st00_searchlight_shapes[spawner->type];

        if (!searchlight_intersects_viewport(searchlight, spawner, shape)) {
            continue;
        }

        draw_searchlight_quad(searchlight, spawner, shape,
                              searchlight_color(
                                  st00_searchlight_colors[spawner->type >> 1]));
        visible_count++;
    }

    rdpq_mode_pop();

    /* This is intentionally not emitted every frame.  It gives a useful
     * confirmation without turning the emulator debug channel into a frame log. */
    if (!searchlight->diagnostics_logged ||
        visible_count != searchlight->visible_count) {
        searchlight->visible_count = visible_count;
        searchlight->diagnostics_logged = true;
        debugf("stage searchlight: fixed visible beams=%u\n",
               (unsigned)visible_count);
    }
}
