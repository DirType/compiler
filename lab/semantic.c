#include "semantic.h"
#include "sem_error.h"
#include "symbol.h"
#include "tree.h"
#include <stdbool.h>
#include <string.h>

typedef enum {
    SPEC_INT,
    SPEC_FLOAT,
    SPEC_STRUCT,
    SPEC_INVALID
} SpecKind;

typedef struct {
    SpecKind kind;
    const char *struct_name;
} SpecType;

static void report_error(int type, int line, const char *msg)
{
    sem_error_report(type, line > 0 ? line : 1, msg);
}

static bool visit_program(TreeNode *node);
static bool visit_extdeflist(TreeNode *node);
static bool visit_extdef(TreeNode *node);
static SpecType parse_specifier(TreeNode *specifier);
static bool collect_extdeclist(TreeNode *extdeclist, SpecType spec, int line);
static bool insert_variable_from_vardec(TreeNode *vardec, SpecType spec, int line);
static bool insert_function_from_fundec(TreeNode *fundec, int line);

static SymbolKind var_kind_from_spec(SpecType spec)
{
    switch (spec.kind) {
    case SPEC_INT:
        return SYMBOL_VAR_INT;
    case SPEC_FLOAT:
        return SYMBOL_VAR_FLOAT;
    case SPEC_STRUCT:
        return SYMBOL_VAR_STRUCT;
    default:
        return SYMBOL_INVALID;
    }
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
            return collect_extdeclist(second, st, node->lineno);
        }
    }

    if (node_is(second, "FunDec")) {
        return insert_function_from_fundec(second, node->lineno);
    }

    // Specifier SEMI : do nothing
    return true;
}

static SpecType parse_specifier(TreeNode *specifier)
{
    SpecType st;
    st.kind = SPEC_INVALID;
    st.struct_name = NULL;

    if (!node_is(specifier, "Specifier")) {
        return st;
    }

    TreeNode *first = node_child(specifier, 0); // Type or StructSpecifier
    if (node_is(first, "TYPE")) {
        if (first->value && strcmp(first->value, "int") == 0) {
            st.kind = SPEC_INT;
        } else if (first->value && strcmp(first->value, "float") == 0) {
            st.kind = SPEC_FLOAT;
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
        if (!node_is(id_node, "ID") || !id_node->value)
            return st;
        Symbol *existing = symbol_lookup(id_node->value);
        if (!existing || existing->kind != SYMBOL_STRUCT) {
            report_error(17, first->lineno, "undefined structure");
            return st;
        }
        st.kind = SPEC_STRUCT;
        st.struct_name = id_node->value;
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
                symbol_insert(id_node->value, SYMBOL_STRUCT, first->lineno);
            }
            st.kind = SPEC_STRUCT;
            st.struct_name = id_node->value;
            return st;
        }
    }

    // should never reach
    st.kind = SPEC_STRUCT;
    st.struct_name = NULL;
    return st;
}

static bool collect_extdeclist(TreeNode *extdeclist, SpecType spec, int line)
{
    if (!node_is(extdeclist, "ExtDecList"))
        return false;

    bool flag = insert_variable_from_vardec(node_child(extdeclist, 0), spec, line);
    if (extdeclist->children_num == 3 && node_is(node_child(extdeclist, 2), "ExtDecList")) {
        flag &= collect_extdeclist(node_child(extdeclist, 2), spec, line);
    }
    return flag;
}

static bool insert_variable_from_vardec(TreeNode *vardec, SpecType spec, int line)
{
    SymbolKind vk;

    if (!node_is(vardec, "VarDec")) {
        return false;
    }

    TreeNode *id_node = node_child(vardec, 0);
    // for a[10][10]
    while (node_is(id_node, "VarDec")) {
        id_node = node_child(id_node, 0);
    }

    if (!node_is(id_node, "ID")) {
        return false;
    }

    Symbol *existing;
    existing = symbol_lookup(id_node->value);
    if (existing) {
        report_error(3, line, "redefined variable");
        return false;
    }

    vk = var_kind_from_spec(spec);
    if (vk == SYMBOL_INVALID) {
        return false;
    }

    symbol_insert(id_node->value, vk, line);
    return true;
}

static bool insert_function_from_fundec(TreeNode *fundec, int line)
{
    TreeNode *id_node;
    Symbol *existing;

    if (!node_is(fundec, "FunDec")) {
        return false;
    }

    id_node = node_child(fundec, 0);
    if (!node_is(id_node, "ID") || !id_node->value) {
        return false;
    }

    existing = symbol_lookup(id_node->value);
    if (existing) {
        report_error(4, line, "redefined function");
        return false;
    }

    symbol_insert(id_node->value, SYMBOL_FUNC, line);
    return true;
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
