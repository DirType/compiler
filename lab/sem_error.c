#include <stdio.h>

#include "diag.h"
#include "sem_error.h"

static int semantic_error_count = 0;

void sem_error_reset()
{
    semantic_error_count = 0;
}

void sem_error_report(int type, int line, const char *msg)
{
    char kind[16];
    snprintf(kind, sizeof(kind), "%d", type);
    diag_report(line, 1, kind, "%s", msg ? msg : "");
    semantic_error_count++;
}

int sem_error_count()
{
    return semantic_error_count;
}
