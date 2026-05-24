#include "codegen.h"
#include "ir.h"
#include "symbol.h"
#include "type.h"
#include "util.h"
#include <stdio.h>

// 将操作数 op 的值加载到寄存器 $t{reg_no} 中
static void emit_load_src(FILE *out, const Operand *op, int reg_no)
{
    switch (op->kind) {
    case OP_CONST:
        fprintf(out, "  li $t%d, %d\n", reg_no, op->value);
        break;
    case OP_TEMP:
        fprintf(out, "  move $t%d, $t%d\n", reg_no, op->no);
        break;
    case OP_VAR:
        fprintf(out, "  lw $t%d, %s\n", reg_no, op->name);
        break;
    case OP_LABEL:
        fprintf(out, "  la $t%d, label%d\n", reg_no, op->no);
        break;
    case OP_FUNC:
        fprintf(out, " la $t%d, %s\n", reg_no, op->name);
        break;
    }
}

// 将寄存器 $t{reg_no} 的值存储到操作数 op 的位置
static void emit_store_dst(FILE *out, const Operand *op, int reg_no)
{
    switch (op->kind) {
    case OP_TEMP:
        fprintf(out, "  move $t%d, $t%d\n", op->no, reg_no);
        break;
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

// 将 IF a relop b GOTO labelN 翻译为条件分支指令 a->t8 b->t9 t7中转
static void emit_relop_branch(FILE *out, const Operand *a, const char *relop, const Operand *b, const Operand *label)
{
    emit_load_src(out, a, 8);
    emit_load_src(out, b, 9);

    if (strcmp(relop, "==") == 0) {
        fprintf(out, "  beq $t8, $t9, label%d\n", label->no);
    } else if (strcmp(relop, "!=") == 0) {
        fprintf(out, "  bne $t8, $t9, label%d\n", label->no);
    } else if (strcmp(relop, "<") == 0) {
        fprintf(out, "  slt $t7, $t8, $t9\n");
        fprintf(out, "  bne $t7, $zero, label%d\n", label->no);
    } else if (strcmp(relop, ">") == 0) {
        fprintf(out, "  slt $t7, $t9, $t8\n");
        fprintf(out, "  bne $t7, $zero, label%d\n", label->no);
    } else if (strcmp(relop, "<=") == 0) {
        fprintf(out, "  slt $t7, $t9, $t8\n");
        fprintf(out, "  beq $t7, $zero, label%d\n", label->no);
    } else if (strcmp(relop, ">=") == 0) {
        fprintf(out, "  slt $t7, $t8, $t9\n");
        fprintf(out, "  beq $t7, $zero, label%d\n", label->no);
    }
}

// 收集 IR 中所有唯一的 VAR 操作数名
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

            // 去重
            int found = 0;
            for (int j = 0; j < n; j++) {
                if (strcmp(names[j], op->name) == 0) {
                    found = 1;
                    break;
                }
            }
            if (found) {
                continue;
            }

            // 扩容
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

// .data 段：为所有变量分配空间 标量(.word 0) / 数组(.space size)，size 通过查符号表获取 后续会删除
static void emit_data_section(FILE *out)
{
    fprintf(out, ".data\n");
    int count;
    char **var_names = collect_var_names(&count);
    for (int i = 0; i < count; i++) {
        char *var_name = var_names[i];
        Symbol *sym = symbol_lookup(var_name);

        if (sym != NULL && sym->type != NULL && sym->type->kind == TYPE_ARRAY) {
            int size = type_size(sym->type);
            fprintf(out, "%s: .space %d\n", var_name, size);
        } else {
            fprintf(out, "%s: .word 0\n", var_name);
        }
    }
    free(var_names);
}

/* ================================================================
 *  .text 段：逐条 IR → MIPS32 指令
 *
 *  第一阶段 - 已实现:
 *    LABEL, ASSIGN, ADD, SUB, MUL, DIV, ADDR, LOAD, STORE,
 *    GOTO, IF, READ, WRITE
 *
 *  第一阶段 - 暂跳过:
 *    FUNCTION (只输出标签), PARAM, DEC, ARG, CALL, RETURN
 * ================================================================ */
static void emit_text(FILE *out)
{
    InterCode *code;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {
        case IR_LABEL:
            // LABEL labelN : → labelN:
            fprintf(out, "label%d:\n", code->result->no);
            break;
        case IR_ASSIGN: {
            // x := y
            if (code->result->kind == OP_TEMP) {
                emit_load_src(out, code->op1, code->result->no);
            } else {
                emit_load_src(out, code->op1, 8);
                emit_store_dst(out, code->result, 8);
            }
            break;
        }
        case IR_ADD:
        case IR_SUB:
        case IR_MUL: {
            // x := y op z
            int dst = (code->result->kind == OP_TEMP) ? code->result->no : 8;
            emit_load_src(out, code->op1, dst); // y → $t{dst}
            emit_load_src(out, code->op2, 9);   // z → $t9

            const char *op_str = (code->kind == IR_ADD) ? "add" : ((code->kind == IR_SUB) ? "sub" : "mul");
            fprintf(out, "  %s $t%d, $t%d, $t9\n", op_str, dst, dst);

            if (code->result->kind == OP_VAR) {
                emit_store_dst(out, code->result, dst);
            }
            break;
        }
        case IR_DIV: {
            // x := y / z
            int dst = (code->result->kind == OP_TEMP) ? code->result->no : 8;
            emit_load_src(out, code->op1, dst); // y → $t{dst}
            emit_load_src(out, code->op2, 9);   // z → $t9

            fprintf(out, "  div $t%d, $t9\n", dst);
            fprintf(out, "  mflo $t%d\n", dst);

            if (code->result->kind == OP_VAR) {
                emit_store_dst(out, code->result, dst);
            }
            break;
        }
        case IR_ADDR:
            // x := &y
            if (code->result->kind == OP_TEMP) {
                fprintf(out, "  la $t%d, %s\n", code->result->no, code->op1->name);
            } else {
                fprintf(out, "  la $t8, %s\n", code->op1->name);
                fprintf(out, "  sw $t8, %s\n", code->result->name);
            }
            break;
        case IR_LOAD:
            // x := *y
            emit_load_src(out, code->op1, 8);
            fprintf(out, "  lw $t9, 0($t8)\n");
            emit_store_dst(out, code->result, 9);
            break;
        case IR_STORE:
            // *x := y
            emit_load_src(out, code->op1, 9);
            emit_load_src(out, code->result, 8);
            fprintf(out, "  sw $t9, 0($t8)\n");
            break;
        case IR_GOTO:
            // GOTO labelN
            fprintf(out, "  j label%d\n", code->op1->no);
            break;
        case IR_IF:
            // IF a relop b GOTO labelN
            emit_relop_branch(out, code->op1, code->relop, code->op2, code->result);
            break;
        case IR_READ:
            // READ x
            // TODO: syscall 5, 然后存入 x
            break;

        case IR_WRITE:
            // WRITE x
            // TODO: 加载 x 到 $a0, syscall 1, 可选打印换行
            break;

            /* ---- 第一阶段跳过 ---- */

        case IR_FUNCTION:
            // TODO: 只输出标签 "func_name:"
            fprintf(out, "%s:\n", code->result->name);
            break;

        case IR_PARAM:
            /* 第一阶段跳过 */
            break;

        case IR_DEC:
            /* 第一阶段跳过 */
            break;

        case IR_ARG:
            /* 第一阶段跳过 */
            break;

        case IR_CALL:
            /* 第一阶段跳过 */
            break;

        case IR_RETURN:
            // 第一阶段：程序退出
            fprintf(out, "  li $v0, 10\n");
            fprintf(out, "  syscall\n");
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
