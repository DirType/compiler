#ifndef SYMBOL_H
#define SYMBOL_H

#include "list.h"
#include "type.h"
#include "util.h"

typedef enum {
    SYMBOL_VAR, // int float struct 具体的变量
    SYMBOL_FUNC,
    SYMBOL_STRUCT, // STRUCT TAG struct a {} b 对应的a;
    SYMBOL_INVALID
} SymbolKind;

typedef struct Symbol {
    char *name;
    SymbolKind kind;
    Type *type;
    int lineno;
    struct list_head list;
} Symbol;

/* Initialize global symbol table. */
void symbol_table_init();

/* Release all symbols and internal state. */
void symbol_table_destroy();

/* Lookup in global table. */
Symbol *symbol_lookup(const char *name);

/* Lookup by name and symbol kind in global table. */
Symbol *symbol_lookup_kind(const char *name, SymbolKind kind);

/* Insert symbol with owned type object. Returns inserted symbol or NULL on OOM. */
Symbol *symbol_insert(const char *name, SymbolKind kind, Type *type, int lineno);

bool symbol_is_kind(const Symbol *sym, SymbolKind kind);

/* Iterate all function symbols. */
void symbol_for_each_function(void (*callback)(Symbol *sym, void *ctx), void *ctx);

bool symbol_table_has_struct(void);
void symbol_table_print();

#endif
