#ifndef CFG_H
#define CFG_H

#include <stdio.h>

/* 把三地址码 IR 划分基本块并构造控制流图，以 Graphviz DOT 输出到 out。 */
void cfg_dot(FILE *out);

#endif
