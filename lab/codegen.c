#include "codegen.h"
#include "ir.h"
#include "list.h"
#include "symbol.h"
#include "type.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

#define POOL_SIZE 8 // $t0 ~ $t7
#define MAX_TEMPS 2048
#define MAX_FRAMES 256
#define MAX_VARS 256
#define MAX_PARAMS 64

static int reg_to_temp[POOL_SIZE];
static int temp_to_reg[MAX_TEMPS];
static int temp_to_spilloff[MAX_TEMPS];
static int round_robin;
static int next_spill_off;

typedef struct {
    char name[64];

    // 参数（正值偏移: 8, 12, 16...）
    char *param_names[MAX_PARAMS];
    int param_offsets[MAX_PARAMS];
    int param_count;

    // 局部变量（负值偏移: -4, -8...）
    char *var_names[MAX_VARS];
    int var_offsets[MAX_VARS];
    int var_count;

    int var_area;   // 变量区结束偏移（溢出槽从这里开始）
    int local_size; // 变量区 + 溢出区总字节数（prologue 中用）
} FrameInfo;

static FrameInfo frames[MAX_FRAMES];
static int frame_count;
static FrameInfo *cur_frame; // 当前正在生成的函数帧

static void emit_load_src(FILE *out, const Operand *op, int reg_no);
static void emit_store_dst(FILE *out, const Operand *op, int reg_no);
static int find_var_offset(FrameInfo *f, const char *name);

static void reset_allocator(int start_spill_off)
{
    memset(reg_to_temp, -1, sizeof(reg_to_temp));
    memset(temp_to_reg, -1, sizeof(temp_to_reg));
    memset(temp_to_spilloff, -1, sizeof(temp_to_spilloff));
    round_robin = 0;
    next_spill_off = start_spill_off;
}

static int alloc_reg(FILE *out, int temp_no)
{
    (void)out; // write-through: no sw needed on spill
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

    temp_to_reg[old_temp] = -1;
    reg_to_temp[r] = -1;

    reg_to_temp[r] = temp_no;
    temp_to_reg[temp_no] = r;
    round_robin = (r + 1) % POOL_SIZE;
    return r;
}

static int find_var_offset(FrameInfo *f, const char *name)
{
    for (int i = 0; i < f->param_count; i++) {
        if (strcmp(f->param_names[i], name) == 0) {
            return f->param_offsets[i];
        }
    }
    for (int i = 0; i < f->var_count; i++) {
        if (strcmp(f->var_names[i], name) == 0) {
            return f->var_offsets[i];
        }
    }
    return 0;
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
    case OP_VAR: {
        int off = find_var_offset(cur_frame, op->name);
        fprintf(out, "  lw $t%d, %d($fp)\n", reg_no, off);
        break;
    }
    case OP_LABEL:
        fprintf(out, "  la $t%d, label%d\n", reg_no, op->no);
        break;
    case OP_FUNC:
        fprintf(out, "  la $t%d, %s%s\n", reg_no,
                strcmp(op->name, "main") == 0 ? "" : "_f_", op->name);
        break;
    }
}

static void emit_store_dst(FILE *out, const Operand *op, int reg_no)
{
    switch (op->kind) {
    case OP_TEMP: {
        // 1. ensure temp has a register
        int r = temp_to_reg[op->no];
        if (r == -1)
            r = alloc_reg(out, op->no);

        // 2. move value to the register (if source differs)
        if (r != reg_no)
            fprintf(out, "  move $t%d, $t%d\n", r, reg_no);

        // 3. ensure temp has a spill slot
        int off = temp_to_spilloff[op->no];
        if (off == -1) {
            off = next_spill_off;
            temp_to_spilloff[op->no] = off;
            next_spill_off += 4;
        }

        // 4. write-through to stack
        fprintf(out, "  sw $t%d, -%d($fp)\n", r, off);
        break;
    }
    case OP_VAR: {
        int off = find_var_offset(cur_frame, op->name);
        fprintf(out, "  sw $t%d, %d($fp)\n", reg_no, off);
        break;
    }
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

static FrameInfo *find_frame(const char *name)
{
    for (int i = 0; i < frame_count; i++) {
        if (strcmp(frames[i].name, name) == 0) {
            return &frames[i];
        }
    }
    return NULL;
}

static void build_frames(void)
{
    InterCode *code;
    int next_off = 4; // 局部变量从 -4($fp) 开始
    int in_function = 0;

    int temp_seen[MAX_TEMPS];
    memset(temp_seen, 0, sizeof(temp_seen));
    int unique_temps = 0;

    list_for_each_entry(code, &ir_list, list)
    {

        switch (code->kind) {

        case IR_FUNCTION:
            if (in_function && cur_frame) {
                cur_frame->var_area = next_off;
                cur_frame->local_size = next_off + unique_temps * 4 + POOL_SIZE * 4;
            }
            if (frame_count >= MAX_FRAMES) {
                log(ERROR, "too many functions (max %d)", MAX_FRAMES);
                return;
            }
            cur_frame = &frames[frame_count++];
            strncpy(cur_frame->name, code->result->name, sizeof(cur_frame->name) - 1);
            cur_frame->param_count = 0;
            cur_frame->var_count = 0;
            next_off = 4;
            unique_temps = 0;
            memset(temp_seen, 0, sizeof(temp_seen));
            in_function = 1;
            break;

        case IR_PARAM:
            if (cur_frame && code->op1 && code->op1->name) {
                int k = cur_frame->param_count;
                if (k < MAX_PARAMS) {
                    cur_frame->param_names[k] = code->op1->name;
                    cur_frame->param_offsets[k] = 8 + 4 * k;
                    cur_frame->param_count++;
                }
            }
            break;

        case IR_DEC:
            if (cur_frame && code->op1 && code->op1->name) {
                int k = cur_frame->var_count;
                if (k < MAX_VARS) {
                    int sz = code->size;
                    if (sz <= 0)
                        sz = 4;
                    sz = (sz + 3) & ~3;
                    next_off += sz;
                    cur_frame->var_names[k] = code->op1->name;
                    cur_frame->var_offsets[k] = -next_off; // 最低地址=第0元素
                    cur_frame->var_count++;
                }
            }
            break;

        default: {
            Operand *ops[] = {code->result, code->op1, code->op2};
            for (int i = 0; i < 3; i++) {
                Operand *op = ops[i];
                if (!cur_frame || !op)
                    continue;

                if (op->kind == OP_VAR && op->name) {
                    if (!find_var_offset(cur_frame, op->name)) {
                        int k = cur_frame->var_count;
                        if (k < MAX_VARS) {
                            next_off += 4;
                            cur_frame->var_names[k] = op->name;
                            cur_frame->var_offsets[k] = -next_off; // 最低地址
                            cur_frame->var_count++;
                        }
                    }
                }

                if (op->kind == OP_TEMP) {
                    if (!temp_seen[op->no]) {
                        temp_seen[op->no] = 1;
                        unique_temps++;
                    }
                }
            }
            break;
        }
        }
    }

    if (in_function && cur_frame) {
        cur_frame->var_area = next_off;
        cur_frame->local_size = next_off + unique_temps * 4 + POOL_SIZE * 4;
    }
}

static void emit_text(FILE *out)
{
    InterCode *code;

    list_for_each_entry(code, &ir_list, list)
    {
        switch (code->kind) {
        case IR_LABEL:
            fprintf(out, "label%d:\n", code->result->no);
            // 控制流汇合点: 清空寄存器映射，强制从栈加载 (write-through 保证栈值最新)
            for (int r = 0; r < POOL_SIZE; r++) {
                int t = reg_to_temp[r];
                if (t != -1) {
                    temp_to_reg[t] = -1;
                    reg_to_temp[r] = -1;
                }
            }
            break;

        case IR_GOTO:
            fprintf(out, "  j label%d\n", code->op1->no);
            break;

        case IR_IF:
            emit_relop_branch(out, code->op1, code->relop, code->op2, code->result);
            break;

        case IR_ASSIGN:
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                emit_load_src(out, code->op1, dst);
                emit_store_dst(out, code->result, dst);
            } else {
                emit_load_src(out, code->op1, 8);
                int off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $t8, %d($fp)\n", off);
            }
            break;

        case IR_ADD:
        case IR_SUB:
        case IR_MUL: {
            int dst = (code->result->kind == OP_TEMP) ? alloc_reg(out, code->result->no) : 8;
            emit_load_src(out, code->op1, dst);
            emit_load_src(out, code->op2, 9);

            const char *op = (code->kind == IR_ADD) ? "add" : ((code->kind == IR_SUB) ? "sub" : "mul");
            fprintf(out, "  %s $t%d, $t%d, $t9\n", op, dst, dst);
            if (code->result->kind == OP_TEMP) {
                emit_store_dst(out, code->result, dst);
            } else {
                int off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $t%d, %d($fp)\n", dst, off);
            }
            break;
        }

        case IR_DIV: {
            int dst = (code->result->kind == OP_TEMP) ? alloc_reg(out, code->result->no) : 8;
            emit_load_src(out, code->op1, dst);
            emit_load_src(out, code->op2, 9);
            fprintf(out, "  div $t%d, $t9\n", dst);
            fprintf(out, "  mflo $t%d\n", dst);
            if (code->result->kind == OP_TEMP) {
                emit_store_dst(out, code->result, dst);
            } else {
                int off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $t%d, %d($fp)\n", dst, off);
            }
            break;
        }

        case IR_ADDR: {
            int off = find_var_offset(cur_frame, code->op1->name);
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                fprintf(out, "  addiu $t%d, $fp, %d\n", dst, off);
                emit_store_dst(out, code->result, dst);
            } else {
                fprintf(out, "  addiu $t8, $fp, %d\n", off);
                int reg_off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $t8, %d($fp)\n", reg_off);
            }
            break;
        }

        case IR_LOAD: {
            emit_load_src(out, code->op1, 8);
            fprintf(out, "  lw $t9, 0($t8)\n");
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                fprintf(out, "  move $t%d, $t9\n", dst);
                emit_store_dst(out, code->result, dst);
            } else {
                int off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $t9, %d($fp)\n", off);
            }
            break;
        }

        case IR_STORE: {
            emit_load_src(out, code->op1, 9);
            emit_load_src(out, code->result, 8);
            fprintf(out, "  sw $t9, 0($t8)\n");
            break;
        }

        case IR_FUNCTION:
            cur_frame = find_frame(code->result->name);
            reset_allocator(cur_frame->var_area);
            fprintf(out, "%s%s:\n", strcmp(code->result->name, "main") == 0 ? "" : "_f_", code->result->name);
            fprintf(out, "  addiu $sp, $sp, -8\n");
            fprintf(out, "  sw $ra, 0($sp)\n");
            fprintf(out, "  sw $fp, 4($sp)\n");
            fprintf(out, "  move $fp, $sp\n");
            fprintf(out, "  addiu $sp, $sp, -%d\n", cur_frame->local_size);
            break;

        case IR_RETURN:
            if (code->op1) {
                emit_load_src(out, code->op1, 8);
                fprintf(out, "  move $v0, $t8\n");
            }
            if (cur_frame && strcmp(cur_frame->name, "main") == 0) {
                fprintf(out, "  li $v0, 10\n");
                fprintf(out, "  syscall\n");
            } else {
                fprintf(out, "  move $sp, $fp\n");
                fprintf(out, "  lw $ra, 0($fp)\n");
                fprintf(out, "  lw $fp, 4($fp)\n");
                fprintf(out, "  addiu $sp, $sp, 8\n");
                fprintf(out, "  jr $ra\n");
            }
            break;

        case IR_PARAM:
            // Pass 1 已记录偏移，Pass 2 不产生代码
            break;

        case IR_DEC:
            // Pass 1 已记录偏移，Pass 2 不产生代码
            break;

        case IR_ARG:
            // 不单独产生代码，由 IR_CALL 统一处理
            break;

        case IR_CALL: {
            // 1. collect ARGs backwards
            int argc = 0;
            Operand *args[16];
            InterCode *prev = list_entry(code->list.prev, InterCode, list);
            while (&prev->list != &ir_list && prev->kind == IR_ARG) {
                if (argc < 16) {
                    args[argc++] = prev->op1;
                }
                prev = list_entry(prev->list.prev, InterCode, list);
            }

            // 2. push args (reverse order for correct callee offsets)
            for (int i = argc - 1; i >= 0; i--) {
                emit_load_src(out, args[i], 8);
                fprintf(out, "  addiu $sp, $sp, -4\n");
                fprintf(out, "  sw $t8, 0($sp)\n");
            }

            // 3. jal  (no register save needed: write-through keeps stack up-to-date)
            fprintf(out, "  jal %s%s\n", strcmp(code->op1->name, "main") == 0 ? "" : "_f_", code->op1->name);

            // 4. pop args
            if (argc > 0) {
                fprintf(out, "  addiu $sp, $sp, %d\n", argc * 4);
            }

            // 5. invalidate register mappings ($t0-$t7 clobbered by callee)
            for (int r = 0; r < POOL_SIZE; r++) {
                int t = reg_to_temp[r];
                if (t != -1) {
                    temp_to_reg[t] = -1;
                    reg_to_temp[r] = -1;
                }
            }

            // 6. return value → result
            if (code->result->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->result->no);
                fprintf(out, "  move $t%d, $v0\n", dst);
                emit_store_dst(out, code->result, dst); // write-through
            } else {
                int off = find_var_offset(cur_frame, code->result->name);
                fprintf(out, "  sw $v0, %d($fp)\n", off);
            }
            break;
        }

        case IR_READ:
            fprintf(out, "  jal read\n");
            // invalidate — read may clobber $t registers
            for (int r = 0; r < POOL_SIZE; r++) {
                int t = reg_to_temp[r];
                if (t != -1) {
                    temp_to_reg[t] = -1;
                    reg_to_temp[r] = -1;
                }
            }
            if (code->op1->kind == OP_TEMP) {
                int dst = alloc_reg(out, code->op1->no);
                fprintf(out, "  move $t%d, $v0\n", dst);
                emit_store_dst(out, code->op1, dst);
            } else {
                int off = find_var_offset(cur_frame, code->op1->name);
                fprintf(out, "  sw $v0, %d($fp)\n", off);
            }
            break;

        case IR_WRITE:
            emit_load_src(out, code->op1, 8);
            fprintf(out, "  move $a0, $t8\n");
            fprintf(out, "  jal write\n");
            // invalidate — write may clobber $t registers
            for (int r = 0; r < POOL_SIZE; r++) {
                int t = reg_to_temp[r];
                if (t != -1) {
                    temp_to_reg[t] = -1;
                    reg_to_temp[r] = -1;
                }
            }
            break;
        }
    }
}

static void emit_data(FILE *out)
{
    fprintf(out, ".data\n");
    fprintf(out, "_prompt:  .asciiz \"Enter an integer:\"\n");
    fprintf(out, "_ret:  .asciiz \"\\n\" \n\n");
}

static void print_read(FILE *out)
{
    fprintf(out, "read:\n");
    fprintf(out, "  li $v0, 4\n");
    fprintf(out, "  la $a0, _prompt\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  li $v0, 5\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  jr $ra\n");
}

static void print_write(FILE *out)
{
    fprintf(out, "write:\n");
    fprintf(out, "  li $v0, 1\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  li $v0, 4\n");
    fprintf(out, "  la $a0, _ret\n");
    fprintf(out, "  syscall\n");
    fprintf(out, "  move $v0, $0\n");
    fprintf(out, "  jr $ra\n");
}

void codegen_generate(FILE *out)
{
    build_frames();
    emit_data(out);
    fprintf(out, ".globl main\n.text\n\n");
    print_read(out);
    print_write(out);
    emit_text(out);
}
