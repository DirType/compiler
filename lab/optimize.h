#ifndef OPTIMIZE_H
#define OPTIMIZE_H

/* 对全局 ir_list 做 IR 层优化：
 * - 常量折叠与传播
 * - 复写传播
 * - 死代码消除
 * 多个 Pass 迭代执行直到收敛。
 */
void optimize_ir(void);

#endif
