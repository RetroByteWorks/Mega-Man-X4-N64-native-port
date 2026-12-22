#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "sprite_ownership.h"

static int free_count;

void sprite_free(sprite_t *sprite)
{
    assert(sprite != NULL);
    free_count++;
    free(sprite);
}

static sprite_t *new_sprite(uint16_t width, uint16_t height)
{
    sprite_t *sprite = calloc(1, sizeof(*sprite));
    assert(sprite != NULL);
    sprite->width = width;
    sprite->height = height;
    return sprite;
}

static int normal_x_walk_sheet_validate_or_clear(sprite_t **sheet)
{
    int available = *sheet &&
        (*sheet)->width == 214 && (*sheet)->height == 218;

    if (!available) {
        sprite_free_and_clear(sheet);
    }
    return available;
}

static void test_null_pointer_is_safe(void)
{
    sprite_t *sprite = NULL;

    sprite_free_and_clear(NULL);
    sprite_free_and_clear(&sprite);

    assert(sprite == NULL);
    assert(free_count == 0);
}

static void test_invalid_sprite_is_freed_once(void)
{
    sprite_t *sprite = new_sprite(32, 16);

    sprite_free_and_clear(&sprite);
    sprite_free_and_clear(&sprite);

    assert(sprite == NULL);
    assert(free_count == 1);
}

static void test_valid_sprite_is_not_rejected(void)
{
    sprite_t *sprite = new_sprite(16, 16);

    if (sprite->width != 16 || sprite->height != 16) {
        sprite_free_and_clear(&sprite);
    }

    assert(sprite != NULL);
    assert(free_count == 1);
    sprite_free_and_clear(&sprite);
    assert(free_count == 2);
}

static void test_rejected_pair_frees_both_once(void)
{
    sprite_t *before = new_sprite(16, 16);
    sprite_t *after = new_sprite(32, 16);

    if (!before || !after || before->width != 16 || before->height != 16 ||
        after->width != 16 || after->height != 16) {
        sprite_free_and_clear(&before);
        sprite_free_and_clear(&after);
    }

    sprite_free_and_clear(&before);
    sprite_free_and_clear(&after);
    assert(before == NULL);
    assert(after == NULL);
    assert(free_count == 4);
}

static void test_repeated_rejected_wall_loads_do_not_accumulate(void)
{
    for (int attempt = 0; attempt < 5; attempt++) {
        sprite_t *wall = new_sprite(640, 128);

        if (!wall || wall->width != 640 || wall->height != 160) {
            sprite_free_and_clear(&wall);
        }

        assert(wall == NULL);
    }

    assert(free_count == 9);
}

static void test_normal_x_walk_sheet_valid_missing_and_invalid_cases(void)
{
    int start_free_count = free_count;
    sprite_t *valid = new_sprite(214, 218);
    sprite_t *missing = NULL;
    sprite_t *invalid = new_sprite(214, 217);

    assert(normal_x_walk_sheet_validate_or_clear(&valid) == 1);
    assert(valid != NULL);
    assert(normal_x_walk_sheet_validate_or_clear(&missing) == 0);
    assert(missing == NULL);
    assert(normal_x_walk_sheet_validate_or_clear(&invalid) == 0);
    assert(invalid == NULL);

    assert(free_count == start_free_count + 1);
    sprite_free_and_clear(&valid);
    assert(free_count == start_free_count + 2);
}

int main(void)
{
    test_null_pointer_is_safe();
    test_invalid_sprite_is_freed_once();
    test_valid_sprite_is_not_rejected();
    test_rejected_pair_frees_both_once();
    test_repeated_rejected_wall_loads_do_not_accumulate();
    test_normal_x_walk_sheet_valid_missing_and_invalid_cases();
    puts("sprite ownership host tests: PASS");
    return 0;
}
