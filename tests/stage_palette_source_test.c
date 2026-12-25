#include "stage_palette_source.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static const uint8_t core_banks[STAGE_PALETTE_CORE_BANK_COUNT] = {
    119, 121, 122, 123, 124, 125,
};

static const uint8_t flash_indices[STAGE_PALETTE_CORE_BANK_COUNT][16] = {
    { 8, 9, 10, 15 },
    { 5, 6, 7, 14 },
    { 1, 4 },
    { 1, 2, 4, 8, 10 },
    { 2, 3, 4, 6, 7, 8, 9, 14, 15 },
    { 12, 13 },
};

static const uint8_t flash_counts[STAGE_PALETTE_CORE_BANK_COUNT] = {
    4, 4, 2, 5, 9, 2,
};

static uint16_t read_le16(const uint8_t *value)
{
    return (uint16_t)value[0] | ((uint16_t)value[1] << 8);
}

static void write_le16(uint8_t *value, uint16_t word)
{
    value[0] = (uint8_t)word;
    value[1] = (uint8_t)(word >> 8);
}

static uint16_t palette_word(uint32_t bank, uint32_t color)
{
    return (uint16_t)(((bank + color * 3u) & 0x1Fu) |
                      (((bank * 3u + color * 5u) & 0x1Fu) << 5) |
                      (((bank * 7u + color * 9u) & 0x1Fu) << 10));
}

static void make_asset(stage_asset_t *asset, uint8_t *palette)
{
    memset(asset, 0, sizeof(*asset));
    for (uint32_t bank = 0; bank < STG0_PALETTE_BANK_COUNT; bank++) {
        for (uint32_t color = 0; color < 16u; color++) {
            write_le16(palette + (bank * 16u + color) * 2u,
                       palette_word(bank, color));
        }
    }
    asset->palette = palette;
    asset->palette_bank_count = STG0_PALETTE_BANK_COUNT;
}

static int flash_index_is_expected(uint32_t core, uint32_t color)
{
    for (uint32_t index = 0; index < flash_counts[core]; index++) {
        if (flash_indices[core][index] == color) {
            return 1;
        }
    }
    return 0;
}

static void test_core_variants_and_transparency(
    const stage_palette_source_t *source, const uint8_t *palette,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16])
{
    uint32_t substitutions = 0;

    for (uint32_t core = 0; core < STAGE_PALETTE_CORE_BANK_COUNT; core++) {
        const uint16_t *normal = stage_palette_source_lookup(
            source, fallback, core_banks[core], STAGE_PALETTE_SOURCE_NORMAL, 0);
        const uint16_t *flash = stage_palette_source_lookup(
            source, fallback, core_banks[core], STAGE_PALETTE_SOURCE_FLASH, 0);

        for (uint32_t color = 0; color < 16u; color++) {
            uint16_t expected = stage_palette_source_ps1_word_to_n64_rgba16(
                read_le16(palette + (core_banks[core] * 16u + color) * 2u),
                color);
            assert(normal[color] == expected);
            if (flash_index_is_expected(core, color)) {
                assert(flash[color] ==
                       stage_palette_source_ps1_word_to_n64_rgba16(
                           0xFFFFu, color));
                substitutions++;
            } else {
                assert(flash[color] == normal[color]);
            }
        }
        assert((normal[0] & 1u) == 0);
        assert((flash[0] & 1u) == 0);
    }
    assert(substitutions == 26u);
}

static void test_bank120_and_animation(
    stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16])
{
    uint8_t resource[STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT *
                     STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES];
    const uint16_t *core_normal;
    const uint16_t *core_flash;

    memset(resource, 0, sizeof(resource));
    for (uint32_t color = 0; color < 16u; color++) {
        write_le16(resource + color * 2u, palette_word(120, color));
    }
    for (uint32_t frame = 1; frame <
         STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT; frame++) {
        uint16_t word = (uint16_t)(0x8000u | (frame * 0x0311u));
        for (uint32_t color = 0; color < 16u; color++) {
            write_le16(resource + frame * STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES +
                       color * 2u, (uint16_t)(word + color));
        }
    }
    /* Two animation frames have identical source contents and must share a
     * converted slot rather than receiving duplicate palette data. */
    memcpy(resource + 2u * STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES,
           resource + 1u * STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES,
           STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES);

    core_normal = stage_palette_source_lookup(
        source, fallback, 120, STAGE_PALETTE_SOURCE_NORMAL, 0);
    core_flash = stage_palette_source_lookup(
        source, fallback, 120, STAGE_PALETTE_SOURCE_FLASH, 0);
    assert(core_normal == core_flash);
    assert(core_normal[0] == stage_palette_source_ps1_word_to_n64_rgba16(
               palette_word(120, 0), 0));
    assert((core_normal[0] & 1u) == 0);

    assert(stage_palette_source_prepare_bank120_animation(
               source, resource, sizeof(resource),
               STAGE_PALETTE_BANK120_ANIMATION_FIRST_FRAME,
               STAGE_PALETTE_BANK120_ANIMATION_LAST_FRAME));
    assert(source->bank120_animation_frame_count ==
           STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT);
    assert(stage_palette_source_lookup(
               source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
               0) == core_normal);
    assert(stage_palette_source_lookup(
               source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
               1) == stage_palette_source_lookup(
               source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
               2));
    for (uint32_t frame = 1; frame <
         STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT; frame++) {
        const uint16_t *actual = stage_palette_source_lookup(
            source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
            (uint8_t)frame);
        for (uint32_t color = 0; color < 16u; color++) {
            assert(actual[color] ==
                   stage_palette_source_ps1_word_to_n64_rgba16(
                       read_le16(resource + frame *
                                 STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES +
                                 color * 2u), color));
        }
    }
    assert(stage_palette_source_lookup(
               source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
               12) == core_normal);
    assert(!stage_palette_source_prepare_bank120_animation(
               source, resource, sizeof(resource), 0, 11));
}

static void test_reset_and_unrelated_fallback(
    stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16])
{
    stage_palette_source_reset(source);
    assert(!source->initialized);
    assert(stage_palette_source_lookup(
               source, fallback, 119, STAGE_PALETTE_SOURCE_FLASH, 0) ==
           fallback[119]);
    assert(stage_palette_source_lookup(
               source, fallback, 5, STAGE_PALETTE_SOURCE_NORMAL, 0) ==
           fallback[5]);
    assert(stage_palette_source_lookup(
               source, fallback, 5, STAGE_PALETTE_SOURCE_FLASH, 0) ==
           fallback[5]);
    assert(stage_palette_source_lookup(
               source, fallback, 5, STAGE_PALETTE_SOURCE_BANK120_ANIMATION, 0) ==
           fallback[5]);
    assert(stage_palette_source_lookup(
               source, fallback, STG0_PALETTE_BANK_COUNT,
               STAGE_PALETTE_SOURCE_NORMAL, 0) == NULL);
}

static void test_persistent_selection_and_serial(
    stage_palette_source_t *source,
    const uint16_t fallback[STG0_PALETTE_BANK_COUNT][16])
{
    stage_palette_source_selection_t selection;
    uint8_t resource[STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT *
                     STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES];
    const uint16_t *normal = stage_palette_source_lookup(
        source, fallback, 119, STAGE_PALETTE_SOURCE_NORMAL, 0);
    const uint16_t *flash = stage_palette_source_lookup(
        source, fallback, 119, STAGE_PALETTE_SOURCE_FLASH, 0);
    const uint16_t *animation;

    memset(resource, 0, sizeof(resource));
    for (uint32_t frame = 0; frame <
         STAGE_PALETTE_BANK120_ANIMATION_FRAME_COUNT; frame++) {
        for (uint32_t color = 0; color < 16u; color++) {
            write_le16(resource + frame *
                       STAGE_PALETTE_BANK120_ANIMATION_FRAME_BYTES + color * 2u,
                       (uint16_t)(0x8000u |
                                  ((frame * 0x0311u) + color)));
        }
    }
    assert(stage_palette_source_prepare_bank120_animation(
               source, resource, sizeof(resource), 0, 11));

    stage_palette_source_selection_init(&selection);
    assert(selection.core_variant == STAGE_PALETTE_SOURCE_NORMAL);
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == normal);
    assert(!stage_palette_source_selection_consume_write(
               &selection, 0, STAGE_PALETTE_SOURCE_FLASH));
    assert(stage_palette_source_selection_consume_write(
               &selection, 1, STAGE_PALETTE_SOURCE_FLASH));
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == flash);
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 120) ==
           stage_palette_source_lookup(source, fallback, 120,
                                       STAGE_PALETTE_SOURCE_FLASH, 0));
    assert(!stage_palette_source_selection_consume_write(
               &selection, 1, STAGE_PALETTE_SOURCE_NORMAL));
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == flash);

    stage_palette_source_selection_note_bank120_animation(&selection, 3);
    animation = stage_palette_source_lookup_selected(
        source, fallback, &selection, 120);
    assert(animation == stage_palette_source_lookup(
               source, fallback, 120, STAGE_PALETTE_SOURCE_BANK120_ANIMATION,
               3));
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == flash);

    /* A later core write wins over the animation event and persists when the
     * serial does not advance. */
    assert(stage_palette_source_selection_consume_write(
               &selection, 2, STAGE_PALETTE_SOURCE_NORMAL));
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == normal);
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 120) ==
           stage_palette_source_lookup(source, fallback, 120,
                                       STAGE_PALETTE_SOURCE_NORMAL, 0));
    assert(!stage_palette_source_selection_consume_write(
               &selection, 2, STAGE_PALETTE_SOURCE_FLASH));
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == normal);

    stage_palette_source_selection_init(&selection);
    assert(stage_palette_source_lookup_selected(
               source, fallback, &selection, 119) == normal);
}

int main(void)
{
    uint8_t palette[STG0_PALETTE_BANK_COUNT * 16u * 2u];
    uint16_t fallback[STG0_PALETTE_BANK_COUNT][16];
    stage_asset_t asset;
    stage_palette_source_t source;

    memset(fallback, 0xA5, sizeof(fallback));
    make_asset(&asset, palette);
    assert(stage_palette_source_init(&source, &asset));
    assert(((uintptr_t)source.core_normal_banks & 7u) == 0);
    assert(((uintptr_t)source.core_flash_banks & 7u) == 0);
    assert(((uintptr_t)source.core_bank120 & 7u) == 0);
    assert(((uintptr_t)source.bank120_animation_frames & 7u) == 0);
    test_core_variants_and_transparency(&source, palette, fallback);
    test_bank120_and_animation(&source, fallback);
    stage_palette_source_reset(&source);
    assert(stage_palette_source_init(&source, &asset));
    test_persistent_selection_and_serial(&source, fallback);
    test_reset_and_unrelated_fallback(&source, fallback);
    return 0;
}
