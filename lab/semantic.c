#include "semantic.h"
#include "sem_error.h"
#include "symbol.h"
#include "tree.h"
#include "type.h"
#include "util.h"
#include <stdbool.h>
#include <string.h>

typedef enum {
    SPEC_INT,
    SPEC_FLOAT,
    SPEC_STRUCT,
    SPEC_INVALID
} SpecKind;

// Specifier type
typedef struct {
    SpecKind kind;
    Type *type;
    const char *struct_name;
} SpecType;

typedef enum {
    DEF_CTX_GLOBAL,
    DEF_CTX_STRUCT
} DefContext;

static void report_error(int type, int line, const char *msg)
{
    sem_error_report(type, line > 0 ? line : 1, msg);
}

static void free_spec_type(SpecType *spec);
static bool visit_program(TreeNode *node);
static bool visit_extdeflist(TreeNode *node);
static bool visit_extdef(TreeNode *node);
static SpecType parse_specifier(TreeNode *specifier);
static bool collect_extdeclist(TreeNode *extdeclist, SpecType spec, int line);
static bool insert_variable_from_vardec(TreeNode *vardec, Type *base_type, int line);
static bool insert_function_from_fundec(TreeNode *fundec, Type *ret_type, int line, int defined);
static bool collect_varlist(TreeNode *varlist, int line, Field **params_head, bool insert_symbol);
static bool collect_paramdec(TreeNode *paramdec, int line, Field **out_field, bool insert_symbol);
static bool visit_compst(TreeNode *node, Type *expected_ret_type);
static bool visit_deflist(TreeNode *node, DefContext ctx, Field **out_fields);
static bool visit_def(TreeNode *node, DefContext ctx, Field **out_fields);
static bool collect_declist(TreeNode *declist, SpecType spec, int line, DefContext ctx, Field **out_fields);
static bool visit_dec(TreeNode *node, SpecType spec, int line, DefContext ctx, Field **out_fields);
static bool visit_stmtlist(TreeNode *node, Type *expected_ret_type);
static bool visit_stmt(TreeNode *node, Type *expected_ret_type);
static bool visit_exp(TreeNode *node, Type **return_type);
static bool visit_args(TreeNode *node, Field **actual_args);
static bool is_lvalue_exp(TreeNode *exp);
static void check_undefined_function(Symbol *sym, void *ctx);

static void free_spec_type(SpecType *spec)
{
    if (!spec) {
        return;
    }
    type_free(spec->type);
    spec->type = NULL;
}

// handle array
static Type *build_type_from_vardec(TreeNode *vardec, Type *base_type, TreeNode **out_id)
{
#define MAX_DIM 64
    int dims[MAX_DIM];
    int dim_count = 0;

    if (!node_is(vardec, "VarDec") || !base_type) {
        return NULL;
    }

    // for a[10][10] VarDec LB INT RB
    TreeNode *cur = vardec;
    while (node_is(cur, "VarDec") && cur->children_num == 4 && node_is(node_child(cur, 1), "LB")) {
        TreeNode *int_node = node_child(cur, 2);
        assert(dim_count < MAX_DIM);
        dims[dim_count++] = (node_is(int_node, "INT") && int_node->value) ? atoi(int_node->value) : 0;
        cur = node_child(cur, 0);
    }

    if (!node_is(cur, "VarDec") || cur->children_num != 1) {
        return NULL;
    }

    if (!node_is(node_child(cur, 0), "ID")) {
        return NULL;
    }

    // id_node
    if (out_id) {
        *out_id = node_child(cur, 0);
    }

    Type *type = type_clone(base_type);
    if (!type) {
        return NULL;
    }

    if (dim_count > 0) {
        Type *array_type = type_new_array(type, dim_count, dims);
        if (!array_type) {
            return NULL;
        }
        type = array_type;
    }

    return type;
}

static bool visit_program(TreeNode *node)
{
    if (!node_is(node, "Program")) {
        return false;
    }
    return visit_extdeflist(node_child(node, 0));
}

static bool visit_extdeflist(TreeNode *node)
{
    if (!node_is(node, "ExtDefList")) {
        return false;
    }

    if (node->children_num == 0) {
        // empty program
        return true;
    }

    bool flag = visit_extdef(node_child(node, 0));
    if (node->children_num == 2) {
        flag &= visit_extdeflist(node_child(node, 1));
    }
    return flag;
}

static bool visit_extdef(TreeNode *node)
{
    if (!node_is(node, "ExtDef")) {
        return false;
    }

    TreeNode *specifier = node_child(node, 0);
    TreeNode *second = node_child(node, 1);

    if (!node_is(specifier, "Specifier")) {
        return false;
    }

    SpecType st = parse_specifier(specifier);

    if (node_is(second, "ExtDecList")) {
        if (st.kind != SPEC_INVALID) {
            bool flag = collect_extdeclist(second, st, node->lineno);
            free_spec_type(&st);
            return flag;
        }
        free_spec_type(&st);
    }

    if (node_is(second, "FunDec")) {
        TreeNode *third = node_child(node, 2);
        int defined = 0;
        if (node_is(third, "SEMI")) {
            defined = 0;
        } else if (node_is(third, "CompSt")) {
            defined = 1;
        }
        bool flag = insert_function_from_fundec(second, st.type, node->lineno, defined);
        if (flag && defined) {
            flag &= visit_compst(node_child(node, 2), st.type);
        }
        free_spec_type(&st);
        return flag;
    }

    // Specifier SEMI : do nothing
    free_spec_type(&st);
    return true;
}

static SpecType parse_specifier(TreeNode *specifier)
{
    SpecType st;
    st.kind = SPEC_INVALID;
    st.type = NULL;
    st.struct_name = NULL;

    if (!node_is(specifier, "Specifier")) {
        return st;
    }

    TreeNode *first = node_child(specifier, 0); // Type or StructSpecifier
    if (node_is(first, "TYPE")) {
        if (first->value && strcmp(first->value, "int") == 0) {
            st.kind = SPEC_INT;
            st.type = type_new_int();
        } else if (first->value && strcmp(first->value, "float") == 0) {
            st.kind = SPEC_FLOAT;
            st.type = type_new_float();
        }
        return st;
    }

    if (!node_is(first, "StructSpecifier")) {
        return st;
    }

    TreeNode *id_node;
    // STRUCT Tag
    if (node_is(node_child(first, 1), "Tag")) {
        id_node = node_child(node_child(first, 1), 0);
        if (!node_is(id_node, "ID") || !id_node->value) {
            return st;
        }
        Symbol *existing = symbol_lookup_kind(id_node->value, SYMBOL_STRUCT);
        if (!existing) {
            report_error(17, first->lineno, "undefined structure");
            return st;
        }
        st.kind = SPEC_STRUCT;
        st.struct_name = id_node->value;
        if (existing->type) {
            st.type = type_clone(existing->type);
        }
        if (!st.type) {
            st.type = type_new_struct(id_node->value, NULL); // TODO
        }
        return st;
    }

    // STRUCT OptTag LC DefList RC
    TreeNode *opttag = node_child(first, 1);
    Field *fields = NULL;

    if (node_is(opttag, "OptTag") && opttag->children_num > 0) {
        TreeNode *deflist = node_child(first, 3);
        visit_deflist(deflist, DEF_CTX_STRUCT, &fields);
        id_node = node_child(opttag, 0);
        if (node_is(id_node, "ID") && id_node->value) {
            Symbol *existing = symbol_lookup(id_node->value);
            Type *struct_type = type_new_struct(id_node->value, fields);
            fields = NULL;

            if (existing) {
                report_error(16, first->lineno, "duplicated structure name");
                st.type = struct_type;
            } else {
                st.type = type_clone(struct_type);
                symbol_insert(id_node->value, SYMBOL_STRUCT, struct_type, first->lineno);
            }
            st.kind = SPEC_STRUCT;
            st.struct_name = id_node->value;
            return st;
        }
    } else {
        // STRUCT LC DefList RC
        TreeNode *deflist = node_child(first, 2);
        visit_deflist(deflist, DEF_CTX_STRUCT, &fields);
        st.kind = SPEC_STRUCT;
        st.struct_name = NULL;
        st.type = type_new_struct(NULL, fields);
        return st;
    }
    // should never reach
    log(ERROR, "invalid struct");
    return st;
}

static bool collect_extdeclist(TreeNode *extdeclist, SpecType spec, int line)
{
    if (!node_is(extdeclist, "ExtDecList")) {
        return false;
    }

    bool flag = insert_variable_from_vardec(node_child(extdeclist, 0), spec.type, line);
    if (extdeclist->children_num == 3 && node_is(node_child(extdeclist, 2), "ExtDecList")) {
        flag &= collect_extdeclist(node_child(extdeclist, 2), spec, line);
    }
    return flag;
}

static bool insert_variable_from_vardec(TreeNode *vardec, Type *base_type, int line)
{
    TreeNode *id_node = NULL;

    if (!node_is(vardec, "VarDec") || !base_type) {
        return false;
    }

    Type *var_type = build_type_from_vardec(vardec, base_type, &id_node);
    if (!var_type || !node_is(id_node, "ID") || !id_node->value) {
        type_free(var_type);
        return false;
    }

    Symbol *existing = symbol_lookup(id_node->value);
    if (existing) {
        report_error(3, line, "redefined variable");

        // Error recovery: insert a poison variable symbol
        type_free(var_type);
        symbol_insert(id_node->value, SYMBOL_VAR, NULL, line);
        return true;
    }

    assert(var_type->kind == TYPE_INT || var_type->kind == TYPE_FLOAT || var_type->kind == TYPE_ARRAY || var_type->kind == TYPE_STRUCT);

    if (!symbol_insert(id_node->value, SYMBOL_VAR, var_type, line)) {
        return false;
    }
    return true;
}

static bool insert_function_from_fundec(TreeNode *fundec, Type *ret_type, int line, int defined)
{
    if (!node_is(fundec, "FunDec") || !ret_type) {
        return false;
    }

    TreeNode *id_node = node_child(fundec, 0);
    if (!node_is(id_node, "ID") || !id_node->value) {
        return false;
    }

    bool flag = true;
    Field *params = NULL;
    // FunDec -> ID LP VarList RP
    if (fundec->children_num == 4) {
        TreeNode *varlist = node_child(fundec, 2);
        if (node_is(varlist, "VarList")) {
            flag &= collect_varlist(varlist, line, &params, defined == 1 ? true : false);
        }
    }

    Type *new_func_type = type_new_function(type_clone(ret_type), params, defined);
    if (!new_func_type) {
        return false;
    }

    Symbol *existing = symbol_lookup(id_node->value);
    if (!existing) {
        // 未定义
        if (!symbol_insert(id_node->value, SYMBOL_FUNC, new_func_type, line)) {
            type_free(new_func_type);
            return false;
        }
        return flag;
    }

    if (!symbol_is_kind(existing, SYMBOL_FUNC) || !existing->type || existing->type->kind != TYPE_FUNCTION) {
        // 存疑
        report_error(19, line, "inconsistent declaration of function");
        type_free(new_func_type);
        return false;
    }

    Type *old_func_type = existing->type;
    bool same_signature = type_equal(old_func_type, new_func_type);

    if (defined == 0) {
        if (!same_signature) {
            report_error(19, line, "inconsistent declaration of function");
            // old_func_type->u.fn.defined = -1; // 是否标记存疑
            type_free(new_func_type);
            return false;
        }
        type_free(new_func_type);
        return flag;
    } else {
        if (old_func_type->u.fn.defined == 1) {
            report_error(4, line, "redefined function");
            old_func_type->u.fn.defined = -1;
            type_free(new_func_type);
            return false;
        } else {
            if (!same_signature) {
                report_error(19, line, "inconsistent declaration of function");
                // old_func_type->u.fn.defined = -1; // 是否标记存疑
                type_free(new_func_type);
                return false;
            }
            old_func_type->u.fn.defined = 1;
            type_free(new_func_type);
            return flag;
        }
    }

    return flag;
}

static bool collect_varlist(TreeNode *varlist, int line, Field **params_head, bool insert_symbol)
{
    if (!node_is(varlist, "VarList")) {
        return false;
    }

    bool flag = collect_paramdec(node_child(varlist, 0), line, params_head, insert_symbol);
    if (varlist->children_num == 3 && node_is(node_child(varlist, 2), "VarList")) {
        flag &= collect_varlist(node_child(varlist, 2), line, params_head, insert_symbol);
    }
    return flag;
}

static bool collect_paramdec(TreeNode *paramdec, int line, Field **out_field, bool insert_symbol)
{
    if (!node_is(paramdec, "ParamDec")) {
        return false;
    }

    TreeNode *specifier = node_child(paramdec, 0);
    TreeNode *vardec = node_child(paramdec, 1);
    SpecType st = parse_specifier(specifier);
    if (st.kind == SPEC_INVALID) {
        free_spec_type(&st);
        return false;
    }

    if (!node_is(vardec, "VarDec")) {
        free_spec_type(&st);
        return false;
    }

    if (insert_symbol) {
        if (!insert_variable_from_vardec(vardec, st.type, line)) {
            free_spec_type(&st);
            return false;
        }
    }

    TreeNode *id_node = NULL;
    Type *param_type = build_type_from_vardec(vardec, st.type, &id_node);
    if (param_type) {
        Field *node = field_new(id_node && id_node->value ? id_node->value : NULL, param_type);
        if (!node) {
            type_free(param_type);
        } else if (out_field) {
            *out_field = field_append(*out_field, node);
        } else {
            field_free(node);
        }
    }

    free_spec_type(&st);
    return true;
}

static bool visit_compst(TreeNode *node, Type *expected_ret_type)
{
    // CompSt → LC DefList StmtList RC
    if (!node_is(node, "CompSt")) {
        return false;
    }
    if (node->children_num == 3) {
        TreeNode *second = node_child(node, 1);
        if (node_is(second, "DefList")) {
            return visit_deflist(second, DEF_CTX_GLOBAL, NULL);
        } else if (node_is(second, "StmtList")) {
            return visit_stmtlist(second, expected_ret_type);
        }
        // should never reach
        log(ERROR, "invalid compst");
        return false;
    } else if (node->children_num == 4) {
        return visit_deflist(node_child(node, 1), DEF_CTX_GLOBAL, NULL) & visit_stmtlist(node_child(node, 2), expected_ret_type);
    }
    return true;
}

static bool visit_deflist(TreeNode *node, DefContext ctx, Field **out_fields)
{
    if (!node_is(node, "DefList")) {
        return false;
    }

    if (node->children_num == 0) {
        // empty deflist
        return true;
    }

    bool flag = visit_def(node_child(node, 0), ctx, out_fields);
    if (node->children_num == 2) {
        flag &= visit_deflist(node_child(node, 1), ctx, out_fields);
    }
    return flag;
}

static bool visit_def(TreeNode *node, DefContext ctx, Field **out_fields)
{
    if (!node_is(node, "Def")) {
        return false;
    }

    TreeNode *specifier = node_child(node, 0);
    TreeNode *second = node_child(node, 1);

    if (!node_is(specifier, "Specifier")) {
        return false;
    }

    SpecType st = parse_specifier(specifier);

    if (node_is(second, "DecList")) {
        if (st.kind != SPEC_INVALID) {
            bool flag = collect_declist(second, st, node->lineno, ctx, out_fields);
            free_spec_type(&st);
            return flag;
        }
        free_spec_type(&st);
    }
    // should never reach
    return true;
}

static bool collect_declist(TreeNode *declist, SpecType spec, int line, DefContext ctx, Field **out_fields)
{
    if (!node_is(declist, "DecList")) {
        return false;
    }

    TreeNode *dec = node_child(declist, 0);
    int dec_line = (dec && dec->lineno > 0) ? dec->lineno : line;
    bool flag = visit_dec(dec, spec, dec_line, ctx, out_fields);
    if (declist->children_num == 3 && node_is(node_child(declist, 2), "DecList")) {
        flag &= collect_declist(node_child(declist, 2), spec, line, ctx, out_fields);
    }
    return flag;
}

static bool visit_dec(TreeNode *node, SpecType spec, int line, DefContext ctx, Field **out_fields)
{
    if (!node_is(node, "Dec")) {
        return false;
    }

    TreeNode *vardec = node_child(node, 0);
    if (ctx == DEF_CTX_STRUCT) {
        TreeNode *id_node = NULL;
        Type *field_type = build_type_from_vardec(vardec, spec.type, &id_node);
        bool flag = true;
        int err_line = (id_node && id_node->lineno > 0) ? id_node->lineno : line;

        if (node->children_num == 3) {
            report_error(15, err_line, "initialized field in struct");
            flag = false;
        }

        if (!field_type || !id_node || !id_node->value) {
            type_free(field_type);
            return false;
        }

        if (out_fields && find_field_name(*out_fields, id_node->value)) {
            report_error(15, err_line, "redefined field in struct");
            type_free(field_type);
            return false;
        }

        if (out_fields) {
            Field *field_node = field_new(id_node->value, field_type);
            if (!field_node) {
                type_free(field_type);
                return false;
            }
            *out_fields = field_append(*out_fields, field_node);
        } else {
            type_free(field_type);
        }

        return flag;
    }

    bool flag = insert_variable_from_vardec(vardec, spec.type, line);

    // VarDec ASSIGNOP Exp
    if (node->children_num == 3) {
        flag &= visit_exp(node_child(node, 2), NULL);
    }

    return flag;
}

static bool visit_stmtlist(TreeNode *node, Type *expected_ret_type)
{
    if (!node_is(node, "StmtList")) {
        return false;
    }

    if (node->children_num == 0) {
        // empty stmtlist
        return true;
    }

    bool flag = visit_stmt(node_child(node, 0), expected_ret_type);
    if (node->children_num == 2) {
        flag &= visit_stmtlist(node_child(node, 1), expected_ret_type);
    }

    return flag;
}

static bool visit_stmt(TreeNode *node, Type *expected_ret_type)
{
    if (!node_is(node, "Stmt")) {
        return false;
    }

    TreeNode *first = node_child(node, 0);
    if (node_is(first, "Exp")) {
        // EXP SEMI
        return visit_exp(first, NULL);
    } else if (node_is(first, "CompSt")) {
        // CompSt
        return visit_compst(first, expected_ret_type);
    } else if (node_is(first, "RETURN")) {
        // RETURN EXP STMT
        Type *return_type = NULL;
        bool flag = visit_exp(node_child(node, 1), &return_type);
        if (flag && expected_ret_type && return_type && !type_equal(expected_ret_type, return_type)) {
            report_error(8, node->lineno, "return type mismatched for function");
            flag = false;
        }
        type_free(return_type);
        return flag;
    } else if (node_is(first, "IF")) {
        // IF LP EXP RP STMT ELSE STMT
        bool flag = visit_exp(node_child(node, 2), NULL) & visit_stmt(node_child(node, 4), expected_ret_type);
        if (node->children_num == 7) {
            flag &= visit_stmt(node_child(node, 6), expected_ret_type);
        }
        return flag;
    } else if (node_is(first, "WHILE")) {
        // WHILE LP EXP RP STMT
        return visit_exp(node_child(node, 2), NULL) & visit_stmt(node_child(node, 4), expected_ret_type);
    }

    return true;
}

static bool visit_exp(TreeNode *node, Type **return_type)
{
    Type *result_type = NULL;

    if (!node_is(node, "Exp")) {
        return false;
    }

    if (return_type) {
        *return_type = NULL;
    }

    TreeNode *first = node_child(node, 0);
    TreeNode *second = node_child(node, 1);

    if (node->children_num == 1) {
        // ID | INT | FLOAT
        if (node_is(first, "ID")) {
            Symbol *existing = symbol_lookup(first->value);
            if (!existing) {
                report_error(1, node->lineno, "undefined variable");
                return false;
            } else if (!symbol_is_kind(existing, SYMBOL_VAR)) {
                report_error(7, node->lineno, "operand type mismatch");
                return false;
            } else if (!existing->type) {
                // poison symbol from redefinition recovery
                return false;
            } else {
                result_type = type_clone(existing->type);
            }
        } else if (node_is(first, "INT")) {
            result_type = type_new_int();
        } else if (node_is(first, "FLOAT")) {
            result_type = type_new_float();
        }

        if (return_type) {
            *return_type = result_type;
        } else {
            type_free(result_type);
        }
        return true;
    }

    if (node->children_num == 2) {
        // NOT Exp | MINUS Exp
        bool flag = visit_exp(node_child(node, 1), &result_type);
        if (return_type) {
            *return_type = result_type;
        } else {
            type_free(result_type);
        }
        return flag;
    }

    if (node->children_num == 3) {
        if (node_is(first, "LP")) {
            // LP Exp RP
            bool flag = visit_exp(node_child(node, 1), &result_type);
            if (return_type) {
                *return_type = result_type;
            } else {
                type_free(result_type);
            }
            return flag;
        }
        if (node_is(first, "ID") && node_is(second, "LP")) {
            // ID LP RP
            Symbol *existing = symbol_lookup(first->value);
            if (!existing) {
                report_error(2, node->lineno, "undefined function");
                return false;
            } else if (!symbol_is_kind(existing, SYMBOL_FUNC)) {
                report_error(11, node->lineno, "called object is not a function");
                return false;
            } else if (existing->type && existing->type->kind == TYPE_FUNCTION &&
                       existing->type->u.fn.defined != -1 &&
                       existing->type->u.fn.param_cnt != 0) {
                if (existing->type->u.fn.param_cnt != 0) {
                    report_error(9, node->lineno, "function arguments mismatch");
                    return false;
                }
                result_type = type_clone(existing->type->u.fn.ret);
            } else {
                result_type = type_new_int();
            }

            if (return_type) {
                *return_type = result_type;
            } else {
                type_free(result_type);
            }
            return true;
        }
        if (node_is(first, "Exp") && node_is(second, "DOT")) {
            // EXP DOT ID
            Type *struct_type = NULL;
            bool flag = visit_exp(first, &struct_type);
            TreeNode *field_id = node_child(node, 2);
            const Field *member = NULL;

            if (flag) {
                if (!struct_type || struct_type->kind != TYPE_STRUCT) {
                    report_error(13, node->lineno, "illegal use of dot operator");
                } else {
                    member = field_find(struct_type->u.st.fields, field_id ? field_id->value : NULL);
                    if (!member) {
                        report_error(14, node->lineno, "non-existent field");
                    } else {
                        result_type = type_clone(member->type);
                    }
                }
            }

            type_free(struct_type);

            if (return_type) {
                *return_type = result_type;
            } else {
                type_free(result_type);
            }

            return flag;
        }

        // Exp op Exp
        Type *lhs = NULL, *rhs = NULL;
        bool flag = true;
        bool left_flag = visit_exp(node_child(node, 0), &lhs);
        bool right_flag = visit_exp(node_child(node, 2), &rhs);
        TreeNode *op = node_child(node, 1);

        if (lhs && rhs) {
            if (node_is(op, "ASSIGNOP")) {
                if (type_equal(lhs, rhs)) {
                    result_type = type_clone(lhs);
                } else {
                    report_error(5, node->lineno, "type mismatched for assignment");
                    flag = false;
                }
            } else if (node_is(op, "PLUS") || node_is(op, "MINUS") || node_is(op, "STAR") || node_is(op, "DIV")) {
                if (type_equal(lhs, rhs) &&
                    (lhs->kind == TYPE_INT || lhs->kind == TYPE_FLOAT)) {
                    result_type = type_clone(lhs);
                } else {
                    report_error(7, node->lineno, "type mismatched for operands");
                    flag = false;
                }
            } else if (node_is(op, "RELOP")) {
                if (type_equal(lhs, rhs) && (lhs->kind == TYPE_INT || lhs->kind == TYPE_FLOAT)) {
                    result_type = type_new_int();
                } else {
                    report_error(7, node->lineno, "type mismatched for operands");
                    flag = false;
                }
            } else if (node_is(op, "AND") || node_is(op, "OR")) {
                if (lhs->kind == TYPE_INT && rhs->kind == TYPE_INT) {
                    result_type = type_new_int();
                } else {
                    report_error(7, node->lineno, "type mismatched for operands");
                    flag = false;
                }
            } else {
                // should never reach
                log(ERROR, "invalid op");
                if (type_equal(lhs, rhs)) {
                    result_type = type_clone(lhs);
                } else {
                    report_error(7, node->lineno, "type mismatched for operands");
                    flag = false;
                }
            }
        } else {
            // already reported
            flag = false;
        }

        if (node_is(op, "ASSIGNOP") && !is_lvalue_exp(node_child(node, 0))) {
            report_error(6, node->lineno, "left-hand side of assignment must be a variable");
            flag = false;
        }

        type_free(lhs);
        type_free(rhs);

        if (return_type) {
            *return_type = result_type;
        } else {
            type_free(result_type);
        }

        return left_flag & right_flag & flag;
    }

    if (node->children_num == 4) {
        if (node_is(node_child(node, 1), "LB")) {
            // Exp LB Exp RB
            Type *base = NULL, *idx = NULL;
            bool base_flag = visit_exp(node_child(node, 0), &base);
            bool idx_flag = visit_exp(node_child(node, 2), &idx);

            if (!base || !idx) {
                log(ERROR, "base or idx is null");
                return false;
            } else if (base->kind != TYPE_ARRAY) {
                report_error(10, node->lineno, "indexing operator is applied to non-array type");
                return false;
            } else if (idx->kind != TYPE_INT) {
                report_error(12, node->lineno, "array index is not an integer");
                return false;
            } else {
                if (base->u.array.dim_count > 1) {
                    // a[10][10] -> a[10]
                    result_type = type_new_array(type_clone(base->u.array.elem), base->u.array.dim_count - 1, base->u.array.dims + 1);
                } else {
                    // a[10] -> int
                    result_type = type_clone(base->u.array.elem);
                }
            }

            type_free(base);
            type_free(idx);

            if (return_type) {
                *return_type = result_type;
            } else {
                type_free(result_type);
            }

            return base_flag & idx_flag;
        }
        if (node_is(node_child(node, 1), "LP")) {
            // ID LP Args RP
            if (!node_is(first, "ID")) {
                return false;
            }

            Symbol *existing = symbol_lookup(first->value);
            bool flag = true;
            Field *actual_args = NULL;
            if (!existing) {
                report_error(2, node->lineno, "undefined function");
                flag = false;
            } else if (!symbol_is_kind(existing, SYMBOL_FUNC)) {
                report_error(11, node->lineno, "called object is not a function");
                flag = false;
            }

            bool args_ok = visit_args(node_child(node, 2), &actual_args);
            if (flag && args_ok && existing->type && existing->type->kind == TYPE_FUNCTION) {
                if (existing->type->u.fn.defined != -1 &&
                    !field_equal(existing->type->u.fn.params, actual_args)) {
                    report_error(9, node->lineno, "function arguments mismatch");
                    flag = false;
                } else {
                    result_type = type_clone(existing->type->u.fn.ret);
                }
            }

            field_free(actual_args);

            if (return_type) {
                *return_type = result_type;
            } else {
                type_free(result_type);
            }

            return flag & args_ok;
        }
    }

    if (return_type) {
        *return_type = result_type;
    } else {
        type_free(result_type);
    }

    return true;
}

static bool visit_args(TreeNode *node, Field **actual_args)
{
    bool flag = true;
    Field *head = NULL;

    if (!node_is(node, "Args")) {
        return false;
    }

    TreeNode *cur = node;
    while (node_is(cur, "Args")) {
        TreeNode *exp = node_child(cur, 0);
        Type *actual_type = NULL;

        flag &= visit_exp(exp, &actual_type);

        if (actual_type) {
            Field *node_field = field_new(NULL, actual_type);
            if (!node_field) {
                type_free(actual_type);
                flag = false;
            } else {
                head = field_append(head, node_field);
            }
        }

        if (cur->children_num == 3) {
            cur = node_child(cur, 2);
        } else {
            break;
        }
    }

    if (actual_args) {
        *actual_args = head;
    } else {
        field_free(head);
    }

    return flag;
}

static bool is_lvalue_exp(TreeNode *exp)
{
    if (!node_is(exp, "Exp"))
        return false;

    // ID
    if (exp->children_num == 1 && node_is(node_child(exp, 0), "ID")) {
        return true;
    }

    // Exp LB Exp RB
    if (exp->children_num == 4 && node_is(node_child(exp, 1), "LB")) {
        return true;
    }

    // Exp DOT ID
    if (exp->children_num == 3 && node_is(node_child(exp, 1), "DOT")) {
        return true;
    }

    // LP Exp RP
    if (exp->children_num == 3 && node_is(node_child(exp, 0), "LP")) {
        return is_lvalue_exp(node_child(exp, 1));
    }

    return false;
}

static void check_undefined_function(Symbol *sym, void *ctx)
{
    (void)ctx;

    if (!sym || !sym->type || sym->type->kind != TYPE_FUNCTION) {
        return;
    }

    if (sym->type->u.fn.defined == 0) {
        report_error(18, sym->lineno, "declared but undefined function");
    }
}

void check_function()
{
    symbol_for_each_function(check_undefined_function, NULL);
}

void semantic_check(TreeNode *root)
{
    sem_error_reset();
    symbol_table_init();

    /* Register built-in functions */
    symbol_insert("read", SYMBOL_FUNC, type_new_function(type_new_int(), NULL, 1), 0);
    symbol_insert("write", SYMBOL_FUNC, type_new_function(type_new_int(), field_new(NULL, type_new_int()), 1), 0);

    visit_program(root);
    check_function();
#ifdef DEBUG_SEM
    symbol_table_print();
#endif
}
