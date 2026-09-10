#include "source.h"

#include <stdio.h>
#include <string.h>

#define MAX_LINES 65536
#define MAX_LINE_LEN 1024

static char lines[MAX_LINES][MAX_LINE_LEN];
static int line_count = 0;

void source_load(FILE *f)
{
    char buf[MAX_LINE_LEN];
    size_t len;

    line_count = 0;
    if (!f)
        return;

    while (line_count < MAX_LINES && fgets(buf, sizeof(buf), f)) {
        len = strlen(buf);
        /* 去掉行尾的 \n 与 \r */
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
            buf[--len] = '\0';
        snprintf(lines[line_count], MAX_LINE_LEN, "%s", buf);
        line_count++;
    }
}

const char *source_line(int n)
{
    if (n < 1 || n > line_count)
        return NULL;
    return lines[n - 1];
}

int source_line_count(void)
{
    return line_count;
}
