#include "symbol.h"
#include "util.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct list_head symbols;

static const char *symbol_kind_name(SymbolKind kind)
{
    switch (kind) {
    case SYMBOL_VAR_INT:
        return "VAR_INT";
    case SYMBOL_VAR_FLOAT:
        return "VAR_FLOAT";
    case SYMBOL_VAR_STRUCT:
        return "VAR_STRUCT";
    case SYMBOL_FUNC:
        return "FUNC";
    case SYMBOL_STRUCT:
        return "STRUCT";
    default:
        return "INVALID";
    }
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
        free(pos);
    }
}

Symbol *symbol_lookup(const char *name)
{
    Symbol *pos;

    if (!name)
        return NULL;

    if (list_empty(&symbols))
        return NULL;

    list_for_each_entry(pos, &symbols, list)
    {
        if (pos->name && strcmp(pos->name, name) == 0)
            return pos;
    }

    return NULL;
}

Symbol *symbol_insert(const char *name, SymbolKind kind, int lineno)
{
    Symbol *sym = (Symbol *)malloc(sizeof(Symbol));
    if (!sym)
        return NULL;

    sym->name = dup_string(name);
    if (!sym->name) {
        free(sym);
        return NULL;
    }

    sym->kind = kind;
    sym->lineno = lineno;
    init_list_head(&sym->list);

    list_add_head(&sym->list, &symbols);

    return sym;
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

    printf("%-20s %-10s %-6s\n", "name", "kind", "line");
    list_for_each_entry(pos, &symbols, list)
    {
        printf("%-20s %-10s %-6d\n",
               pos->name ? pos->name : "<null>",
               symbol_kind_name(pos->kind),
               pos->lineno);
    }
    printf("========================\n");
}