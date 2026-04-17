#include "semantic.h"
#include "sem_error.h"
#include "symbol.h"
#include "tree.h"
#include "type.h"
#include "util.h"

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
static bool insert_function_from_fundec(TreeNode *fundec, Type *ret_type, int line);
static bool collect_varlist(TreeNode *varlist, int line, Field **params_head);
static bool collect_paramdec(TreeNode *paramdec, int line, Field **out_field);
static bool visit_compst(TreeNode *node);
static bool visit_deflist(TreeNode *node);
static bool visit_def(TreeNode *node);
static bool collect_declist(TreeNode *declist, SpecType spec, int line);
static bool visit_dec(TreeNode *node, SpecType spec, int line);
static bool visit_stmtlist(TreeNode *node);
static bool visit_stmt(TreeNode *node);
static bool visit_exp(TreeNode *node);
static bool visit_args(TreeNode *node);

static void free_spec_type(SpecType *spec)
{
    if (!spec)
        return;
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
    if (!node_is(node_child(cur, 0), "ID"))
        return NULL;

    if (out_id)
        *out_id = node_child(cur, 0);

    Type *type = type_clone(base_type);
    if (!type)
        return NULL;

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
        bool flag = insert_function_from_fundec(second, st.type, node->lineno);
        st.type = NULL;
        flag &= visit_compst(node_child(node, 2));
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
        Symbol *existing = symbol_lookup(id_node->value);
        if (!symbol_is_kind(existing, SYMBOL_STRUCT)) {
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
    if (node_is(opttag, "OptTag") && opttag->children_num > 0) {
        id_node = node_child(opttag, 0);
        if (node_is(id_node, "ID") && id_node->value) {
            Symbol *existing = symbol_lookup(id_node->value);
            if (existing) {
                report_error(16, first->lineno, "duplicated structure name");
            } else {
                Type *struct_type = type_new_struct(id_node->value, NULL);
                st.type = type_clone(struct_type);
                symbol_insert(id_node->value, SYMBOL_STRUCT, struct_type, first->lineno);
            }
            st.kind = SPEC_STRUCT;
            st.struct_name = id_node->value;
            if (!st.type) {
                st.type = type_new_struct(id_node->value, NULL); // TODO
            }
            return st;
        }
    }

    // OptTag null
    st.kind = SPEC_STRUCT;
    st.struct_name = NULL;
    st.type = type_new_struct(NULL, NULL); // TODO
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
        type_free(var_type);
        return false;
    }

    assert(var_type->kind == TYPE_INT || var_type->kind == TYPE_FLOAT || var_type->kind == TYPE_ARRAY || var_type->kind == TYPE_STRUCT);

    if (!symbol_insert(id_node->value, SYMBOL_VAR, var_type, line)) {
        return false;
    }
    return true;
}

static bool insert_function_from_fundec(TreeNode *fundec, Type *ret_type, int line)
{
    bool flag = true;
    Field *params = NULL;
    Type *func_type;

    if (!node_is(fundec, "FunDec") || !ret_type) {
        return false;
    }

    TreeNode *id_node = node_child(fundec, 0);
    if (!node_is(id_node, "ID") || !id_node->value) {
        return false;
    }

    Symbol *existing = symbol_lookup(id_node->value);
    if (existing) {
        report_error(4, line, "redefined function");
        return false;
    }

    // FunDec -> ID LP VarList RP
    if (fundec->children_num == 4) {
        TreeNode *varlist = node_child(fundec, 2);
        if (node_is(varlist, "VarList")) {
            flag &= collect_varlist(varlist, line, &params);
        }
    }

    func_type = type_new_function(type_clone(ret_type), params, 1);
    if (!func_type) {
        return false;
    }

    if (!symbol_insert(id_node->value, SYMBOL_FUNC, func_type, line)) {
        return false;
    }

    return flag;
}

static bool collect_varlist(TreeNode *varlist, int line, Field **params_head)
{
    if (!node_is(varlist, "VarList")) {
        return false;
    }

    bool flag = collect_paramdec(node_child(varlist, 0), line, params_head);
    if (varlist->children_num == 3 && node_is(node_child(varlist, 2), "VarList")) {
        flag &= collect_varlist(node_child(varlist, 2), line, params_head);
    }
    return flag;
}

static bool collect_paramdec(TreeNode *paramdec, int line, Field **out_field)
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

    if (!insert_variable_from_vardec(vardec, st.type, line)) {
        free_spec_type(&st);
        return false;
    }

    // 插入内容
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

static bool visit_compst(TreeNode *node)
{
    // CompSt → LC DefList StmtList RC
    if (!node_is(node, "CompSt")) {
        return false;
    }
    if (node->children_num == 3) {
        TreeNode *second = node_child(node, 1);
        if (node_is(second, "DefList")) {
            return visit_deflist(second);
        } else if (node_is(second, "StmtList")) {
            return visit_stmtlist(second);
        }
        // should never reach
        log(ERROR, "invalid compst");
        return false;
    } else if (node->children_num == 4) {
        return visit_deflist(node_child(node, 1)) & visit_stmtlist(node_child(node, 2));
    }
    return true;
}

static bool visit_deflist(TreeNode *node)
{
    if (!node_is(node, "DefList")) {
        return false;
    }

    if (node->children_num == 0) {
        // empty deflist
        return true;
    }

    bool flag = visit_def(node_child(node, 0));
    if (node->children_num == 2) {
        flag &= visit_deflist(node_child(node, 1));
    }
    return flag;
}

static bool visit_def(TreeNode *node)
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
            bool flag = collect_declist(second, st, node->lineno);
            free_spec_type(&st);
            return flag;
        }
        free_spec_type(&st);
    }
    // should never reach
    return true;
}

static bool collect_declist(TreeNode *declist, SpecType spec, int line)
{
    if (!node_is(declist, "DecList")) {
        return false;
    }

    bool flag = visit_dec(node_child(declist, 0), spec, line);
    if (declist->children_num == 3 && node_is(node_child(declist, 2), "DecList")) {
        flag &= collect_declist(node_child(declist, 2), spec, line);
    }
    return flag;
}

static bool visit_dec(TreeNode *node, SpecType spec, int line)
{
    if (!node_is(node, "Dec")) {
        return false;
    }

    TreeNode *vardec = node_child(node, 0);
    bool flag = insert_variable_from_vardec(vardec, spec.type, line);

    // VarDec ASSIGNOP Exp
    if (node->children_num == 3) {
        flag &= visit_exp(node_child(node, 2));
    }

    return flag;
}

static bool visit_stmtlist(TreeNode *node)
{
    if (!node_is(node, "StmtList")) {
        return false;
    }

    if (node->children_num == 0) {
        // empty stmtlist
        return true;
    }

    bool flag = visit_stmt(node_child(node, 0));
    if (node->children_num == 2) {
        flag &= visit_stmtlist(node_child(node, 1));
    }

    return flag;
}

static bool visit_stmt(TreeNode *node)
{
    if (!node_is(node, "Stmt")) {
        return false;
    }

    TreeNode *first = node_child(node, 0);
    if (node_is(first, "Exp")) {
        // EXP SEMI
        return visit_exp(first);
    } else if (node_is(first, "CompSt")) {
        // CompSt
        return visit_compst(first);
    } else if (node_is(first, "RETURN")) {
        // RETURN EXP STMT
        return visit_exp(node_child(node, 1));
    } else if (node_is(first, "IF")) {
        // IF LP EXP RP STMT ELSE STMT
        bool flag = visit_exp(node_child(node, 2)) & visit_stmt(node_child(node, 4));
        if (node->children_num == 7) {
            flag &= visit_stmt(node_child(node, 6));
        }
        return flag;
    } else if (node_is(first, "WHILE")) {
        // WHILE LP EXP RP STMT
        return visit_exp(node_child(node, 2)) & visit_stmt(node_child(node, 4));
    }

    return true;
}

static bool visit_exp(TreeNode *node)
{
    if (!node_is(node, "Exp")) {
        return false;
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
            }
        }
        return true;
    }

    if (node->children_num == 2) {
        // NOT Exp | MINUS Exp
        return visit_exp(node_child(node, 1));
    }

    if (node->children_num == 3) {
        if (node_is(first, "LP")) {
            // LP Exp RP
            return visit_exp(node_child(node, 1));
        }
        if (node_is(first, "ID") && node_is(second, "LP")) {
            // ID LP RP
            Symbol *existing = symbol_lookup(first->value);
            if (!existing) {
                report_error(2, node->lineno, "undefined function");
                return false;
            } else if (!symbol_is_kind(existing, SYMBOL_FUNC)) {
                report_error(11, node->lineno, "");
                return false;
            }
            return true;
        }
        // Exp op Exp
        return visit_exp(node_child(node, 0)) & visit_exp(node_child(node, 2));
    }

    if (node->children_num == 4) {
        if (node_is(node_child(node, 1), "LB")) {
            // Exp LB Exp RB
            return visit_exp(node_child(node, 0)) & visit_exp(node_child(node, 2));
        }
        if (node_is(node_child(node, 1), "LP")) {
            // ID LP Args RP
            if (!node_is(first, "ID")) {
                return visit_args(node_child(node, 2));
            }

            Symbol *existing = symbol_lookup(first->value);
            bool flag = true;
            if (!existing) {
                report_error(2, node->lineno, "undefined function");
                flag = false;
            } else if (!symbol_is_kind(existing, SYMBOL_FUNC)) {
                report_error(11, node->lineno, "");
                flag = false;
            }
            return flag & visit_args(node_child(node, 2));
        }
    }

    return true;
}

static bool visit_args(TreeNode *node)
{
    if (!node_is(node, "Args")) {
        return false;
    }

    bool flag = visit_exp(node_child(node, 0));
    if (node->children_num == 3) {
        flag &= visit_args(node_child(node, 2));
    }

    return flag;
}

void semantic_check(TreeNode *root)
{
    sem_error_reset();
    symbol_table_init();

    visit_program(root);
#ifdef DEBUG_SEM
    symbol_table_print();
#endif

    symbol_table_destroy();
}
