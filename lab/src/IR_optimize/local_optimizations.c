//
// 局部优化实现: 在单个基本块内部完成的中间代码优化
//

#include <local_optimizations.h>
#include <container/treap.h>

//// ============================ 局部常量折叠 ============================

void local_constant_folding(IR_block *blk) {
    /*
     * TODO: 实现局部常量折叠
     *
     * 算法思路:
     *   维护一个 Map<IR_var, int> const_map, 记录变量到常量值的映射
     *   前向遍历基本块中的每条语句 stmt:
     *
     *   1. 对于所有 use (通过 VCALL(*stmt, get_use_vec) 获取):
     *      若 use_var 在 const_map 中存在, 则将 use 替换为常量 (is_const = true, const_val = 对应值)
     *
     *   2. 对于语句的 def (通过 VCALL(*stmt, get_def) 获取):
     *      a) 若 stmt 是 IR_ASSIGN_STMT 且 rs 是常量:
     *           记录 const_map[def] = rs.const_val
     *      b) 若 stmt 是 IR_OP_STMT 且 rs1, rs2 均为常量:
     *           计算出结果 res, 将 stmt 替换为 IR_assign_stmt (rd := res)
     *           记录 const_map[def] = res
     *      c) 若 stmt 是 IR_OP_STMT 且 rs1 或 rs2 之一为 0 (针对加减) 或 1 (针对乘除):
     *           可进行代数化简 (如 x+0 → x, x*1 → x, x*0 → 0 等)
     *      d) 其他情况 (def 被重新定义且无法折叠):
     *           从 const_map 中删除 def (如果有的话)
     *
     * 提示:
     *   - 使用 DEF_MAP(IR_var, int) 定义常量映射表; 用 IR_var_CMP 或默认比较
     *
     *   - 获取 use 向量:
     *       IR_use use = VCALL(*stmt, get_use_vec);
     *       for(int j = 0; j < use.use_cnt; j++)
     *           if(!use.use_vec[j].is_const) { ... }
     *
     *   - 获取 def:
     *       IR_var def = VCALL(*stmt, get_def);
     *
     *   - 替换语句 (用 assign 替换 op):
     *       获取 stmt 在链表中的位置, 用 NEW(IR_assign_stmt, rd, (IR_val){.is_const = true, .const_val = res})
     *       替换之, 并 RDELETE 旧语句
     *
     *   - 替换 use 为常量:
     *       use.use_vec[j] = (IR_val){.is_const = true, .const_val = const_val};
     */
    TODO();
}

//// ============================ 局部公共子表达式消除 ============================

void local_common_subexpression_elimination(IR_block *blk) {
    /*
     * TODO: 实现局部公共子表达式消除
     *
     * 算法思路:
     *   维护一个 Map<Expr, IR_var> expr_map, 记录表达式到其计算结果变量的映射
     *   前向遍历基本块中的每条语句 stmt:
     *
     *   1. 对于 IR_OP_STMT:
     *      a) 构造表达式 expr = {.op = op, .rs1 = rs1, .rs2 = rs2}
     *         对于可交换的运算符 (ADD, MUL), 可以规范化操作数顺序
     *      b) 若 expr 在 expr_map 中存在:
     *           用 IR_assign_stmt(rd, expr_map[expr]) 替换当前语句
     *           (即 rd := 之前计算过该表达式的变量)
     *      c) 若 expr 不在 expr_map 中:
     *           将 expr → rd 加入 expr_map
     *
     *   2. 对于任何语句的 def:
     *      从 expr_map 中移除所有包含 def 的表达式
     *
     * 提示:
     *   - 需要定义 Expr 结构体 (op, rs1, rs2) 和比较函数 Expr_CMP
     *     可参考原 available_expressions_analysis.c 中的定义
     *
     *   - 使用 DEF_MAP_CMP(Expr, IR_var, Expr_CMP) 定义表达式映射表
     *
     *   - 替换语句的方法同常量折叠
     *
     *   - 移除包含 def 的表达式:
     *       遍历 expr_map, 检查每个表达式的 rs1, rs2 是否包含 def
     *       若包含则从 expr_map 中删除
     */
    TODO();
}

//// ============================ 局部无用代码消除 ============================

void local_dead_code_elimination(IR_block *blk) {
    /*
     * TODO: 实现局部无用代码消除
     *
     * 算法思路:
     *   反向遍历基本块中的每条语句 stmt:
     *   维护一个 Set<IR_var> live_set, 记录当前"活跃"的变量 (即后续会被使用的变量)
     *
     *   对于每条语句:
     *   1. 获取 def 和 use:
     *        IR_var def = VCALL(*stmt, get_def);
     *        IR_use use = VCALL(*stmt, get_use_vec);
     *
     *   2. 判断是否可以消除:
     *      仅对 IR_OP_STMT 和 IR_ASSIGN_STMT 判断:
     *        若 def != IR_VAR_NONE 且 def 不在 live_set 中 → stmt->dead = true
     *      其他语句 (store/call/if/goto/return/read/write) 有副作用, 不可消除
     *
     *   3. 更新 live_set:
     *      a) 先从 live_set 中删除 def (因为反向遍历, def 是"之前"定义的)
     *      b) 再遍历 use, 将所有非常量 use_var 加入 live_set
     *
     *   4. 遍历完成后, 调用 remove_dead_stmt(blk) 删除标记为 dead 的语句
     *
     * 提示:
     *   - 使用 rfor_list(IR_stmt_ptr, i, blk->stmts) 进行反向遍历
     *     该宏展开为: for(ListNode_IR_stmt_ptr *i = blk->stmts.tail; i; i = i->pre)
     *     需检查框架是否提供了该宏, 若没有则需要手动反向遍历
     *
     *   - 使用 DEF_SET(IR_var) 定义活跃变量集合
     *
     *   - remove_dead_stmt 已定义在 IR_optimize.c 中, 可直接调用
     */
    TODO();
}
