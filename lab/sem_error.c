#include <stdio.h>

#include "sem_error.h"

static int semantic_error_count = 0;

void sem_error_reset()
{
    semantic_error_count = 0;
}

void sem_error_report(int type, int line, const char *msg)
{
    printf("Error type %d at Line %d: %s\n", type, line, msg ? msg : "");
    semantic_error_count++;
}

int sem_error_count()
{
    return semantic_error_count;
}
