#ifndef UTIL_H
#define UTIL_H

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// #define DEBUG_MODE

#ifdef DEBUG_MODE
// #define DEBUG_AST
// #define DEBUG_SEM
#endif

enum log_level { DEBUG = 0,
                 INFO,
                 WARNING,
                 ERROR };

#ifndef LOG_MIN_LEVEL
#define LOG_MIN_LEVEL DEBUG
#endif

#ifdef DEBUG_MODE
#define log(level, fmt, ...)                                      \
    do {                                                          \
        if ((level) >= LOG_MIN_LEVEL) {                           \
            const char *lvl = ((level) == DEBUG)     ? "DEBUG"    \
                              : ((level) == INFO)    ? "INFO"     \
                              : ((level) == WARNING) ? "WARNING"  \
                                                     : "ERROR";   \
            fprintf(stderr, "%s: " fmt "\n", lvl, ##__VA_ARGS__); \
        }                                                         \
    } while (0)
#else
#define log(...) ((void)0)
#endif

char *dup_string(const char *s);

#endif
