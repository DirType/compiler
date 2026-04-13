#ifndef UTIL_H
#define UTIL_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define DEBUG

#ifdef DEBUG
#define DEBUG_AST
#define DEBUG_SEM
#endif

char *dup_string(const char *s);

#endif
