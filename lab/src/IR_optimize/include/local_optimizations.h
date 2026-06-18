#ifndef CODE_LOCAL_OPTIMIZATIONS_H
#define CODE_LOCAL_OPTIMIZATIONS_H

#include "../../../include/IR.h"

//// ============================ 局部常量折叠 ============================

extern bool local_constant_folding(IR_block *blk);

//// ============================ 局部公共子表达式消除 ============================

extern bool local_common_subexpression_elimination(IR_block *blk);

//// ============================ 局部复制传播 ============================

extern bool local_copy_propagation(IR_block *blk);

//// ============================ 局部无用代码消除 ============================

extern bool local_dead_code_elimination(IR_block *blk, IR_function *func);

#endif // CODE_LOCAL_OPTIMIZATIONS_H
