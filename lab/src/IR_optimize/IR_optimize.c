//
// 中间代码优化入口: 局部优化 + 循环不变式外提
//

#include <IR_optimize.h>
#include <loop_invariant_code_motion.h>

//// ============================ 工具函数 ============================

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

//// ============================ 优化 Pipeline ============================

void IR_optimize1()
{
    /*
     * 优化流程:
     *   对每个函数:
     *     1. 遍历每个基本块, 执行局部优化:
     *        a) 局部常量折叠 (计算常量表达式)
     *        b) 局部公共子表达式消除 (消除块内重复计算)
     *        c) 局部无用代码消除 (删除不被使用的赋值)
     *     2. 循环不变式外提 (LICM)
     *
     * 可以按需多次迭代局部优化, 因为一种优化可能暴露出新的优化机会.
     * 例如: 常量折叠后可能暴露出新的公共子表达式;
     *       公共子表达式消除后可能暴露出新的无用代码.
     */

    for_vec(IR_function_ptr, i, ir_program_global->functions)
    {
        IR_function *func = *i;

        //// 局部优化: 在每个基本块内部完成
        //// 可以迭代多次以充分优化 (常量折叠 → CSE → 死代码消除 → 常量折叠 → ...)
        bool changed;
        int max_iterations = 5; // 防止无限循环
        do {
            changed = false;

            /*
             * TODO: 如果需要判断 changed 以迭代优化, 可以在此处记录变化
             * 当前简单实现: 固定执行 2 轮迭代
             */

            for_list(IR_block_ptr, j, func->blocks)
            {
                IR_block *blk = j->val;
                if (blk->dead) continue;

                //// 1. 局部常量折叠
                local_constant_folding(blk);

                //// 2. 局部公共子表达式消除
                local_common_subexpression_elimination(blk);

                //// 3. 局部无用代码消除
                local_dead_code_elimination(blk);
            }

            //// 清理标记为 dead 的块
            remove_dead_block(func);
        } while (changed && --max_iterations > 0);

        //// 循环不变式外提
        LoopInvariantCodeMotion_optimize(func);
    }
}
