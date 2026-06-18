//
// Created by hby on 22-12-2.
//

#ifndef CODE_IR_OPTIMIZE_H
#define CODE_IR_OPTIMIZE_H

#include "../../../include/IR.h"
#include "local_optimizations.h"

//// ============================ 优化入口 ============================

extern void IR_optimize();
extern void IR_optimize2();
extern void IR_optimize3();

//// ============================ 工具函数 ============================

// 删除函数中标记为 dead 的基本块
extern void remove_dead_block(IR_function *func);

// 删除基本块中标记为 dead 的语句
extern void remove_dead_stmt(IR_block *blk);

#endif // CODE_IR_OPTIMIZE_H
