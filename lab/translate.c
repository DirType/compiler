#include "translate.h"
#include "ir.h"
#include "symbol.h"
#include "tree.h"
#include "type.h"
#include "util.h"
#include <assert.h>
#include <string.h>

#define MAX_ARGS 64
#define MAX_FUNC_PARAMS 16

static const char *func_params[MAX_FUNC_PARAMS];
static int func_param_count = 0;

static bool is_func_param(const char *name)
{
    for (int i = 0; i < func_param_count; i++)
        if (strcmp(func_params[i], name) == 0)
            return true;
    return false;
}

static void translate_ExtDefList(TreeNode *node);
static void translate_ExtDef(TreeNode *node);
static void translate_CompSt(TreeNode *node);
static void translate_DefList(TreeNode *node);
static void translate_Def(TreeNode *node);
static void translate_DecList(TreeNode *node, Type *spec);
static void translate_Dec(TreeNode *node, Type *spec);
static void translate_StmtList(TreeNode *node);
static void translate_Stmt(TreeNode *node);
static Operand *translate_Exp(TreeNode *node, Operand *place);
static void translate_Cond(TreeNode *node, Operand *label_true, Operand *label_false);
static int translate_Args(TreeNode *args, Operand **arg_list);

static Operand *translate_LValue(TreeNode *node);

static bool var_is_array(const char *name)
{
    Symbol *sym = name ? symbol_lookup(name) : NULL;
    return sym && sym->type && sym->type->kind == TYPE_ARRAY;
}

// 计算数组的步幅 For int a[2][3], a[i] has stride 12 (3*4), a[i][j] has stride 4
static int array_index_stride(TreeNode *node)
{
    if (!node_is(node, "Exp") || node->children_num != 4 || !node_is(node_child(node, 1), "LB")) {
        return 4;
    }

    // 计算所有的[数量，判断嵌套深度
    TreeNode *cur = node;
    int total_lb = 0;
    while (node_is(cur, "Exp") && cur->children_num == 4 && node_is(node_child(cur, 1), "LB")) {
        total_lb++;
        cur = node_child(cur, 0);
    }

    // cur should be Exp(ID)
    if (!node_is(cur, "Exp") || cur->children_num != 1) {
        return 4;
    }
    TreeNode *id = node_child(cur, 0);
    if (!node_is(id, "ID") || !id->value) {
        return 4;
    }

    Symbol *sym = symbol_lookup(id->value);
    if (!sym || !sym->type || sym->type->kind != TYPE_ARRAY) {
        return 4;
    }

    int dim_count = sym->type->u.array.dim_count;
    int stride = 4;
    for (int d = 0; d < dim_count - total_lb; d++) {
        stride *= sym->type->u.array.dims[d];
    }
    return stride;
}

static Operand *scale_index(TreeNode *idx_exp, int elem_size)
{
    Operand *idx = new_temp();
    translate_Exp(idx_exp, idx);
    Operand *scaled = new_temp();
    emit_binop(IR_MUL, scaled, idx, new_const(elem_size));
    return scaled;
}

void translate_Program(TreeNode *root)
{
    if (!node_is(root, "Program")) {
        return;
    }
    translate_ExtDefList(node_child(root, 0));
}

static void translate_ExtDefList(TreeNode *node)
{
    if (!node_is(node, "ExtDefList") || node->children_num == 0) {
        return;
    }

    translate_ExtDef(node_child(node, 0));
    if (node->children_num == 2) {
        translate_ExtDefList(node_child(node, 1));
    }
}

static void translate_ExtDef(TreeNode *node)
{
    if (!node_is(node, "ExtDef"))
        return;

    TreeNode *second = node_child(node, 1);

    if (node_is(second, "FunDec")) {
        TreeNode *id_node = node_child(second, 0);
        const char *func_name = id_node->value;

        if (strcmp(func_name, "read") == 0 || strcmp(func_name, "write") == 0) {
            return;
        }

        emit_function(new_func(func_name));

        Symbol *func_sym = symbol_lookup(func_name);
        func_param_count = 0;
        if (func_sym && func_sym->type && func_sym->type->kind == TYPE_FUNCTION) {
            for (const Field *p = func_sym->type->u.fn.params; p; p = p->next) {
                if (func_param_count < MAX_FUNC_PARAMS)
                    func_params[func_param_count++] = p->name;
                emit_param(new_var(p->name));
            }
        }

        TreeNode *compst = node_child(node, 2);
        if (node_is(compst, "CompSt")) {
            translate_CompSt(compst);
        }
        func_param_count = 0;

        return;
    }

    // case: Specifier ExtDecList SEMI
    // case: Specifier SEMI  (do nothing)
}

static void translate_CompSt(TreeNode *node)
{
    if (!node_is(node, "CompSt"))
        return;

    // CompSt → LC DefList StmtList RC
    if (node->children_num == 4) {
        translate_DefList(node_child(node, 1));
        translate_StmtList(node_child(node, 2));
    } else if (node->children_num == 3) {
        TreeNode *second = node_child(node, 1);
        if (node_is(second, "DefList")) {
            translate_DefList(second);
        } else if (node_is(second, "StmtList")) {
            translate_StmtList(second);
        }
    }
}

static void translate_DefList(TreeNode *node)
{
    if (!node_is(node, "DefList") || node->children_num == 0) {
        return;
    }
    translate_Def(node_child(node, 0));
    if (node->children_num == 2) {
        translate_DefList(node_child(node, 1));
    }
}

static void translate_Def(TreeNode *node)
{
    if (!node_is(node, "Def")) {
        return;
    }

    TreeNode *specifier = node_child(node, 0);
    TreeNode *second = node_child(node, 1);

    if (node_is(specifier, "Specifier") && node_is(second, "DecList")) {
        Type *spec = type_from_specifier(specifier);
        if (spec) {
            translate_DecList(second, spec);
            type_free(spec);
        }
    }
    // case Specifier SEMI
}

static void translate_DecList(TreeNode *node, Type *spec)
{
    if (!node_is(node, "DecList")) {
        return;
    }
    translate_Dec(node_child(node, 0), spec);
    if (node->children_num == 3) {
        translate_DecList(node_child(node, 2), spec);
    }
}

static void translate_Dec(TreeNode *node, Type *spec)
{
    if (!node_is(node, "Dec")) {
        return;
    }

    TreeNode *vardec = node_child(node, 0);
    TreeNode *id_node = tree_get_vardec_id(vardec);
    const char *var_name = id_node ? id_node->value : NULL;

    if (var_name && var_is_array(var_name)) {
        Symbol *sym = symbol_lookup(var_name);
        int size = type_size(sym->type);
        if (size > 0) {
            emit_dec(new_var(var_name), size);
        }
    }

    // VarDec ASSIGNOP Exp
    if (node->children_num == 3) {
        Operand *rhs = new_temp();
        translate_Exp(node_child(node, 2), rhs);
        if (var_name) {
            emit_assign(new_var(var_name), rhs);
        }
    }
}

static void translate_StmtList(TreeNode *node)
{
    if (!node_is(node, "StmtList") || node->children_num == 0) {
        return;
    }
    translate_Stmt(node_child(node, 0));
    if (node->children_num == 2) {
        translate_StmtList(node_child(node, 1));
    }
}

static void translate_Stmt(TreeNode *node)
{
    if (!node_is(node, "Stmt"))
        return;

    TreeNode *first = node_child(node, 0);

    // Stmt → Exp SEMI
    if (node_is(first, "Exp")) {
        Operand *tmp = new_temp();
        translate_Exp(first, tmp);
        return;
    }

    // Stmt → CompSt
    if (node_is(first, "CompSt")) {
        translate_CompSt(first);
        return;
    }

    // Stmt → RETURN Exp SEMI
    if (node_is(first, "RETURN")) {
        Operand *ret = new_temp();
        translate_Exp(node_child(node, 1), ret);
        emit_return(ret);
        return;
    }

    // Stmt → IF LP Exp RP Stmt
    if (node_is(first, "IF") && node->children_num == 5) {
        Operand *label1 = new_label();
        Operand *label2 = new_label();
        translate_Cond(node_child(node, 2), label1, label2);
        emit_label(label1);
        translate_Stmt(node_child(node, 4));
        emit_label(label2);
        return;
    }

    // Stmt → IF LP Exp RP Stmt ELSE Stmt
    if (node_is(first, "IF") && node->children_num == 7) {
        Operand *label1 = new_label();
        Operand *label2 = new_label();
        Operand *label3 = new_label();
        translate_Cond(node_child(node, 2), label1, label2);
        emit_label(label1);
        translate_Stmt(node_child(node, 4));
        emit_goto(label3);
        emit_label(label2);
        translate_Stmt(node_child(node, 6));
        emit_label(label3);
        return;
    }

    // Stmt → WHILE LP Exp RP Stmt
    if (node_is(first, "WHILE")) {
        Operand *label1 = new_label();
        Operand *label2 = new_label();
        Operand *label3 = new_label();
        emit_label(label1);
        translate_Cond(node_child(node, 2), label2, label3);
        emit_label(label2);
        translate_Stmt(node_child(node, 4));
        emit_goto(label1);
        emit_label(label3);
        return;
    }
}

static IRKind op_token_to_irkind(TreeNode *op)
{
    if (node_is(op, "PLUS")) {
        return IR_ADD;
    } else if (node_is(op, "MINUS")) {
        return IR_SUB;
    } else if (node_is(op, "STAR")) {
        return IR_MUL;
    } else if (node_is(op, "DIV")) {
        return IR_DIV;
    }
    // should never reach
    log(ERROR, "invalid op kind");
    return IR_ADD;
}

Operand *translate_Exp(TreeNode *node, Operand *place)
{
    if (!node_is(node, "Exp") || !place)
        return place;

    int n = node->children_num;

    if (n == 1) {
        TreeNode *first = node_child(node, 0);
        // INT
        if (node_is(first, "INT") && first->value) {
            emit_assign(place, new_const(atoi(first->value)));
            return place;
        }
        // ID
        if (node_is(first, "ID") && first->value) {
            emit_assign(place, new_var(first->value));
            return place;
        }
        // FLOAT
        if (node_is(first, "FLOAT")) {
            // should never reach
            log(ERROR, "float type");
            emit_assign(place, new_const(0));
            return place;
        }
        return place;
    }

    if (n == 2) {
        TreeNode *op = node_child(node, 0);
        // MINUS Exp
        if (node_is(op, "MINUS")) {
            Operand *t1 = new_temp();
            translate_Exp(node_child(node, 1), t1);
            emit_binop(IR_SUB, place, new_const(0), t1);
            return place;
        }
        // NOT Exp
        if (node_is(op, "NOT")) {
            Operand *label1 = new_label();
            Operand *label2 = new_label();
            emit_assign(place, new_const(0));
            translate_Cond(node_child(node, 1), label1, label2);
            emit_label(label1);
            emit_assign(place, new_const(1));
            emit_label(label2);
            return place;
        }
        return place;
    }

    if (n == 3) {
        TreeNode *first = node_child(node, 0);
        TreeNode *second = node_child(node, 1);
        TreeNode *third = node_child(node, 2);

        // LP Exp RP
        if (node_is(first, "LP")) {
            return translate_Exp(second, place);
        }

        // ID LP RP
        if (node_is(first, "ID") && node_is(second, "LP")) {
            const char *func_name = first->value;
            if (strcmp(func_name, "read") == 0) {
                emit_read(place);
            } else {
                emit_call(place, new_func(func_name));
            }
            return place;
        }

        // Exp DOT ID 默认不存在结构体
        if (node_is(second, "DOT")) {
            Operand *t = new_temp();
            translate_Exp(first, t);
            emit_assign(place, t);
            return place;
        }

        // Exp op Exp
        TreeNode *op = second;
        /* Exp1 ASSIGNOP Exp2 */
        if (node_is(op, "ASSIGNOP")) {
            /* Array-to-array assignment: copy element by element */
            if (first->children_num == 1 && third->children_num == 1) {
                TreeNode *lid = node_child(first, 0);
                TreeNode *rid = node_child(third, 0);
                if (node_is(lid, "ID") && node_is(rid, "ID") && lid->value && rid->value) {
                    Symbol *ls = symbol_lookup(lid->value);
                    Symbol *rs = symbol_lookup(rid->value);
                    if (ls && rs && ls->type && ls->type->kind == TYPE_ARRAY && rs->type && rs->type->kind == TYPE_ARRAY) {
                        int lsz = type_size(ls->type) / 4;
                        int rsz = type_size(rs->type) / 4;
                        int n = lsz < rsz ? lsz : rsz;

                        Operand *lbase = new_temp();
                        emit_addr(lbase, new_var(lid->value));
                        Operand *rbase = new_temp();
                        emit_addr(rbase, new_var(rid->value));

                        for (int k = 0; k < n; k++) {
                            Operand *val = new_temp();
                            Operand *rptr = new_temp();
                            emit_binop(IR_ADD, rptr, rbase, new_const(k * 4));
                            emit_load(val, rptr);
                            Operand *lptr = new_temp();
                            emit_binop(IR_ADD, lptr, lbase, new_const(k * 4));
                            emit_store(lptr, val);
                        }
                        emit_assign(place, new_var(lid->value));
                        return place;
                    }
                }
            }

            /* Scalar assignment */
            Operand *t1 = new_temp();
            translate_Exp(third, t1);
            Operand *addr = translate_LValue(first);
            if (addr) {
                emit_store(addr, t1);
            }
            emit_assign(place, t1);
            return place;
        }

        // Exp1 PLUS Exp2 || Exp1 MINUS Exp2 || Exp1 STAR Exp2 || Exp1 DIV Exp2
        if (node_is(op, "PLUS") || node_is(op, "MINUS") || node_is(op, "STAR") || node_is(op, "DIV")) {
            Operand *t1 = new_temp();
            Operand *t2 = new_temp();
            translate_Exp(first, t1);
            translate_Exp(third, t2);
            emit_binop(op_token_to_irkind(op), place, t1, t2);
            return place;
        }

        // Exp1 RELOP Exp2 || Exp1 AND Exp2 || Exp1 OR Exp2
        if (node_is(op, "RELOP") || node_is(op, "AND") || node_is(op, "OR")) {
            Operand *label1 = new_label();
            Operand *label2 = new_label();
            emit_assign(place, new_const(0));
            translate_Cond(node, label1, label2);
            emit_label(label1);
            emit_assign(place, new_const(1));
            emit_label(label2);
            return place;
        }

        return place;
    }

    if (n == 4) {
        TreeNode *first = node_child(node, 0);
        TreeNode *second = node_child(node, 1);

        /* Exp LB Exp RB  (array access) */
        if (node_is(second, "LB")) {
            Operand *addr = translate_LValue(node);
            Operand *val = new_temp();
            emit_load(val, addr);
            emit_assign(place, val);
            return place;
        }

        // ID LP Args RP
        if (node_is(first, "ID") && node_is(second, "LP")) {
            char *func_name = first->value;
            Operand *arg_list[MAX_ARGS];
            int argc = translate_Args(node_child(node, 2), arg_list);

            if (strcmp(func_name, "write") == 0) {
                if (argc >= 1) {
                    emit_write(arg_list[0]);
                }
                emit_assign(place, new_const(0));
            } else if (strcmp(first->value, "read") == 0) {
                emit_read(place);
            } else {
                for (int i = argc - 1; i >= 0; i--) {
                    emit_arg(arg_list[i]);
                }
                emit_call(place, new_func(func_name));
            }
            return place;
        }

        return place;
    }

    return place;
}

static Operand *translate_LValue(TreeNode *node)
{
    if (!node_is(node, "Exp"))
        return NULL;

    int n = node->children_num;
    // Exp → ID
    if (n == 1) {
        TreeNode *leaf = node_child(node, 0);
        if (node_is(leaf, "ID") && leaf->value) {
            Operand *addr = new_temp();
            Symbol *sym = symbol_lookup(leaf->value);
            if (sym && sym->type && sym->type->kind == TYPE_ARRAY && is_func_param(leaf->value)) {
                emit_assign(addr, new_var(leaf->value));
            } else {
                emit_addr(addr, new_var(leaf->value));
            }
            return addr;
        }
        return NULL;
    }

    // Exp LB Exp RB
    if (n == 4 && node_is(node_child(node, 1), "LB")) {
        Operand *base_addr = translate_LValue(node_child(node, 0));
        int esize = array_index_stride(node);
        Operand *scaled = scale_index(node_child(node, 2), esize);
        Operand *addr = new_temp();
        emit_binop(IR_ADD, addr, base_addr, scaled);
        return addr;
    }

    // Exp DOT ID should never reach
    if (n == 3 && node_is(node_child(node, 1), "DOT")) {
        return translate_LValue(node_child(node, 0));
    }

    return NULL;
}

static const char *get_relop(TreeNode *relop_node)
{
    if (relop_node && relop_node->value) {
        return relop_node->value;
    }
    // should never reach
    return "=="; /* fallback */
}

void translate_Cond(TreeNode *node, Operand *label_true, Operand *label_false)
{
    if (!node_is(node, "Exp")) {
        return;
    }

    int n = node->children_num;

    if (n == 3) {
        TreeNode *op = node_child(node, 1);
        // Exp RELOP Exp
        if (node_is(op, "RELOP")) {
            Operand *t1 = new_temp();
            Operand *t2 = new_temp();
            translate_Exp(node_child(node, 0), t1);
            translate_Exp(node_child(node, 2), t2);
            const char *relop = get_relop(op);
            emit_if(t1, relop, t2, label_true);
            emit_goto(label_false);
            return;
        }
    }

    // NOT Exp
    if (n == 2 && node_is(node_child(node, 0), "NOT")) {
        translate_Cond(node_child(node, 1), label_false, label_true);
        return;
    }

    // Exp AND Exp
    if (n == 3 && node_is(node_child(node, 1), "AND")) {
        Operand *label1 = new_label();
        translate_Cond(node_child(node, 0), label1, label_false);
        emit_label(label1);
        translate_Cond(node_child(node, 2), label_true, label_false);
        return;
    }

    // Exp OR Exp
    if (n == 3 && node_is(node_child(node, 1), "OR")) {
        Operand *label1 = new_label();
        translate_Cond(node_child(node, 0), label_true, label1);
        emit_label(label1);
        translate_Cond(node_child(node, 2), label_true, label_false);
        return;
    }

    // other cases compare with != 0
    Operand *t1 = new_temp();
    translate_Exp(node, t1);
    emit_if(t1, "!=", new_const(0), label_true);
    emit_goto(label_false);
}

static int translate_Args(TreeNode *args, Operand **arg_list)
{
    if (!node_is(args, "Args")) {
        return 0;
    }

    int count = 0;
    TreeNode *cur = args;
    while (node_is(cur, "Args")) {
        TreeNode *exp = node_child(cur, 0);
        if (count < MAX_ARGS) {
            Operand *t1 = new_temp();
            bool flag = false;

            // var or array
            if (exp->children_num == 1 && node_is(node_child(exp, 0), "ID")) {
                const char *var_name = node_child(exp, 0)->value;
                Symbol *sym = symbol_lookup(var_name);
                if (sym && sym->type && sym->type->kind == TYPE_ARRAY) {
                    // array 已经是形参
                    if (is_func_param(var_name)) {
                        emit_assign(t1, new_var(var_name));
                    } else {
                        emit_addr(t1, new_var(var_name));
                    }
                    flag = true;
                }
            }

            // 子数组
            if (!flag && exp->children_num == 4 && node_is(node_child(exp, 1), "LB")) {
                TreeNode *walk = exp;
                int lb_depth = 0;
                while (node_is(walk, "Exp") && walk->children_num == 4 && node_is(node_child(walk, 1), "LB")) {
                    lb_depth++;
                    walk = node_child(walk, 0);
                }
                if (node_is(walk, "Exp") && walk->children_num == 1) {
                    TreeNode *id = node_child(walk, 0);
                    if (node_is(id, "ID") && id->value) {
                        Symbol *sym = symbol_lookup(id->value);
                        if (sym && sym->type && sym->type->kind == TYPE_ARRAY && sym->type->u.array.dim_count > lb_depth) {
                            t1 = translate_LValue(exp);
                            flag = true;
                        }
                    }
                }
            }

            if (!flag) {
                translate_Exp(exp, t1);
            }

            arg_list[count] = t1;
            count++;
        }
        if (cur->children_num == 3) {
            cur = node_child(cur, 2);
        } else {
            break;
        }
    }
    return count;
}
