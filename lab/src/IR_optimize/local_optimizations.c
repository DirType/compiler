#include "../../include/IR.h"
#include "../../include/container/list.h"
#include "../../include/object.h"
#include "../../include/container/treap.h"
#include "include/dataflow_analysis.h"
#include "include/local_optimizations.h"

DEF_MAP(IR_var, int)
DEF_MAP(IR_var, IR_stmt_ptr)
DEF_MAP(IR_var, unsigned)

bool local_constant_folding(IR_block *blk)
{
    Map_IR_var_int const_map;
    Map_IR_var_int_init(&const_map);
    bool changed = false;

    for_list(IR_stmt_ptr, it, blk->stmts)
    {
        IR_stmt_ptr stmt = it->val;

        IR_use use = VCALL(*stmt, get_use_vec);
        for (int j = 0; j < use.use_cnt; j++) {
            if (!use.use_vec[j].is_const) {
                IR_var use_var = use.use_vec[j].var;
                if (VCALL(const_map, exist, use_var)) {
                    int cv = VCALL(const_map, get, use_var);
                    use.use_vec[j] = (IR_val){
                        .is_const = true,
                        .const_val = cv};
                    changed = true;
                }
            }
        }

        if (stmt->stmt_type == IR_OP_STMT) {
            IR_op_stmt *op = (IR_op_stmt *)stmt;
            IR_OP_TYPE optype = op->op;
            IR_var def = op->rd;

            bool v1_known, v2_known;
            int v1 = 0, v2 = 0;

            if (op->rs1.is_const) {
                v1_known = true;
                v1 = op->rs1.const_val;
            } else if (VCALL(const_map, exist, op->rs1.var)) {
                v1_known = true;
                v1 = VCALL(const_map, get, op->rs1.var);
            } else {
                v1_known = false;
            }

            if (op->rs2.is_const) {
                v2_known = true;
                v2 = op->rs2.const_val;
            } else if (VCALL(const_map, exist, op->rs2.var)) {
                v2_known = true;
                v2 = VCALL(const_map, get, op->rs2.var);
            } else {
                v2_known = false;
            }

            bool replaced = false;

            switch (optype) {
            case IR_OP_ADD:
                if (v1_known && v1 == 0) { // 0 + x  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs2);
                    replaced = true;
                } else if (v2_known && v2 == 0) { // x + 0  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs1);
                    replaced = true;
                }
                break;

            case IR_OP_SUB:
                if (v2_known && v2 == 0) { // x - 0  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs1);
                    replaced = true;
                }
                break;

            case IR_OP_MUL:
                if (v1_known && v1 == 1) { // 1 * x  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs2);
                    replaced = true;
                } else if (v2_known && v2 == 1) { // x * 1  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs1);
                    replaced = true;
                } else if ((v1_known && v1 == 0) || (v2_known && v2 == 0)) {
                    // 0 * x / x * 0  →  0
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, (IR_val){.is_const = true, .const_val = 0});
                    replaced = true;
                }
                break;

            case IR_OP_DIV:
                if (v2_known && v2 == 1) { // x / 1  →  x
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, op->rs1);
                    replaced = true;
                }
                break;
            }

            if (replaced) {
                RDELETE(IR_stmt, stmt);

                IR_assign_stmt *new_a = (IR_assign_stmt *)it->val;
                if (new_a->rs.is_const) {
                    VCALL(const_map, set, def, new_a->rs.const_val);
                } else if (VCALL(const_map, exist, new_a->rs.var)) {
                    // rs 本身是变量但在 const_map 中 → 进一步替换为常量
                    int cv = VCALL(const_map, get, new_a->rs.var);
                    new_a->rs = (IR_val){.is_const = true, .const_val = cv};
                    VCALL(const_map, set, def, cv);
                } else {
                    VCALL(const_map, delete, def);
                }
                changed = true;
                continue;
            }

            if (v1_known && v2_known) {
                int result = 0;
                bool valid = true;
                switch (optype) {
                case IR_OP_ADD:
                    result = v1 + v2;
                    break;
                case IR_OP_SUB:
                    result = v1 - v2;
                    break;
                case IR_OP_MUL:
                    result = v1 * v2;
                    break;
                case IR_OP_DIV:
                    if (v2 == 0) {
                        valid = false;
                    } else {
                        result = v1 / v2;
                    }
                    break;
                }
                if (valid) {
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, def, (IR_val){.is_const = true, .const_val = result});
                    RDELETE(IR_stmt, stmt);
                    VCALL(const_map, set, def, result); // 记录新常量
                    changed = true;
                    continue;
                }
            }
            VCALL(const_map, delete, def);
        } else if (stmt->stmt_type == IR_ASSIGN_STMT) {
            IR_assign_stmt *a = (IR_assign_stmt *)stmt;
            IR_var def = a->rd;

            if (a->rs.is_const) {
                // x := #5  →  记录
                VCALL(const_map, set, def, a->rs.const_val);
            } else if (VCALL(const_map, exist, a->rs.var)) {
                // x := y, 且 y 已知常量  →  替换 rs 为常量, 同时记录 x
                int cv = VCALL(const_map, get, a->rs.var);
                a->rs = (IR_val){.is_const = true, .const_val = cv};
                VCALL(const_map, set, def, cv);
            } else {
                VCALL(const_map, delete, def);
            }
        } else {
            IR_var def = VCALL(*stmt, get_def);
            if (def != IR_VAR_NONE) {
                VCALL(const_map, delete, def);
            }
        }
    }

    Map_IR_var_int_teardown(&const_map);
    return changed;
}

typedef struct {
    IR_OP_TYPE op;
    IR_val rs1, rs2;
} Expr;

static int IR_val_CMP(IR_val a, IR_val b)
{
    if (a.is_const != b.is_const)
        return a.is_const < b.is_const;
    if (a.is_const)
        return a.const_val == b.const_val ? -1 : a.const_val < b.const_val;
    else
        return a.var == b.var ? -1 : a.var < b.var;
}

static int Expr_CMP(Expr a, Expr b)
{
    if (a.op != b.op)
        return a.op < b.op;
    int c = IR_val_CMP(a.rs1, b.rs1);
    if (c != -1)
        return c; // -1 表示相等
    return IR_val_CMP(a.rs2, b.rs2);
}

static Expr normalize(IR_OP_TYPE op, IR_val rs1, IR_val rs2)
{
    Expr e = {.op = op, .rs1 = rs1, .rs2 = rs2};
    if (op == IR_OP_ADD || op == IR_OP_MUL) {
        // 常量放 rs1; 都不是常量时, 较小 var 放 rs1
        if (!rs1.is_const && (rs2.is_const || rs2.var < rs1.var)) {
            e.rs1 = rs2;
            e.rs2 = rs1;
        }
    }
    return e;
}

DEF_MAP_CMP(Expr, IR_var, Expr_CMP) // 表达式 → 持有变量
DEF_VECTOR(Expr)                    // 用于收集待删除的表达式

bool local_common_subexpression_elimination(IR_block *blk)
{
    Map_Expr_IR_var expr_map;
    Map_Expr_IR_var_init(&expr_map);
    bool changed = false;
    for_list(IR_stmt_ptr, it, blk->stmts)
    {
        IR_stmt_ptr stmt = it->val;
        if (stmt->stmt_type == IR_OP_STMT) {
            IR_op_stmt *op = (IR_op_stmt *)stmt;
            Expr expr = normalize(op->op, op->rs1, op->rs2);

            if (VCALL(expr_map, exist, expr)) {
                IR_var avail = VCALL(expr_map, get, expr);
                if (avail != op->rd) { // 不自赋值
                    it->val = (IR_stmt *)NEW(IR_assign_stmt, op->rd, (IR_val){.is_const = false, .var = avail});
                    RDELETE(IR_stmt, stmt);
                    changed = true;
                }
            }
        }

        IR_var def = VCALL(*it->val, get_def);
        if (def != IR_VAR_NONE) {
            Vec_Expr to_kill;
            Vec_Expr_init(&to_kill);
            for_map(Expr, IR_var, j_it, expr_map)
            {
                const Expr *e = &j_it->key;
                if ((!e->rs1.is_const && e->rs1.var == def) || (!e->rs2.is_const && e->rs2.var == def) || j_it->val == def) {
                    VCALL(to_kill, push_back, *e);
                }
            }
            for_vec(Expr, e, to_kill)
            {
                VCALL(expr_map, delete, *e);
            }
            Vec_Expr_teardown(&to_kill);
        }

        if (it->val->stmt_type == IR_OP_STMT) {
            IR_op_stmt *op = (IR_op_stmt *)it->val;
            Expr expr = normalize(op->op, op->rs1, op->rs2);
            if (!VCALL(expr_map, exist, expr)) {
                VCALL(expr_map, insert, expr, op->rd);
            }
        }
    }
    Map_Expr_IR_var_teardown(&expr_map);
    return changed;
}

//// ============================ 局部复制传播 ============================

bool local_copy_propagation(IR_block *blk)
{
    Map_IR_var_IR_stmt_ptr last_def;
    Map_IR_var_IR_stmt_ptr_init(&last_def);
    Map_IR_var_unsigned def_gen;
    Map_IR_var_unsigned_init(&def_gen);
    unsigned gen = 0;
    bool changed = false;

    for_list(IR_stmt_ptr, it, blk->stmts) {
        IR_stmt_ptr stmt = it->val;
        if (stmt->dead) continue;

        // 只处理 v := t (ASSIGN←ASSIGN 链)
        if (stmt->stmt_type == IR_ASSIGN_STMT) {
            IR_assign_stmt *a = (IR_assign_stmt *)stmt;
            if (!a->rs.is_const) {
                IR_var src = a->rs.var;
                if (VCALL(last_def, exist, src)) {
                    IR_stmt *def_stmt = VCALL(last_def, get, src);
                    unsigned saved_gen = VCALL(def_gen, get, src);
                    if (!def_stmt->dead && gen == saved_gen) {
                        if (def_stmt->stmt_type == IR_ASSIGN_STMT) {
                            IR_assign_stmt *def_a = (IR_assign_stmt *)def_stmt;
                            it->val = (IR_stmt *)NEW(IR_assign_stmt,
                                a->rd, def_a->rs);
                            RDELETE(IR_stmt, stmt);
                            changed = true;
                        } else if (def_stmt->stmt_type == IR_OP_STMT) {
                            IR_op_stmt *def_op = (IR_op_stmt *)def_stmt;
                            it->val = (IR_stmt *)NEW(IR_op_stmt, def_op->op,
                                a->rd, def_op->rs1, def_op->rs2);
                            RDELETE(IR_stmt, stmt);
                            changed = true;
                        }
                    }
                }
            }
        }

        // 更新 last_def 和 generation
        IR_var def = VCALL(*it->val, get_def);
        if (def != IR_VAR_NONE) {
            gen++;
            VCALL(last_def, set, def, it->val);
            VCALL(def_gen, set, def, gen);
        }
    }

    Map_IR_var_IR_stmt_ptr_teardown(&last_def);
    Map_IR_var_unsigned_teardown(&def_gen);
    return changed;
}

bool local_dead_code_elimination(IR_block *blk, IR_function *func)
{
    Set_IR_var live_set;
    Set_IR_var_init(&live_set);

    // 统计真实基本块数量 (不含 entry/exit 哨兵块)
    int real_blocks = 0;
    for_list(IR_block_ptr, b, func->blocks) if (b->val != func->entry && b->val != func->exit)
        real_blocks++;

    // 多块时需要 seen_defs 防止误杀跨块活跃变量; 单块时无跨块问题
    bool multi_block = (real_blocks > 1);
    Set_IR_var seen_defs;
    Set_IR_var_init(&seen_defs);

    // 预扫描整个函数: 收集所有被使用过的变量
    // 如果一个变量在整个函数中从未被使用，则在任何块中都可安全杀除
    Set_IR_var ever_used;
    Set_IR_var_init(&ever_used);
    for_list(IR_block_ptr, b, func->blocks) {
        if (b->val == func->entry || b->val == func->exit) continue;
        for_list(IR_stmt_ptr, s, b->val->stmts) {
            IR_use u = VCALL(*s->val, get_use_vec);
            for (unsigned k = 0; k < u.use_cnt; k++)
                if (!u.use_vec[k].is_const)
                    VCALL(ever_used, insert, u.use_vec[k].var);
        }
    }

    bool changed = false;

    rfor_list(IR_stmt_ptr, i, blk->stmts)
    {
        IR_stmt_ptr stmt = i->val;
        IR_var def = VCALL(*stmt, get_def);
        IR_use use = VCALL(*stmt, get_use_vec);

        if (stmt->stmt_type == IR_OP_STMT || stmt->stmt_type == IR_ASSIGN_STMT) {
            if (def != IR_VAR_NONE && !VCALL(live_set, exist, def)) {
                // 全函数都没人用的变量 → 绝对死代码, 直接杀
                // 多块时在 seen_defs 中才杀; 单块直接杀
                if (!VCALL(ever_used, exist, def) ||
                    !multi_block ||
                    VCALL(seen_defs, exist, def)) {
                    stmt->dead = true;
                    changed = true;
                    continue;
                }
            }
        }

        if (def != IR_VAR_NONE) {
            VCALL(live_set, delete, def);
            if (multi_block)
                VCALL(seen_defs, insert, def);
        }
        for (unsigned j = 0; j < use.use_cnt; j++) {
            if (!use.use_vec[j].is_const) {
                VCALL(live_set, insert, use.use_vec[j].var);
            }
        }
    }

    remove_dead_stmt(blk);
    Set_IR_var_teardown(&live_set);
    Set_IR_var_teardown(&ever_used);
    if (multi_block)
        Set_IR_var_teardown(&seen_defs);
    return changed;
}
