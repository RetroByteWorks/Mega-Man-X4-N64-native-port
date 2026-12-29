#include "stage_glass_diagnostic.h"
#include "title_screen.h"

#if STAGE_GLASS_BLEND_DIAGNOSTIC

#include <stdint.h>

#define GLASS_DIAGNOSTIC_FONT_ID 1
#define GLASS_DIAGNOSTIC_CELL_SIZE 14
#define GLASS_DIAGNOSTIC_PANEL_Y 132
#define GLASS_DIAGNOSTIC_PANEL_WIDTH 104
#define GLASS_DIAGNOSTIC_PANEL_X(index) \
    (4 + (int)(index) * GLASS_DIAGNOSTIC_PANEL_WIDTH)

static const uint8_t glass_diagnostic_backgrounds[] = { 0u, 16u, 31u };
static const uint8_t glass_diagnostic_sources[] = { 8u, 16u, 31u };

static uint8_t glass_diagnostic_clamped_add(uint8_t background,
                                            uint8_t source)
{
    uint16_t sum = (uint16_t)background + (uint16_t)source;
    return sum > 31u ? 31u : (uint8_t)sum;
}

static color_t glass_diagnostic_rgb555(uint8_t value)
{
    return RGBA32((uint32_t)value << 3, (uint32_t)value << 3,
                  (uint32_t)value << 3, 255);
}

static void glass_diagnostic_fill(int x, int y, uint8_t value)
{
    rdpq_set_mode_fill(glass_diagnostic_rgb555(value));
    rdpq_fill_rectangle(x, y, x + GLASS_DIAGNOSTIC_CELL_SIZE,
                        y + GLASS_DIAGNOSTIC_CELL_SIZE);
}

static void glass_diagnostic_draw_source(int x, int y, uint8_t source,
                                         bool half_strength)
{
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    if (half_strength) {
        /* The matrix uses PRIM as a source, while production glass uses the
         * equivalent TEX0 expression.  Both preserve the source alpha. */
        rdpq_set_env_color(RGBA32(128, 128, 128, 255));
        rdpq_mode_combiner(RDPQ_COMBINER1(
            (PRIM, 0, ENV, 0), (0, 0, 0, PRIM)));
    } else {
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    }
    rdpq_mode_blender(RDPQ_BLENDER_ADDITIVE);
    rdpq_set_prim_color(glass_diagnostic_rgb555(source));
    rdpq_fill_rectangle(x, y, x + GLASS_DIAGNOSTIC_CELL_SIZE,
                        y + GLASS_DIAGNOSTIC_CELL_SIZE);
}

static void glass_diagnostic_draw_panel(uint32_t panel_index,
                                        const char *label,
                                        bool half_strength,
                                        bool reference,
                                        bool font_available)
{
    const int panel_x = GLASS_DIAGNOSTIC_PANEL_X(panel_index);
    const int label_y = GLASS_DIAGNOSTIC_PANEL_Y - 14;

    if (font_available) {
        rdpq_set_mode_standard();
        rdpq_text_print(NULL, GLASS_DIAGNOSTIC_FONT_ID, panel_x, label_y,
                        label);
    }
    for (uint32_t row = 0; row < 3u; row++) {
        for (uint32_t column = 0; column < 3u; column++) {
            const uint8_t background = glass_diagnostic_backgrounds[row];
            const uint8_t source = glass_diagnostic_sources[column];
            const int x = panel_x + (int)column * GLASS_DIAGNOSTIC_CELL_SIZE;
            const int y = GLASS_DIAGNOSTIC_PANEL_Y +
                (int)row * GLASS_DIAGNOSTIC_CELL_SIZE;

            if (reference) {
                glass_diagnostic_fill(
                    x, y, glass_diagnostic_clamped_add(background, source));
            } else {
                glass_diagnostic_fill(x, y, background);
                glass_diagnostic_draw_source(x, y, source, half_strength);
            }
        }
    }
}

static void glass_diagnostic_draw_index_zero_test(bool font_available)
{
    const int y = 190;

    /* A CI4 index-zero texel is converted to alpha 0.  This primitive uses
     * the same alpha value and the same alpha-compare threshold without
     * uploading a second texture or palette.  If alpha compare were disabled,
     * the white source would replace the gray destination. */
    glass_diagnostic_fill(8, y, 16);
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_mode_blender(RDPQ_BLENDER_ADDITIVE);
    rdpq_set_prim_color(RGBA32(248, 248, 248, 0));
    rdpq_fill_rectangle(8, y, 8 + GLASS_DIAGNOSTIC_CELL_SIZE,
                        y + GLASS_DIAGNOSTIC_CELL_SIZE);

    if (font_available) {
        rdpq_set_mode_standard();
        rdpq_text_printf(NULL, GLASS_DIAGNOSTIC_FONT_ID, 28, y + 2,
                         "INDEX0 alpha=0 discarded; gray unchanged");
    }
}

void stage_glass_blend_diagnostic_poll(stage_renderer_t *renderer,
                                       joypad_buttons_t pressed)
{
    if (!renderer) {
        return;
    }

    stage_glass_blend_mode_t mode =
        stage_renderer_get_glass_blend_mode(renderer);
    if (pressed.c_up) {
        do {
            mode = (stage_glass_blend_mode_t)(
                (mode + 1u) % STAGE_GLASS_BLEND_MODE_COUNT);
        } while (mode == STAGE_GLASS_BLEND_MODE_CPU_SATURATED &&
                 !stage_renderer_glass_cpu_reference_available(renderer));
        stage_renderer_set_glass_blend_mode(renderer, mode);
    } else if (pressed.c_down) {
        do {
            mode = mode == 0 ? STAGE_GLASS_BLEND_MODE_COUNT - 1
                             : (stage_glass_blend_mode_t)(mode - 1u);
        } while (mode == STAGE_GLASS_BLEND_MODE_CPU_SATURATED &&
                 !stage_renderer_glass_cpu_reference_available(renderer));
        stage_renderer_set_glass_blend_mode(renderer, mode);
    }

    if (pressed.l || pressed.r) {
        stage_renderer_adjust_glass_source_brightness(
            renderer, pressed.l ? -16 : 16);
    }
    if (pressed.z) {
        stage_renderer_cycle_glass_source_tint(renderer, 1);
    }

    if (pressed.c_up || pressed.c_down || pressed.l || pressed.r || pressed.z) {
        debugf("glass scene: mode=%s opacity=%u cpu_reference=%u\n",
               stage_renderer_glass_blend_mode_name(
                   stage_renderer_get_glass_blend_mode(renderer)),
               (unsigned)stage_renderer_get_glass_blend_opacity(renderer),
               stage_renderer_glass_cpu_reference_available(renderer) ? 1u : 0u);
    }
}

void stage_glass_blend_diagnostic_draw_overlay(
    stage_renderer_t *renderer, uint32_t frame_processing_us)
{
    static bool setup_logged;

    if (!renderer || !renderer->initialized) {
        return;
    }

    /* The title owns the builtin font load. Diagnostic builds transfer that
     * registration across the title-to-gameplay handoff; never load or
     * register the builtin again from a per-frame overlay. */
    const bool font_available = title_screen_debug_font_available();
    if (font_available && !setup_logged) {
        debugf("glass blend diagnostic: variant=%s matrix=B(0,16,31) "
               "F(8,16,31) reference=clamp(B+F)\n",
               stage_renderer_glass_blend_mode_name(
                   stage_renderer_get_glass_blend_mode(renderer)));
        setup_logged = true;
    }

    if (font_available) {
        rdpq_set_mode_standard();
        rdpq_text_printf(NULL, GLASS_DIAGNOSTIC_FONT_ID, 4, 104,
                         "GLASS SCENE: C-UP/DOWN mode; L/R brightness; Z tint");
        rdpq_text_printf(NULL, GLASS_DIAGNOSTIC_FONT_ID, 4, 114,
                         "MODE: %s  ALPHA:64  SRC:%u%% %s  FRAME:%uus",
                         stage_renderer_glass_blend_mode_name(
                             stage_renderer_get_glass_blend_mode(renderer)),
                         (unsigned)((stage_renderer_get_glass_source_brightness(
                             renderer) * 100u + 127u) / 255u),
                         stage_renderer_get_glass_source_tint_name(renderer),
                         (unsigned)frame_processing_us);
    }
    glass_diagnostic_draw_panel(0, "FULL ADD", false, false, font_available);
    glass_diagnostic_draw_panel(1, "HALF ADD", true, false, font_available);
    glass_diagnostic_draw_panel(2, "PS1 CLAMP", false, true, font_available);
    glass_diagnostic_draw_index_zero_test(font_available);

    /* Leave the same ordinary indexed state expected by subsequent dynamic
     * submissions.  No texture or TLUT upload is performed here. */
    rdpq_set_mode_standard();
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_mode_alphacompare(1);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
}

#endif
