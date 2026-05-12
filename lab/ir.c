#include "ir.h"

struct list_head ir_list;
static int temp_counter = 0;
static int label_counter = 0;

void ir_init(void)
{
    init_list_head(&ir_list);
    temp_counter = 0;
    label_counter = 0;
}

void ir_clear(void)
{
    InterCode *code, *q;
    list_for_each_entry_safe(code, q, &ir_list, list)
    {
        list_delete_entry(&code->list);
        /* Note: Operands may be shared across instructions, so we only free
         * the InterCode struct itself. Operand memory is reclaimed on exit. */
        free(code);
    }
    init_list_head(&ir_list);
    temp_counter = 0;
    label_counter = 0;
}

static Operand *operand_alloc(OperandKind kind)
{
    Operand *op = (Operand *)malloc(sizeof(Operand));
    if (!op) {
        return NULL;
    }
    op->kind = kind;
    op->no = 0;
    op->value = 0;
    op->name = NULL;
    return op;
}

Operand *new_temp(void)
{
    Operand *op = operand_alloc(OP_TEMP);
    if (op) {
        op->no = ++temp_counter;
    }
    return op;
}

Operand *new_label(void)
{
    Operand *op = operand_alloc(OP_LABEL);
    if (op) {
        op->no = ++label_counter;
    }
    return op;
}

Operand *new_const(int v)
{
    Operand *op = operand_alloc(OP_CONST);
    if (op) {
        op->value = v;
    }
    return op;
}

Operand *new_var(const char *name)
{
    Operand *op = operand_alloc(OP_VAR);
    if (op) {
        op->name = dup_string(name);
    }
    return op;
}

Operand *new_func(const char *name)
{
    Operand *op = operand_alloc(OP_FUNC);
    if (op) {
        op->name = dup_string(name);
    }
    return op;
}

void emit(InterCode *code)
{
    if (!code) {
        return;
    }
    list_add_tail(&code->list, &ir_list);
}

/* ---- InterCode factories ---- */

static InterCode *code_alloc(IRKind kind)
{
    InterCode *code = (InterCode *)malloc(sizeof(InterCode));
    if (!code) {
        return NULL;
    }
    code->kind = kind;
    code->result = NULL;
    code->op1 = NULL;
    code->op2 = NULL;
    code->relop[0] = '\0';
    code->size = 0;
    init_list_head(&code->list);
    return code;
}

InterCode *make_ir_label(Operand *label)
{
    InterCode *c = code_alloc(IR_LABEL);
    if (c) {
        c->result = label;
    }
    return c;
}

InterCode *make_ir_function(Operand *func)
{
    InterCode *c = code_alloc(IR_FUNCTION);
    if (c) {
        c->result = func;
    }
    return c;
}

InterCode *make_ir_assign(Operand *result, Operand *src)
{
    InterCode *c = code_alloc(IR_ASSIGN);
    if (c) {
        c->result = result;
        c->op1 = src;
    }
    return c;
}

InterCode *make_ir_binop(IRKind kind, Operand *result, Operand *op1, Operand *op2)
{
    InterCode *c = code_alloc(kind);
    if (c) {
        c->result = result;
        c->op1 = op1;
        c->op2 = op2;
    }
    return c;
}

InterCode *make_ir_addr(Operand *result, Operand *src)
{
    InterCode *c = code_alloc(IR_ADDR);
    if (c) {
        c->result = result;
        c->op1 = src;
    }
    return c;
}

InterCode *make_ir_load(Operand *result, Operand *src)
{
    InterCode *c = code_alloc(IR_LOAD);
    if (c) {
        c->result = result;
        c->op1 = src;
    }
    return c;
}

InterCode *make_ir_store(Operand *dst, Operand *src)
{
    InterCode *c = code_alloc(IR_STORE);
    if (c) {
        c->result = dst;
        c->op1 = src;
    }
    return c;
}

InterCode *make_ir_goto(Operand *label)
{
    InterCode *c = code_alloc(IR_GOTO);
    if (c)
        c->op1 = label;
    return c;
}

InterCode *make_ir_if(Operand *op1, const char *relop, Operand *op2, Operand *label)
{
    InterCode *c = code_alloc(IR_IF);
    if (c) {
        c->op1 = op1;
        if (relop) {
            strncpy(c->relop, relop, 3);
        }
        c->op2 = op2;
        c->result = label;
    }
    return c;
}

InterCode *make_ir_return(Operand *val)
{
    InterCode *c = code_alloc(IR_RETURN);
    if (c) {
        c->op1 = val;
    }
    return c;
}

InterCode *make_ir_dec(Operand *var, int size)
{
    InterCode *c = code_alloc(IR_DEC);
    if (c) {
        c->op1 = var;
        c->size = size;
    }
    return c;
}

InterCode *make_ir_arg(Operand *arg)
{
    InterCode *c = code_alloc(IR_ARG);
    if (c) {
        c->op1 = arg;
    }
    return c;
}

InterCode *make_ir_call(Operand *result, Operand *func)
{
    InterCode *c = code_alloc(IR_CALL);
    if (c) {
        c->result = result;
        c->op1 = func;
    }
    return c;
}

InterCode *make_ir_param(Operand *param)
{
    InterCode *c = code_alloc(IR_PARAM);
    if (c) {
        c->op1 = param;
    }
    return c;
}

InterCode *make_ir_read(Operand *var)
{
    InterCode *c = code_alloc(IR_READ);
    if (c) {
        c->op1 = var;
    }
    return c;
}

InterCode *make_ir_write(Operand *var)
{
    InterCode *c = code_alloc(IR_WRITE);
    if (c) {
        c->op1 = var;
    }
    return c;
}

/* ---- operand printer helpers ---- */

static void print_operand(FILE *out, const Operand *op)
{
    if (!op) {
        fprintf(out, "(null)");
        return;
    }
    switch (op->kind) {
    case OP_VAR:
        fprintf(out, "%s", op->name ? op->name : "(anon)");
        break;
    case OP_TEMP:
        fprintf(out, "t%d", op->no);
        break;
    case OP_CONST:
        fprintf(out, "#%d", op->value);
        break;
    case OP_LABEL:
        fprintf(out, "label%d", op->no);
        break;
    case OP_FUNC:
        fprintf(out, "%s", op->name ? op->name : "(anon)");
        break;
    }
}

static void print_operand_arg(FILE *out, const Operand *op)
{
    /* For ARG: variables printed as-is, constants as #v, vars prefixed with & */
    if (!op) {
        fprintf(out, "(null)");
        return;
    }
    switch (op->kind) {
    case OP_VAR:
        fprintf(out, "%s", op->name ? op->name : "(anon)");
        break;
    case OP_TEMP:
        fprintf(out, "t%d", op->no);
        break;
    case OP_CONST:
        fprintf(out, "#%d", op->value);
        break;
    case OP_LABEL:
        fprintf(out, "label%d", op->no);
        break;
    case OP_FUNC:
        fprintf(out, "%s", op->name ? op->name : "(anon)");
        break;
    }
}

static void print_operand_addr(FILE *out, const Operand *op)
{
    /* For ADDR: print '&' prefix */
    fprintf(out, "&");
    print_operand(out, op);
}

static void print_operand_deref(FILE *out, const Operand *op)
{
    /* For LOAD/STORE: print '*' prefix */
    fprintf(out, "*");
    print_operand(out, op);
}

static const char *relop_to_str(const char relop[4])
{
    if (strcmp(relop, "==") == 0)
        return "==";
    if (strcmp(relop, "!=") == 0)
        return "!=";
    if (strcmp(relop, "<") == 0)
        return "<";
    if (strcmp(relop, ">") == 0)
        return ">";
    if (strcmp(relop, "<=") == 0)
        return "<=";
    if (strcmp(relop, ">=") == 0)
        return ">=";
    return relop;
}

/* ---- main printer ---- */

void ir_print(FILE *out)
{
    InterCode *code;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {

        case IR_LABEL:
            fprintf(out, "LABEL ");
            print_operand(out, code->result);
            fprintf(out, " :\n");
            break;

        case IR_FUNCTION:
            fprintf(out, "FUNCTION ");
            print_operand(out, code->result);
            fprintf(out, " :\n");
            break;

        case IR_PARAM:
            fprintf(out, "PARAM ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_ASSIGN:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_ADD:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, " + ");
            print_operand(out, code->op2);
            fprintf(out, "\n");
            break;

        case IR_SUB:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, " - ");
            print_operand(out, code->op2);
            fprintf(out, "\n");
            break;

        case IR_MUL:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, " * ");
            print_operand(out, code->op2);
            fprintf(out, "\n");
            break;

        case IR_DIV:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, " / ");
            print_operand(out, code->op2);
            fprintf(out, "\n");
            break;

        case IR_ADDR:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand_addr(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_LOAD:
            print_operand(out, code->result);
            fprintf(out, " := ");
            print_operand_deref(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_STORE:
            print_operand_deref(out, code->result);
            fprintf(out, " := ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_GOTO:
            fprintf(out, "GOTO ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_IF: {
            const char *rel = relop_to_str(code->relop);
            fprintf(out, "IF ");
            print_operand(out, code->op1);
            fprintf(out, " %s ", rel);
            print_operand(out, code->op2);
            fprintf(out, " GOTO ");
            print_operand(out, code->result);
            fprintf(out, "\n");
            break;
        }

        case IR_RETURN:
            fprintf(out, "RETURN ");
            if (code->op1)
                print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_DEC:
            fprintf(out, "DEC ");
            print_operand(out, code->op1);
            fprintf(out, " %d\n", code->size);
            break;

        case IR_ARG:
            fprintf(out, "ARG ");
            print_operand_arg(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_CALL:
            print_operand(out, code->result);
            fprintf(out, " := CALL ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_READ:
            fprintf(out, "READ ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;

        case IR_WRITE:
            fprintf(out, "WRITE ");
            print_operand(out, code->op1);
            fprintf(out, "\n");
            break;
        }
    }
}
