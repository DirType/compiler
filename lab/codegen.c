#include "codegen.h"
#include "ir.h"
#include "list.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

#define MAX_VARS 2048
#define MAX_PARAMS 64
#define MAX_ARGS 64

/* ---- per-function frame ---- */
typedef struct {
    /* variable / temp table (unified, like reference) */
    int var_ids[MAX_VARS];     /* temp no (OP_TEMP) or -1 for named var */
    char *var_names[MAX_VARS]; /* NULL for temps, pointer for named vars */
    int var_offsets[MAX_VARS]; /* $fp-relative */
    int var_sizes[MAX_VARS];   /* bytes */
    int var_count;

    /* parameters (positive $fp offsets) */
    int param_count;
    char *param_names[MAX_PARAMS];
    int param_offsets[MAX_PARAMS];

    int stack_size; /* total bytes of locals + temps */
    int frame_size; /* 8 + stack_size */
} Frame;

static Frame frames[256];
static int frame_count;
static Frame *cur_frame;
static int cur_frame_idx;

// argument counter for IR_CALL
static int arg_count;

// forward declarations
static int get_var_offset(int temp_no, const char *var_name);
static void load_op(FILE *out, const Operand *op, const char *reg);
static void store_op(FILE *out, const char *reg, const Operand *op);
static const char *func_label(const char *name);

static void build_frames(void)
{
    InterCode *code;
    int in_func = 0;
    int total = 0; // size for current function

    frame_count = 0;
    memset(frames, 0, sizeof(frames));

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {

        case IR_FUNCTION:
            // finalise previous function
            if (in_func && cur_frame) {
                total = (total + 7) & ~7; /* 8-byte align */
                cur_frame->stack_size = total;
                cur_frame->frame_size = 8 + total;
            }
            // start new frame
            if (frame_count >= 256) {
                log(ERROR, "too many functions");
                return;
            }
            cur_frame = &frames[frame_count++];
            memset(cur_frame, 0, sizeof(Frame));
            total = 0;
            in_func = 1;
            break;

        case IR_PARAM:
            if (cur_frame && code->op1 && code->op1->name) {
                int k = cur_frame->param_count;
                if (k < MAX_PARAMS) {
                    cur_frame->param_names[k] = code->op1->name;
                    cur_frame->param_count++;
                }
            }
            break;

        case IR_DEC: {
            if (!cur_frame || !code->op1 || !code->op1->name)
                break;
            int sz = code->size;
            if (sz <= 0)
                sz = 4;
            sz = (sz + 3) & ~3;
            // check if already seen as implicit ref
            int found = 0;
            for (int i = 0; i < cur_frame->var_count; i++) {
                if (cur_frame->var_names[i] && strcmp(cur_frame->var_names[i], code->op1->name) == 0) {
                    total += sz - cur_frame->var_sizes[i];
                    cur_frame->var_sizes[i] = sz;
                    found = 1;
                    break;
                }
            }
            if (!found && cur_frame->var_count < MAX_VARS) {
                int i = cur_frame->var_count++;
                cur_frame->var_ids[i] = -1;
                cur_frame->var_names[i] = code->op1->name;
                cur_frame->var_sizes[i] = sz;
                total += sz;
            }
            break;
        }

        default: {
            /* scan operands for implicit variables and temps */
            Operand *ops[3];
            int n_ops = 0;
            switch (code->kind) {
            case IR_ASSIGN:
                ops[0] = code->result;
                ops[1] = code->op1;
                n_ops = 2;
                break;
            case IR_ADD:
            case IR_SUB:
            case IR_MUL:
            case IR_DIV:
                ops[0] = code->result;
                ops[1] = code->op1;
                ops[2] = code->op2;
                n_ops = 3;
                break;
            case IR_ADDR:
                ops[0] = code->result;
                ops[1] = code->op1;
                n_ops = 2;
                break;
            case IR_LOAD:
                ops[0] = code->result;
                ops[1] = code->op1;
                n_ops = 2;
                break;
            case IR_STORE:
                ops[0] = code->result;
                ops[1] = code->op1;
                n_ops = 2;
                break;
            case IR_IF:
                ops[0] = code->op1;
                ops[1] = code->op2;
                n_ops = 2;
                break;
            case IR_RETURN:
                if (code->op1) {
                    ops[0] = code->op1;
                    n_ops = 1;
                }
                break;
            case IR_ARG:
                ops[0] = code->op1;
                n_ops = 1;
                break;
            case IR_CALL:
                ops[0] = code->result;
                n_ops = 1;
                break;
            case IR_READ:
                ops[0] = code->op1;
                n_ops = 1;
                break;
            case IR_WRITE:
                ops[0] = code->op1;
                n_ops = 1;
                break;
            default:
                break;
            }
            if (!cur_frame)
                break;
            for (int j = 0; j < n_ops; j++) {
                Operand *op = ops[j];
                if (!op) {
                    continue;
                }
                if (op->kind == OP_TEMP) {
                    int found = 0;
                    for (int i = 0; i < cur_frame->var_count; i++) {
                        if (cur_frame->var_ids[i] == op->no &&
                            !cur_frame->var_names[i]) {
                            found = 1;
                            break;
                        }
                    }
                    if (!found && cur_frame->var_count < MAX_VARS) {
                        int i = cur_frame->var_count++;
                        cur_frame->var_ids[i] = op->no;
                        cur_frame->var_names[i] = NULL;
                        cur_frame->var_sizes[i] = 4;
                        total += 4;
                    }
                } else if (op->kind == OP_VAR && op->name) {
                    int found = 0;
                    for (int i = 0; i < cur_frame->var_count; i++) {
                        if (cur_frame->var_names[i] && strcmp(cur_frame->var_names[i], op->name) == 0) {
                            found = 1;
                            break;
                        }
                    }
                    if (!found && cur_frame->var_count < MAX_VARS) {
                        int i = cur_frame->var_count++;
                        cur_frame->var_ids[i] = -1;
                        cur_frame->var_names[i] = op->name;
                        cur_frame->var_sizes[i] = 4;
                        total += 4;
                    }
                }
            }
            break;
        }
        }
    }

    // finalise last function
    if (in_func && cur_frame) {
        total = (total + 7) & ~7;
        cur_frame->stack_size = total;
        cur_frame->frame_size = 8 + total;
    }

    // assign offsets (lowest address = element 0 for arrays) =
    for (int f = 0; f < frame_count; f++) {
        Frame *fr = &frames[f];
        int off = 0;
        for (int i = 0; i < fr->var_count; i++) {
            off += fr->var_sizes[i];
            fr->var_offsets[i] = -off; /* $fp-relative */
        }

        // params: first param gets lowest positive offset
        int pc = fr->param_count;
        for (int i = 0; i < pc; i++) {
            fr->param_offsets[i] = 8 + 4 * i;
        }
    }
}

static int get_var_offset(int temp_no, const char *var_name)
{
    if (!cur_frame) {
        return 0;
    }

    if (var_name) {
        // named variable or param
        for (int i = 0; i < cur_frame->param_count; i++) {
            if (strcmp(cur_frame->param_names[i], var_name) == 0)
                return cur_frame->param_offsets[i];
        }
        for (int i = 0; i < cur_frame->var_count; i++) {
            if (cur_frame->var_names[i] &&
                strcmp(cur_frame->var_names[i], var_name) == 0)
                return cur_frame->var_offsets[i];
        }
    } else {
        // temp: search by temp number
        for (int i = 0; i < cur_frame->var_count; i++) {
            if (!cur_frame->var_names[i] && cur_frame->var_ids[i] == temp_no) {
                return cur_frame->var_offsets[i];
            }
        }
    }
    return 0;
}

static void load_op(FILE *out, const Operand *op, const char *reg)
{
    if (!op) {
        return;
    }
    switch (op->kind) {
    case OP_CONST:
        fprintf(out, "  li %s, %d\n", reg, op->value);
        break;
    case OP_TEMP: {
        int off = get_var_offset(op->no, NULL);
        fprintf(out, "  lw %s, %d($fp)\n", reg, off);
        break;
    }
    case OP_VAR: {
        int off = get_var_offset(-1, op->name);
        fprintf(out, "  lw %s, %d($fp)\n", reg, off);
        break;
    }
    case OP_LABEL:
        fprintf(out, "  la %s, label%d\n", reg, op->no);
        break;
    case OP_FUNC:
        fprintf(out, "  la %s, %s\n", reg, func_label(op->name));
        break;
    }
}

static void store_op(FILE *out, const char *reg, const Operand *op)
{
    if (!op || op->kind == OP_CONST) {
        return;
    }

    int off;
    if (op->kind == OP_TEMP) {
        off = get_var_offset(op->no, NULL);
    } else {
        off = get_var_offset(-1, op->name);
    }

    fprintf(out, "  sw %s, %d($fp)\n", reg, off);
}

static const char *func_label(const char *name)
{
    static char buf[256];
    if (strcmp(name, "main") == 0 || strcmp(name, "read") == 0 || strcmp(name, "write") == 0) {
        return name;
    }
    snprintf(buf, sizeof(buf), "_%s", name);
    return buf;
}

static void emit_prologue(FILE *out)
{
    fprintf(out, ".data\n");
    fprintf(out, "_prompt: .asciiz \"Enter an integer:\"\n");
    fprintf(out, "_ret: .asciiz \"\\n\"\n");
    fprintf(out, ".globl main\n");
    fprintf(out, ".text\n");

    fprintf(out, "\nread:\n");
    fprintf(out, "  li $v0, 4\n");
    fprintf(out, "  la $a0, _prompt\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  li $v0, 5\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  jr $ra\n");

    fprintf(out, "\nwrite:\n");
    fprintf(out, "  li $v0, 1\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  li $v0, 4\n");
    fprintf(out, "  la $a0, _ret\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  move $v0, $0\n");
    fprintf(out, "  jr $ra\n\n");
}

static void emit_text(FILE *out)
{
    InterCode *code;

    cur_frame = NULL;
    cur_frame_idx = -1;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {

        case IR_LABEL:
            fprintf(out, "label%d:\n", code->result->no);
            break;

        case IR_GOTO:
            fprintf(out, "  j label%d\n", code->op1->no);
            break;

        case IR_IF: {
            load_op(out, code->op1, "$t0");
            load_op(out, code->op2, "$t1");
            const char *r = code->relop;
            int lbl = code->result->no;
            if (strcmp(r, "==") == 0) {
                fprintf(out, "  beq $t0, $t1, label%d\n", lbl);
            } else if (strcmp(r, "!=") == 0) {
                fprintf(out, "  bne $t0, $t1, label%d\n", lbl);
            } else if (strcmp(r, "<") == 0) {
                fprintf(out, "  blt $t0, $t1, label%d\n", lbl);
            } else if (strcmp(r, ">") == 0) {
                fprintf(out, "  bgt $t0, $t1, label%d\n", lbl);
            } else if (strcmp(r, "<=") == 0) {
                fprintf(out, "  ble $t0, $t1, label%d\n", lbl);
            } else if (strcmp(r, ">=") == 0) {
                fprintf(out, "  bge $t0, $t1, label%d\n", lbl);
            }
            break;
        }

        case IR_ASSIGN:
            load_op(out, code->op1, "$t0");
            store_op(out, "$t0", code->result);
            break;

        case IR_ADD:
        case IR_SUB:
        case IR_MUL:
        case IR_DIV: {
            load_op(out, code->op1, "$t0");
            load_op(out, code->op2, "$t1");
            if (code->kind == IR_DIV) {
                fprintf(out, "  div $t0, $t1\n");
                fprintf(out, "  mflo $t2\n");
            } else {
                const char *op_str = (code->kind == IR_ADD) ? "add" : ((code->kind == IR_SUB) ? "sub" : "mul");
                fprintf(out, "  %s $t2, $t0, $t1\n", op_str);
            }
            store_op(out, "$t2", code->result);
            break;
        }

        case IR_ADDR: {
            int off = get_var_offset(-1, code->op1->name);
            fprintf(out, "  addi $t0, $fp, %d\n", off);
            store_op(out, "$t0", code->result);
            break;
        }

        case IR_LOAD:
            load_op(out, code->op1, "$t0");
            fprintf(out, "  lw $t1, 0($t0)\n");
            store_op(out, "$t1", code->result);
            break;

        case IR_STORE:
            load_op(out, code->op1, "$t0");    // value
            load_op(out, code->result, "$t1"); // address
            fprintf(out, "  sw $t0, 0($t1)\n");
            break;

        case IR_FUNCTION: {
            cur_frame_idx++;
            if (cur_frame_idx < frame_count) {
                cur_frame = &frames[cur_frame_idx];
            }
            arg_count = 0;

            fprintf(out, "\n%s:\n", func_label(code->result->name));
            int fs = cur_frame->frame_size;
            fprintf(out, "  addi $sp, $sp, -%d\n", fs);
            fprintf(out, "  sw $ra, %d($sp)\n", fs - 4);
            fprintf(out, "  sw $fp, %d($sp)\n", fs - 8);
            fprintf(out, "  addi $fp, $sp, %d\n", fs - 8);
            break;
        }

        case IR_RETURN:
            if (code->op1) {
                load_op(out, code->op1, "$v0");
            }
            int fs = cur_frame->frame_size;
            fprintf(out, "  lw $ra, %d($sp)\n", fs - 4);
            fprintf(out, "  lw $fp, %d($sp)\n", fs - 8);
            fprintf(out, "  addi $sp, $sp, %d\n", fs);
            fprintf(out, "  jr $ra\n");
            break;

        case IR_PARAM:
        case IR_DEC:
            break;

        case IR_ARG:
            load_op(out, code->op1, "$t0");
            fprintf(out, "  addi $sp, $sp, -4\n");
            fprintf(out, "  sw $t0, 0($sp)\n");
            arg_count++;
            break;

        case IR_CALL:
            fprintf(out, "  jal %s\n", func_label(code->op1->name));
            if (arg_count > 0) {
                fprintf(out, "  addi $sp, $sp, %d\n", arg_count * 4);
                arg_count = 0;
            }
            store_op(out, "$v0", code->result);
            break;

        case IR_READ:
            fprintf(out, "  addi $sp, $sp, -4\n");
            fprintf(out, "  sw $ra, 0($sp)\n");
            fprintf(out, "  jal read\n");
            fprintf(out, "  lw $ra, 0($sp)\n");
            fprintf(out, "  addi $sp, $sp, 4\n");
            store_op(out, "$v0", code->op1);
            break;

        case IR_WRITE:
            load_op(out, code->op1, "$a0");
            fprintf(out, "  addi $sp, $sp, -4\n");
            fprintf(out, "  sw $ra, 0($sp)\n");
            fprintf(out, "  jal write\n");
            fprintf(out, "  lw $ra, 0($sp)\n");
            fprintf(out, "  addi $sp, $sp, 4\n");
            break;
        }
    }
}

void codegen_generate(FILE *out)
{
    build_frames();
    emit_prologue(out);
    emit_text(out);
}
