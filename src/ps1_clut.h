#ifndef MMX4_PS1_CLUT_H
#define MMX4_PS1_CLUT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t encoded;
    uint16_t x_units;
    uint16_t x_words;
    uint16_t y;
} ps1_clut_address_t;

/* The encoded horizontal field is measured in 16-word units. */
ps1_clut_address_t ps1_decode_clut_address(uint16_t encoded);

/* Resolve a CLUT into a linear palette-upload word offset. */
bool ps1_clut_archive_word_offset(uint16_t encoded,
                                  uint16_t origin_x_words,
                                  uint16_t origin_y,
                                  uint16_t row_words,
                                  uint32_t *offset);

#endif
