#include "codegen.h"
#include "ir.h"
#include "symbol.h"
#include "type.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

#define POOL_SIZE 8 // $t0 ~ $t7
#define MAX_TEMPS 1024

static int reg_to_temp[POOL_SIZE];      // 寄存器 → temp 编号
static int temp_to_reg[MAX_TEMPS];      // temp   → 寄存器编号
static int temp_to_spilloff[MAX_TEMPS]; // temp   → 栈偏移
static int round_robin;                 // 轮转指针
static int next_spill_off = 4;

static void emit_load_src(FILE *out, const Operand *op, int reg_no);
static void emit_store_dst(FILE *out, const Operand *op, int reg_no);

static void reset_allocator(void)
{
    memset(reg_to_temp, -1, sizeof(reg_to_temp));
    memset(temp_to_reg, -1, sizeof(temp_to_reg));
    memset(temp_to_spilloff, -1, sizeof(temp_to_spilloff));
    round_robin = 0;
    next_spill_off = 4;
}

static int alloc_reg(FILE *out, int temp_no)
{
    if (temp_to_reg[temp_no] != -1)
        return temp_to_reg[temp_no];

    for (int i = 0; i < POOL_SIZE; i++) {
        int r = (round_robin + i) % POOL_SIZE;
        if (reg_to_temp[r] == -1) {
            reg_to_temp[r] = temp_no;
            temp_to_reg[temp_no] = r;
            round_robin = (r + 1) % POOL_SIZE;
            return r;
        }
    }

    int r = round_robin;
    int old_temp = reg_to_temp[r];

    fprintf(out, "  sw $t%d, -%d($fp)\n", r, next_spill_off);
    temp_to_spilloff[old_temp] = next_spill_off;
    next_spill_off += 4;

    temp_to_reg[old_temp] = -1;
    reg_to_temp[r] = -1;

    reg_to_temp[r] = temp_no;
    temp_to_reg[temp_no] = r;
    round_robin = (r + 1) % POOL_SIZE;
    return r;
}

static void emit_load_src(FILE *out, const Operand *op, int reg_no)
{
    switch (op->kind) {
    case OP_CONST:
        fprintf(out, "  li $t%d, %d\n", reg_no, op->value);
        break;
    case OP_TEMP: {
        int r = temp_to_reg[op->no];
        if (r != -1) {
            if (r != reg_no) {
                fprintf(out, "  move $t%d, $t%d\n", reg_no, r);
            }
        } else {
            fprintf(out, "  lw $t%d, -%d($fp)\n", reg_no, temp_to_spilloff[op->no]);
        }
        break;
    }
    case OP_VAR:
        fprintf(out, "  lw $t%d, %s\n", reg_no, op->name);
        break;
    case OP_LABEL:
        fprintf(out, "  la $t%d, label%d\n", reg_no, op->no);
        break;
    case OP_FUNC:
        fprintf(out, "  la $t%d, %s\n", reg_no, op->name);
        break;
    }
}

static void emit_store_dst(FILE *out, const Operand *op, int reg_no)
{
    switch (op->kind) {
    case OP_TEMP: {
        int r = temp_to_reg[op->no];
        if (r == -1) {
            if (temp_to_spilloff[op->no] != -1) {
                fprintf(out, "  sw $t%d, -%d($fp)\n", reg_no, temp_to_spilloff[op->no]);
            } else {
                r = alloc_reg(out, op->no);
                if (r != reg_no) {
                    fprintf(out, "  move $t%d, $t%d\n", r, reg_no);
                }
            }
        } else {
            if (r != reg_no) {
                fprintf(out, "  move $t%d, $t%d\n", r, reg_no);
            }
        }
        break;
    }
    case OP_VAR:
        fprintf(out, "  sw $t%d, %s\n", reg_no, op->name);
        break;
    case OP_LABEL:
    case OP_FUNC:
    case OP_CONST:
        log(ERROR, "should not write label/func/const");
        break;
    }
}

static void emit_relop_branch(FILE *out, const Operand *a, const char *relop, const Operand *b, const Operand *label)
{
    // a → $t8,  b → $t9
    emit_load_src(out, a, 8);
    emit_load_src(out, b, 9);

    if (strcmp(relop, "==") == 0) {
        fprintf(out, "  beq $t8, $t9, label%d\n", label->no);
    } else if (strcmp(relop, "!=") == 0) {
        fprintf(out, "  bne $t8, $t9, label%d\n", label->no);
    } else if (strcmp(relop, "<") == 0) {
        fprintf(out, "  slt $t8, $t8, $t9\n");
        fprintf(out, "  bne $t8, $zero, label%d\n", label->no);
    } else if (strcmp(relop, ">") == 0) {
        fprintf(out, "  slt $t9, $t9, $t8\n");
        fprintf(out, "  bne $t9, $zero, label%d\n", label->no);
    } else if (strcmp(relop, "<=") == 0) {
        fprintf(out, "  slt $t9, $t9, $t8\n");
        fprintf(out, "  beq $t9, $zero, label%d\n", label->no);
    } else if (strcmp(relop, ">=") == 0) {
        fprintf(out, "  slt $t8, $t8, $t9\n");
        fprintf(out, "  beq $t8, $zero, label%d\n", label->no);
    }
}

/* ================================================================
 *  collect_var_names / emit_data_section  — 不变（Phase 3 会删除）
 * ================================================================ */
static char **collect_var_names(int *count)
{
    int cap = 64;
    char **names = malloc(cap * sizeof(char *));
    int n = 0;

    InterCode *code;
    list_for_each_entry(code, &ir_list, list)
    {
        Operand *ops[] = {code->result, code->op1, code->op2};
        for (int i = 0; i < 3; i++) {
            Operand *op = ops[i];
            if (!op || op->kind != OP_VAR || !op->name)
                continue;
            int found = 0;
            for (int j = 0; j < n; j++) {
                if (strcmp(names[j], op->name) == 0) {
                    found = 1;
                    break;
                }
            }
            if (found)
                continue;
            if (n >= cap) {
                cap *= 2;
                names = realloc(names, cap * sizeof(char *));
            }
            names[n++] = op->name;
        }
    }
    *count = n;
    return names;
}

static void emit_data_section(FILE *out)
{
    fprintf(out, ".data\n");
    int count;
    char **var_names = collect_var_names(&count);
    for (int i = 0; i < count; i++) {
        Symbol *sym = symbol_lookup(var_names[i]);
        if (sym && sym->type && sym->type->kind == TYPE_ARRAY)
            fprintf(out, "%s: .space %d\n", var_names[i], type_size(sym->type));
        else
            fprintf(out, "%s: .word 0\n", var_names[i]);
    }
    free(var_names);
}

static void emit_text(FILE *out)
{
    InterCode *code;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {

        case IR_LABEL:
            fprintf(out, "label%d:\n", code->result->no);
            break;

        case IR_GOTO:
            fprintf(out, "  j label%d\n", code->op1->no);
            break;

        case IR_IF:
            emit_relop_branch(out, code->op1, code->relop, code->op2, code->result);
            break;

        case IR_ASSIGN: {
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                emit_load_src(out, code->op1, dst);
            } else {
                emit_load_src(out, code->op1, 8);
                fprintf(out, "  sw $t8, %s\n", code->result->name);
            }
            break;
        }

        case IR_ADD:
        case IR_SUB:
        case IR_MUL: {
            int dst = (code->result->kind == OP_TEMP) ? alloc_reg(out, code->result->no) : 8;
            emit_load_src(out, code->op1, dst);
            emit_load_src(out, code->op2, 9);

            const char *op = (code->kind == IR_ADD) ? "add" : ((code->kind == IR_SUB) ? "sub" : "mul");
            fprintf(out, "  %s $t%d, $t%d, $t9\n", op, dst, dst);

            if (code->result->kind == OP_VAR) {
                fprintf(out, "  sw $t%d, %s\n", dst, code->result->name);
            }
            break;
        }

        case IR_DIV: {
            int dst = (code->result->kind == OP_TEMP) ? alloc_reg(out, code->result->no) : 8;
            emit_load_src(out, code->op1, dst);
            emit_load_src(out, code->op2, 9);

            fprintf(out, "  div $t%d, $t9\n", dst);
            fprintf(out, "  mflo $t%d\n", dst);

            if (code->result->kind == OP_VAR) {
                fprintf(out, "  sw $t%d, %s\n", dst, code->result->name);
            }
            break;
        }

        case IR_ADDR: {
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                fprintf(out, "  la $t%d, %s\n", dst, code->op1->name);
            } else {
                fprintf(out, "  la $t8, %s\n", code->op1->name);
                fprintf(out, "  sw $t8, %s\n", code->result->name);
            }
            break;
        }

        case IR_LOAD: {
            emit_load_src(out, code->op1, 8);
            fprintf(out, "  lw $t9, 0($t8)\n");
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                fprintf(out, "  move $t%d, $t9\n", dst);
            } else {
                fprintf(out, "  sw $t9, %s\n", code->result->name);
            }
            break;
        }

        case IR_STORE: {
            emit_load_src(out, code->op1, 9);
            emit_load_src(out, code->result, 8);
            fprintf(out, "  sw $t9, 0($t8)\n");
            break;
        }

            /* ---- 系统调用 ---- */

        case IR_READ:
            // TODO: syscall 5, 结果存入 operand
            //       （留到 Phase 3 改为调用预定义 read 函数）
            break;

        case IR_WRITE:
            // TODO: 加载 operand → $a0; syscall 1
            //       （留到 Phase 3 改为调用预定义 write 函数）
            break;

        case IR_FUNCTION:
            reset_allocator();
            fprintf(out, "%s:\n", code->result->name);
            fprintf(out, "  addiu $sp, $sp, -8\n");
            fprintf(out, "  sw $ra, 0($sp)\n");
            fprintf(out, "  sw $fp, 4($sp)\n");
            fprintf(out, "  move $fp, $sp\n");
            fprintf(out, "  addiu $sp, $sp, -256\n"); // 固定 64 个溢出槽
            break;

        case IR_RETURN:
            // epilogue: 恢复栈帧
            fprintf(out, "  move $sp, $fp\n");
            fprintf(out, "  lw $ra, 0($fp)\n");
            fprintf(out, "  lw $fp, 4($fp)\n");
            fprintf(out, "  addiu $sp, $sp, 8\n");
            // Phase 2: 程序退出；Phase 3 改为 jr $ra
            fprintf(out, "  li $v0, 10\n");
            fprintf(out, "  syscall\n");
            break;

            /* ---- 以下 Phase 3 才处理 ---- */

        case IR_PARAM:
            break;

        case IR_DEC:
            break;

        case IR_ARG:
            break;

        case IR_CALL:
            break;
        }
    }
}

void codegen_generate(FILE *out)
{
    emit_data_section(out);
    fprintf(out, "\n.text\n.globl main\n\n");
    emit_text(out);
}
