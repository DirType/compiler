#ifndef __IR_H__
#define __IR_H__

#include "list.h"
#include "util.h"

// ---- operands ----
typedef enum { OP_VAR,
               OP_TEMP,
               OP_CONST,
               OP_LABEL,
               OP_FUNC } OperandKind;

typedef struct Operand {
    OperandKind kind;
    int no;     // temp/label id
    int value;  // const
    char *name; // var/func name
} Operand;

// ---- intercode ----
typedef enum {
    IR_LABEL,
    IR_FUNCTION,
    IR_ASSIGN,
    IR_ADD,
    IR_SUB,
    IR_MUL,
    IR_DIV,
    IR_ADDR,
    IR_LOAD,
    IR_STORE,
    IR_GOTO,
    IR_IF,
    IR_RETURN,
    IR_DEC,
    IR_ARG,
    IR_CALL,
    IR_PARAM,
    IR_READ,
    IR_WRITE
} IRKind;

typedef struct InterCode {
    IRKind kind;
    Operand *result;
    Operand *op1;
    Operand *op2;
    char relop[4]; // for IF
    int size;      // for DEC
    struct list_head list;
} InterCode;

// ---- code list ----
extern struct list_head ir_list;
void ir_init(void);
void ir_clear(void);
void emit(InterCode *code);

/* operand factories */
Operand *new_temp(void);
Operand *new_label(void);
Operand *new_const(int v);
Operand *new_var(const char *name);
Operand *new_func(const char *name);

/* InterCode factories */
InterCode *make_ir_label(Operand *label);                 /* LABEL x : */
InterCode *make_ir_function(Operand *func);               /* FUNCTION f : */
InterCode *make_ir_assign(Operand *result, Operand *src); /* x := y */
InterCode *make_ir_binop(IRKind kind, Operand *result, Operand *op1, Operand *op2);
/* x := y +|-|*|/ z */
InterCode *make_ir_addr(Operand *result, Operand *src);                               /* x := &y */
InterCode *make_ir_load(Operand *result, Operand *src);                               /* x := *y */
InterCode *make_ir_store(Operand *dst, Operand *src);                                 /* *x := y */
InterCode *make_ir_goto(Operand *label);                                              /* GOTO x */
InterCode *make_ir_if(Operand *op1, const char *relop, Operand *op2, Operand *label); /* IF x relop y GOTO z */
InterCode *make_ir_return(Operand *val);                                              /* RETURN x */
InterCode *make_ir_dec(Operand *var, int size);                                       /* DEC x size */
InterCode *make_ir_arg(Operand *arg);                                                 /* ARG x */
InterCode *make_ir_call(Operand *result, Operand *func);                              /* x := CALL f */
InterCode *make_ir_param(Operand *param);                                             /* PARAM x */
InterCode *make_ir_read(Operand *var);                                                /* READ x */
InterCode *make_ir_write(Operand *var);                                               /* WRITE x */

/* convenience: make + emit in one call */
static inline void emit_label(Operand *l) { emit(make_ir_label(l)); }
static inline void emit_function(Operand *f) { emit(make_ir_function(f)); }
static inline void emit_assign(Operand *d, Operand *s) { emit(make_ir_assign(d, s)); }
static inline void emit_binop(IRKind k, Operand *d, Operand *a, Operand *b)
{
    emit(make_ir_binop(k, d, a, b));
}
static inline void emit_goto(Operand *l) { emit(make_ir_goto(l)); }
static inline void emit_if(Operand *a, const char *r, Operand *b, Operand *l)
{
    emit(make_ir_if(a, r, b, l));
}
static inline void emit_return(Operand *v) { emit(make_ir_return(v)); }
static inline void emit_dec(Operand *v, int sz) { emit(make_ir_dec(v, sz)); }
static inline void emit_arg(Operand *a) { emit(make_ir_arg(a)); }
static inline void emit_call(Operand *d, Operand *f) { emit(make_ir_call(d, f)); }
static inline void emit_param(Operand *p) { emit(make_ir_param(p)); }
static inline void emit_addr(Operand *d, Operand *s) { emit(make_ir_addr(d, s)); }
static inline void emit_load(Operand *d, Operand *s) { emit(make_ir_load(d, s)); }
static inline void emit_store(Operand *d, Operand *s) { emit(make_ir_store(d, s)); }
static inline void emit_read(Operand *v) { emit(make_ir_read(v)); }
static inline void emit_write(Operand *v) { emit(make_ir_write(v)); }

void ir_print(FILE *out);

#endif