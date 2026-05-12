#include "symbol.h"
#include "util.h"

#include <stddef.h>

static struct list_head symbols;

static const char *symbol_kind_name(SymbolKind kind)
{
    switch (kind) {
    case SYMBOL_VAR:
        return "VAR";
    case SYMBOL_FUNC:
        return "FUNC";
    case SYMBOL_STRUCT:
        return "STRUCT";
    default:
        return "INVALID";
    }
}

static const char *symbol_type_name(const Symbol *sym)
{
    if (!sym || !sym->type) {
        return "<null>";
    }
    return type_kind_name(sym->type->kind);
}

void symbol_table_init()
{
    init_list_head(&symbols);
}

void symbol_table_destroy()
{
    Symbol *pos;
    Symbol *q;

    list_for_each_entry_safe(pos, q, &symbols, list)
    {
        list_delete_entry(&pos->list);
        free(pos->name);
        type_free(pos->type);
        free(pos);
    }
}

Symbol *symbol_lookup(const char *name)
{
    Symbol *pos;

    if (!name) {
        return NULL;
    }

    if (list_empty(&symbols)) {
        return NULL;
    }

    list_for_each_entry(pos, &symbols, list)
    {
        if (pos->name && strcmp(pos->name, name) == 0)
            return pos;
    }

    return NULL;
}

Symbol *symbol_lookup_kind(const char *name, SymbolKind kind)
{
    Symbol *pos;

    if (!name)
        return NULL;

    if (list_empty(&symbols))
        return NULL;

    list_for_each_entry(pos, &symbols, list)
    {
        if (pos->kind == kind && pos->name && strcmp(pos->name, name) == 0)
            return pos;
    }

    return NULL;
}

Symbol *symbol_insert(const char *name, SymbolKind kind, Type *type, int lineno)
{
    Symbol *sym = (Symbol *)malloc(sizeof(Symbol));
    if (!sym) {
        type_free(type);
        return NULL;
    }

    sym->name = dup_string(name);
    if (!sym->name) {
        type_free(type);
        free(sym);
        return NULL;
    }

    sym->kind = kind;
    sym->type = type;
    sym->lineno = lineno;
    init_list_head(&sym->list);

    list_add_head(&sym->list, &symbols);

    return sym;
}

bool symbol_is_kind(const Symbol *sym, SymbolKind kind)
{
    return sym && sym->kind == kind;
}

void symbol_for_each_function(void (*callback)(Symbol *sym, void *ctx), void *ctx)
{
    Symbol *pos;

    if (!callback || list_empty(&symbols)) {
        return;
    }

    list_for_each_entry(pos, &symbols, list)
    {
        if (pos->kind == SYMBOL_FUNC && pos->type && pos->type->kind == TYPE_FUNCTION) {
            callback(pos, ctx);
        }
    }
}

bool symbol_table_has_struct(void)
{
    Symbol *pos;

    list_for_each_entry(pos, &symbols, list)
    {
        if (type_contains_struct(pos->type))
            return true;
    }
    return false;
}

void symbol_table_print()
{
    Symbol *pos;

    printf("===== Symbol Table =====\n");
    if (list_empty(&symbols)) {
        printf("(empty)\n");
        printf("========================\n");
        return;
    }

    printf("%-20s %-10s %-10s %-6s\n", "name", "kind", "type", "line");
    list_for_each_entry(pos, &symbols, list)
    {
        printf("%-20s %-10s %-10s %-6d\n",
               pos->name ? pos->name : "<null>",
               symbol_kind_name(pos->kind),
               symbol_type_name(pos),
               pos->lineno);
    }
    printf("========================\n");
}
