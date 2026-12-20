#include <assert.h>
#include <stdint.h>

#include "ps1_clut.h"

int main(void)
{
    ps1_clut_address_t address = ps1_decode_clut_address(0x7806);
    uint32_t offset = 0;

    assert(address.x_units == 6);
    assert(address.x_words == 96);
    assert(address.y == 480);
    assert(ps1_clut_archive_word_offset(0x7806, 0, 480, 256, &offset));
    assert(offset == 96);
    assert(ps1_clut_archive_word_offset(0x7907, 0, 480, 256, &offset));
    assert(offset == 1136);
    assert(!ps1_clut_archive_word_offset(0x7806, 0, 481, 256, &offset));
    return 0;
}
