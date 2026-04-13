#ifndef SYMBOL_H
#define SYMBOL_H

#include "list.h"
#include "util.h"

typedef enum {
    SYMBOL_VAR_INT,
    SYMBOL_VAR_FLOAT,
    SYMBOL_VAR_STRUCT,
    SYMBOL_FUNC,
    SYMBOL_STRUCT,
    SYMBOL_INVALID
} SymbolKind;

typedef struct Symbol {
    char *name;
    SymbolKind kind;
    int lineno;
    struct list_head list;
} Symbol;

/* Initialize global symbol table. */
void symbol_table_init();

/* Release all symbols and internal state. */
void symbol_table_destroy();

/* Lookup in global table. */
Symbol *symbol_lookup(const char *name);

/* Insert one symbol to current scope. Returns inserted symbol or NULL on OOM. */
Symbol *symbol_insert(const char *name, SymbolKind kind, int lineno);

void symbol_table_print();

#endif
