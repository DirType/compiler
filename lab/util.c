#include "util.h"

#include <stdlib.h>

char *dup_string(const char *s)
{
    size_t len;
    char *copy;

    if (!s)
        return NULL;

    len = strlen(s) + 1;
    copy = (char *)malloc(len);
    if (!copy)
        return NULL;

    memcpy(copy, s, len);
    return copy;
}
