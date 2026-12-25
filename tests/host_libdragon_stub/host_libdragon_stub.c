#include <stdarg.h>

unsigned host_rdpq_mode_push_count;
unsigned host_rdpq_mode_pop_count;
unsigned host_rdpq_mode_stack_depth;
unsigned host_rdpq_triangle_count;

void *asset_load(const char *path, int *size)
{
    (void)path;
    if (size) {
        *size = 0;
    }
    return 0;
}

void debugf(const char *format, ...)
{
    (void)format;
}

void data_cache_hit_writeback(volatile const void *address,
                              unsigned long length)
{
    (void)address;
    (void)length;
}
