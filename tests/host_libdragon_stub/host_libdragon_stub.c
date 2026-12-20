#include <stdarg.h>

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
