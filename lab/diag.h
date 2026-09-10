#ifndef DIAG_H
#define DIAG_H

#include "util.h"

/* 诊断输出模式：
 * DIAG_CLASSIC —— 保持与课程测试脚本兼容的旧格式（默认）
 * DIAG_PRETTY  —— 对标 clang 的 file:line:col + 源码行 + caret 格式
 */
typedef enum { DIAG_CLASSIC,
               DIAG_PRETTY } diag_mode_t;

void diag_init(const char *filename, diag_mode_t mode);
diag_mode_t diag_mode(void);

/* 统一诊断输出入口。
 * kind: 错误类别字符串，如 "A"、"B" 或语义错误编号 "1".."19"。
 * line/col: 1 起始的行号、列号。
 * fmt, ...: 错误消息（printf 风格）。
 */
void diag_report(int line, int col, const char *kind, const char *fmt, ...);

#endif
