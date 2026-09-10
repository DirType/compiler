#include "cfg.h"

#include <stdio.h>
#include <stdlib.h>

#include "ir.h"

/* ---- 基本块结构 ---- */
typedef struct BB {
    int id;
    InterCode *start; /* 块内第一条指令 */
    InterCode *end;   /* 块内最后一条指令 */
    struct BB *next;
} BB;

/* ---- 把 IR 指令格式化为单行紧凑文本（供 DOT label 使用）---- */
static void op_str(char *buf, size_t n, const Operand *op)
{
    if (!op) {
        snprintf(buf, n, "(null)");
        return;
    }
    switch (op->kind) {
    case OP_VAR:
        snprintf(buf, n, "%s", op->name ? op->name : "(anon)");
        break;
    case OP_TEMP:
        snprintf(buf, n, "t%d", op->no);
        break;
    case OP_CONST:
        snprintf(buf, n, "#%d", op->value);
        break;
    case OP_LABEL:
        snprintf(buf, n, "label%d", op->no);
        break;
    case OP_FUNC:
        snprintf(buf, n, "%s", op->name ? op->name : "(anon)");
        break;
    }
}

static void ir_str(char *buf, size_t n, const InterCode *c)
{
    char r[64], a[64], b[64];

    op_str(r, sizeof r, c->result);
    op_str(a, sizeof a, c->op1);
    op_str(b, sizeof b, c->op2);

    switch (c->kind) {
    case IR_LABEL:
        snprintf(buf, n, "LABEL %s :", r);
        break;
    case IR_FUNCTION:
        snprintf(buf, n, "FUNCTION %s :", r);
        break;
    case IR_ASSIGN:
        snprintf(buf, n, "%s := %s", r, a);
        break;
    case IR_ADD:
        snprintf(buf, n, "%s := %s + %s", r, a, b);
        break;
    case IR_SUB:
        snprintf(buf, n, "%s := %s - %s", r, a, b);
        break;
    case IR_MUL:
        snprintf(buf, n, "%s := %s * %s", r, a, b);
        break;
    case IR_DIV:
        snprintf(buf, n, "%s := %s / %s", r, a, b);
        break;
    case IR_ADDR:
        snprintf(buf, n, "%s := &%s", r, a);
        break;
    case IR_LOAD:
        snprintf(buf, n, "%s := *%s", r, a);
        break;
    case IR_STORE:
        snprintf(buf, n, "*%s := %s", r, a);
        break;
    case IR_GOTO:
        snprintf(buf, n, "GOTO %s", a);
        break;
    case IR_IF:
        snprintf(buf, n, "IF %s %s %s GOTO %s", a, c->relop, b, r);
        break;
    case IR_RETURN:
        snprintf(buf, n, "RETURN %s", c->op1 ? a : "");
        break;
    case IR_DEC:
        snprintf(buf, n, "DEC %s %d", a, c->size);
        break;
    case IR_ARG:
        snprintf(buf, n, "ARG %s", a);
        break;
    case IR_CALL:
        snprintf(buf, n, "%s := CALL %s", r, a);
        break;
    case IR_PARAM:
        snprintf(buf, n, "PARAM %s", a);
        break;
    case IR_READ:
        snprintf(buf, n, "READ %s", a);
        break;
    case IR_WRITE:
        snprintf(buf, n, "WRITE %s", a);
        break;
    default:
        snprintf(buf, n, "(unknown)");
    }
}

static void dot_escape(FILE *out, const char *s)
{
    for (; *s; s++) {
        switch (*s) {
        case '\\':
            fputs("\\\\", out);
            break;
        case '"':
            fputs("\\\"", out);
            break;
        default:
            fputc(*s, out);
        }
    }
}

/* ---- leader 判定 ---- */
static int is_leader(InterCode *prev, InterCode *cur, int is_first)
{
    if (is_first)
        return 1;
    if (cur->kind == IR_LABEL)
        return 1;
    if (prev && (prev->kind == IR_GOTO || prev->kind == IR_IF || prev->kind == IR_RETURN))
        return 1;
    return 0;
}

/* 找以 label_no 开头的块 */
static BB *find_label_block(BB *head, int label_no)
{
    BB *b;
    for (b = head; b; b = b->next) {
        if (b->start && b->start->kind == IR_LABEL &&
            b->start->result && b->start->result->kind == OP_LABEL &&
            b->start->result->no == label_no)
            return b;
    }
    return NULL;
}

static void free_blocks(BB *head)
{
    BB *tmp;
    while (head) {
        tmp = head;
        head = head->next;
        free(tmp);
    }
}

void cfg_dot(FILE *out)
{
    BB *head = NULL, *tail = NULL, *b, *tgt;
    InterCode *code, *prev = NULL;
    int is_first = 1, nblocks = 0;
    char buf[256];

    /* 1. 划分基本块 */
    list_for_each_entry(code, &ir_list, list)
    {
        if (is_leader(prev, code, is_first)) {
            BB *nb = calloc(1, sizeof(BB));
            nb->id = nblocks++;
            nb->start = nb->end = code;
            if (tail)
                tail->next = nb;
            else
                head = nb;
            tail = nb;
        } else {
            tail->end = code;
        }
        prev = code;
        is_first = 0;
    }

    if (!head) {
        fprintf(out, "digraph CFG {}\n");
        return;
    }

    /* 2. 输出节点 */
    fprintf(out, "digraph CFG {\n");
    fprintf(out, "  rankdir=TB;\n");
    fprintf(out, "  node [shape=box, fontname=\"monospace\"];\n");

    for (b = head; b; b = b->next) {
        fprintf(out, "  bb%d [label=\"BB%d\\l", b->id, b->id);
        for (code = b->start;; code = list_entry(code->list.next, InterCode, list)) {
            ir_str(buf, sizeof buf, code);
            dot_escape(out, buf);
            fprintf(out, "\\l");
            if (code == b->end)
                break;
        }
        fprintf(out, "\"];\n");
    }

    /* 3. 输出边 */
    for (b = head; b; b = b->next) {
        InterCode *last = b->end;
        BB *next = b->next;

        if (!last)
            continue;

        if (last->kind == IR_GOTO) {
            if (last->op1 && last->op1->kind == OP_LABEL &&
                (tgt = find_label_block(head, last->op1->no)))
                fprintf(out, "  bb%d -> bb%d;\n", b->id, tgt->id);
        } else if (last->kind == IR_IF) {
            if (last->result && last->result->kind == OP_LABEL &&
                (tgt = find_label_block(head, last->result->no)))
                fprintf(out, "  bb%d -> bb%d [label=\"true\"];\n", b->id, tgt->id);
            if (next)
                fprintf(out, "  bb%d -> bb%d [label=\"false\"];\n", b->id, next->id);
        } else if (last->kind == IR_RETURN) {
            /* 无出边 */
        } else if (next) {
            fprintf(out, "  bb%d -> bb%d;\n", b->id, next->id);
        }
    }

    fprintf(out, "}\n");

    free_blocks(head);
}
