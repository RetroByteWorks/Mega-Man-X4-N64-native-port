#include "ps1_clut.h"

ps1_clut_address_t ps1_decode_clut_address(uint16_t encoded)
{
    ps1_clut_address_t address;

    address.encoded = encoded;
    address.x_units = (uint16_t)(encoded & 0x3Fu);
    address.x_words = (uint16_t)(address.x_units * 16u);
    address.y = (uint16_t)((encoded >> 6) & 0x1FFu);
    return address;
}

bool ps1_clut_archive_word_offset(uint16_t encoded,
                                  uint16_t origin_x_words,
                                  uint16_t origin_y,
                                  uint16_t row_words,
                                  uint32_t *offset)
{
    ps1_clut_address_t address = ps1_decode_clut_address(encoded);
    uint32_t row;

    if (!offset || address.x_words < origin_x_words ||
        address.y < origin_y || row_words == 0) {
        return false;
    }
    row = (uint32_t)(address.y - origin_y);
    *offset = row * row_words + (uint32_t)(address.x_words - origin_x_words);
    return true;
}
