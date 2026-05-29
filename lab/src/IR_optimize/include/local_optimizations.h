//
// 局部优化: 在单个基本块内部完成的中间代码优化
//

#ifndef CODE_LOCAL_OPTIMIZATIONS_H
#define CODE_LOCAL_OPTIMIZATIONS_H

#include <IR.h>

//// ============================ 局部常量折叠 ============================

// 在基本块内部:
//   1. 追踪变量到常量的映射, 将后续使用替换为常量值
//   2. 若二元运算的操作数均为常量, 则直接计算出结果并替换为赋值语句
// 注意: 只需前向遍历一次基本块即可完成
extern void local_constant_folding(IR_block *blk);

//// ============================ 局部公共子表达式消除 ============================

// 在基本块内部:
//   1. 若同一个表达式 (x op y) 出现了多次, 且操作数在两次出现之间未被重定义,
//      则将后续出现的表达式替换为第一次计算结果的引用
//   2. 当某个变量被重定义时, 将包含该变量的表达式从可用表达式集合中移除
// 注意: 只需前向遍历一次基本块即可完成
extern void local_common_subexpression_elimination(IR_block *blk);

//// ============================ 局部无用代码消除 ============================

// 在基本块内部:
//   1. 反向遍历基本块, 维护"活跃变量"集合
//   2. 若某条赋值语句 (OP / ASSIGN) 定义的变量不在活跃变量集合中,
//      则该语句是无用的, 标记为 dead
//   3. 注意: store / call / if / goto / return / read / write 等有副作用的语句不可删除
//   4. 最后调用 remove_dead_stmt 删除标记为 dead 的语句
extern void local_dead_code_elimination(IR_block *blk);

#endif //CODE_LOCAL_OPTIMIZATIONS_H
