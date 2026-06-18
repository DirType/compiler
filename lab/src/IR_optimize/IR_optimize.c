#include "include/IR_optimize.h"
#include "include/loop_invariant_code_motion.h"

void remove_dead_block(IR_function *func)
{
    for (ListNode_IR_block_ptr *i = func->blocks.head; i;) {
        IR_block *blk = i->val;
        if (blk->dead) {
            RDELETE(IR_block, blk);
            i = VCALL(func->blocks, delete, i);
        } else
            i = i->nxt;
    }
}

void remove_dead_stmt(IR_block *blk)
{
    for (ListNode_IR_stmt_ptr *j = blk->stmts.head; j;) {
        IR_stmt *stmt = j->val;
        if (stmt->dead) {
            RDELETE(IR_stmt, stmt);
            j = VCALL(blk->stmts, delete, j);
            continue;
        } else
            j = j->nxt;
    }
}

void IR_optimize()
{
    for_vec(IR_function_ptr, i, ir_program_global->functions)
    {
        IR_function *func = *i;

        //// 局部优化: 迭代至不动点
        bool changed;
        int max_iterations = 5;
        do {
            changed = false;

            for_list(IR_block_ptr, j, func->blocks)
            {
                IR_block *blk = j->val;
                if (blk->dead)
                    continue;

                changed |= local_constant_folding(blk);
                changed |= local_common_subexpression_elimination(blk);
                changed |= local_copy_propagation(blk);
                changed |= local_dead_code_elimination(blk, func);
            }

            remove_dead_block(func);
        } while (changed && --max_iterations > 0);

        //// 循环不变式外提
        LoopInvariantCodeMotion_optimize(func);

        //// 外提后再次局部优化
        max_iterations = 3;
        do {
            changed = false;

            for_list(IR_block_ptr, j, func->blocks)
            {
                IR_block *blk = j->val;
                if (blk->dead)
                    continue;

                changed |= local_constant_folding(blk);
                changed |= local_common_subexpression_elimination(blk);
                changed |= local_copy_propagation(blk);
                changed |= local_dead_code_elimination(blk, func);
            }

            remove_dead_block(func);
        } while (changed && --max_iterations > 0);
    }
}
