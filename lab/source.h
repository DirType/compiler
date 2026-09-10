#ifndef SOURCE_H
#define SOURCE_H

#include <stdio.h>

/* 把源文件按行缓存到内存，供诊断信息打印源码上下文。
 * source_load 从流当前位置开始读到 EOF；调用方负责在随后 rewind/重新定位。
 */
void source_load(FILE *f);

/* 返回第 n 行（1 起始）的源码文本；越界返回 NULL。
 * 返回指针由模块内部持有，调用方只读、勿释放。
 */
const char *source_line(int n);

int source_line_count(void);

#endif
