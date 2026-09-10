#include "diag.h"

#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

#include "source.h"

int fileno(FILE *stream);

#define C_BOLD "\033[1m"
#define C_RED "\033[31m"
#define C_CYAN "\033[36m"
#define C_GREEN "\033[32m"
#define C_RESET "\033[0m"

static const char *g_filename = "<input>";
static diag_mode_t g_mode = DIAG_CLASSIC;

void diag_init(const char *filename, diag_mode_t mode)
{
    g_filename = filename ? filename : "<input>";
    g_mode = mode;
}

diag_mode_t diag_mode(void)
{
    return g_mode;
}

static int use_color(void)
{
    return isatty(fileno(stdout));
}

/* 旧格式，与课程测试脚本（lab1/lab2 test.py）匹配，保持不变 */
static void diag_classic(int line, const char *kind, const char *msg)
{
    printf("Error type %s at Line %d: %s\n", kind, line, msg ? msg : "");
}

/* 新格式：file:line:col: error[kind]: msg + 源码行 + caret */
static void diag_pretty(int line, int col, const char *kind, const char *msg)
{
    const char *src;
    int i, color = use_color();

    if (col < 1)
        col = 1;

    if (color) {
        printf("%s%s:%d:%d:%s %serror[%s]:%s %s\n",
               C_BOLD, g_filename, line, col, C_RESET,
               C_RED, kind, C_RESET, msg ? msg : "");
    } else {
        printf("%s:%d:%d: error[%s]: %s\n", g_filename, line, col, kind, msg ? msg : "");
    }

    src = source_line(line);
    if (src) {
        if (color)
            printf("%s%5d |%s %s\n", C_CYAN, line, C_RESET, src);
        else
            printf("%5d | %s\n", line, src);

        if (color)
            printf("%s      |%s ", C_CYAN, C_RESET);
        else
            printf("      | ");
        for (i = 1; i < col; i++)
            putchar(' ');
        if (color)
            printf("%s^%s\n", C_GREEN, C_RESET);
        else
            printf("^\n");
    }
}

void diag_report(int line, int col, const char *kind, const char *fmt, ...)
{
    char msg[512];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    if (g_mode == DIAG_PRETTY)
        diag_pretty(line, col, kind, msg);
    else
        diag_classic(line, kind, msg);
}
