#include "optimize.h"

#include <stdlib.h>
#include <string.h>

#include "ir.h"

/* 常量未知哨兵值（benchmark 程序常量不会达到此量级） */
#define UNKNOWN 0x40000000

/* ---- 操作数辅助 ---- */

static int max_temp_no(void)
{
    int max = 0;
    InterCode *code;
    Operand *ops[3];

    list_for_each_entry(code, &ir_list, list)
    {
        ops[0] = code->result;
        ops[1] = code->op1;
        ops[2] = code->op2;
        for (int i = 0; i < 3; i++) {
            if (ops[i] && ops[i]->kind == OP_TEMP && ops[i]->no > max)
                max = ops[i]->no;
        }
    }
    return max;
}

/* 操作数的常量值：OP_CONST 取 value，OP_TEMP 查 cmap，其余未知 */
static int op_const(const int *cmap, const Operand *op)
{
    if (!op)
        return UNKNOWN;
    if (op->kind == OP_CONST)
        return op->value;
    if (op->kind == OP_TEMP)
        return cmap[op->no];
    return UNKNOWN;
}

static int same_operand(const Operand *a, const Operand *b)
{
    if (!a || !b || a->kind != b->kind)
        return 0;
    switch (a->kind) {
    case OP_TEMP:
        return a->no == b->no;
    case OP_VAR:
        return strcmp(a->name, b->name) == 0;
    default:
        return 0;
    }
}

/* 指令是否重定义了操作数 v。
 * 注意：IR_STORE 的 result 是「被写的地址」（读），不是写目标；
 * 它可能改写任意变量（保守），但不写 result 这个地址 temp 本身。
 */
static int defines(const InterCode *code, const Operand *v)
{
    if (code->kind == IR_STORE)
        return v->kind == OP_VAR;
    return same_operand(code->result, v);
}

static int op_is_temp(const Operand *op, int tno)
{
    return op && op->kind == OP_TEMP && op->no == tno;
}

static void replace_temp(InterCode *code, int tno, Operand *v)
{
    if (op_is_temp(code->op1, tno))
        code->op1 = v;
    if (op_is_temp(code->op2, tno))
        code->op2 = v;
    /* IR_STORE 的 result 是地址（被读），同样需要替换 */
    if (code->kind == IR_STORE && op_is_temp(code->result, tno))
        code->result = v;
}

/* 把指令改写为纯赋值 r := src（kind 改为 IR_ASSIGN） */
static void rewrite_as_assign(InterCode *code, Operand *src)
{
    code->kind = IR_ASSIGN;
    code->op1 = src;
    code->op2 = NULL;
}

static int fold_binop(IRKind kind, int a, int b)
{
    switch (kind) {
    case IR_ADD:
        return a + b;
    case IR_SUB:
        return a - b;
    case IR_MUL:
        return a * b;
    case IR_DIV:
        return b == 0 ? 0 : a / b;
    default:
        return 0;
    }
}

/* ---- Pass 1: 常量折叠与传播 ---- */

static void constant_folding(void)
{
    int max_t = max_temp_no();
    int *cmap = malloc((size_t)(max_t + 1) * sizeof(int));
    InterCode *code;

    for (int i = 0; i <= max_t; i++)
        cmap[i] = UNKNOWN;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {
        case IR_ASSIGN:
            if (code->result && code->result->kind == OP_TEMP)
                cmap[code->result->no] = op_const(cmap, code->op1);
            break;

        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_DIV: {
            if (!code->result)
                break;
            int a = op_const(cmap, code->op1);
            int b = op_const(cmap, code->op2);
            if (code->result->kind == OP_TEMP)
                cmap[code->result->no] = UNKNOWN;

            if (a != UNKNOWN && b != UNKNOWN && !(code->kind == IR_DIV && b == 0)) {
                /* 常量折叠 */
                int r = fold_binop(code->kind, a, b);
                rewrite_as_assign(code, new_const(r));
                if (code->result->kind == OP_TEMP)
                    cmap[code->result->no] = r;
            } else {
                /* 代数化简 */
                Operand *src = NULL;
                switch (code->kind) {
                case IR_ADD:
                    if (a == 0)
                        src = code->op2;
                    else if (b == 0)
                        src = code->op1;
                    break;
                case IR_SUB:
                    if (b == 0)
                        src = code->op1;
                    break;
                case IR_MUL:
                    if (a == 0 || b == 0)
                        src = new_const(0);
                    else if (a == 1)
                        src = code->op2;
                    else if (b == 1)
                        src = code->op1;
                    break;
                case IR_DIV:
                    if (b == 1)
                        src = code->op1;
                    break;
                default:
                    break;
                }
                if (src) {
                    rewrite_as_assign(code, src);
                    if (code->result->kind == OP_TEMP)
                        cmap[code->result->no] = op_const(cmap, code->op1);
                }
            }
            break;
        }
        default:
            break;
        }
    }

    free(cmap);
}

/* ---- 使用计数 ---- */

static void count_uses(int *uses)
{
    InterCode *code;
    list_for_each_entry(code, &ir_list, list)
    {
        if (code->op1 && code->op1->kind == OP_TEMP)
            uses[code->op1->no]++;
        if (code->op2 && code->op2->kind == OP_TEMP)
            uses[code->op2->no]++;
        /* IR_STORE 的 result 是地址（被读），需计入使用次数 */
        if (code->kind == IR_STORE && code->result && code->result->kind == OP_TEMP)
            uses[code->result->no]++;
    }
}

/* ---- Pass 2: 复写传播 ---- */

static void copy_propagation(void)
{
    int max_t = max_temp_no();
    int *uses = calloc((size_t)(max_t + 1), sizeof(int));
    InterCode *code, *q;

    count_uses(uses);

    list_for_each_entry_safe(code, q, &ir_list, list)
    {
        Operand *t, *v;
        struct list_head *p;
        int replaced = 0;

        if (code->kind != IR_ASSIGN)
            continue;
        t = code->result;
        v = code->op1;
        if (!t || t->kind != OP_TEMP)
            continue;
        if (!v || (v->kind != OP_VAR && v->kind != OP_TEMP))
            continue;
        if (v->kind == OP_TEMP && v->no == t->no)
            continue; /* 自复制 */
        if (uses[t->no] != 1)
            continue; /* 只处理恰好被使用一次的情况 */

        /* 向后找唯一使用点，途中若 v 被重定义则放弃 */
        p = code->list.next;
        while (p != &ir_list) {
            InterCode *scan = list_entry(p, InterCode, list);
            if (defines(scan, v))
                break;
            if (op_is_temp(scan->op1, t->no) || op_is_temp(scan->op2, t->no) ||
                (scan->kind == IR_STORE && op_is_temp(scan->result, t->no))) {
                replace_temp(scan, t->no, v);
                replaced = 1;
                break;
            }
            p = p->next;
        }

        if (replaced) {
            list_delete_entry(&code->list);
            free(code);
        }
    }

    free(uses);
}

/* ---- Pass 3: 死代码消除 ---- */

static int is_dead_pure(const InterCode *code, const int *uses)
{
    switch (code->kind) {
    case IR_ASSIGN:
    case IR_ADD:
    case IR_SUB:
    case IR_MUL:
    case IR_DIV:
    case IR_ADDR:
    case IR_LOAD:
        break;
    default:
        return 0;
    }
    if (!code->result || code->result->kind != OP_TEMP)
        return 0;
    return uses[code->result->no] == 0;
}

static void dead_code_elimination(void)
{
    int max_t = max_temp_no();
    int *uses = malloc((size_t)(max_t + 1) * sizeof(int));
    int changed = 1;

    while (changed) {
        InterCode *code, *q;
        changed = 0;
        memset(uses, 0, (size_t)(max_t + 1) * sizeof(int));
        count_uses(uses);

        list_for_each_entry_safe(code, q, &ir_list, list)
        {
            if (is_dead_pure(code, uses)) {
                list_delete_entry(&code->list);
                free(code);
                changed = 1;
            }
        }
    }

    free(uses);
}

/* ---- 入口 ---- */

void optimize_ir(void)
{
    /* 多轮迭代直到收敛（固定轮次已足够，各 Pass 内部也各自迭代） */
    for (int iter = 0; iter < 4; iter++) {
        constant_folding();
        copy_propagation();
        dead_code_elimination();
    }
}
