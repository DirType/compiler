# Lab4 实验报告

1. 程序实现的功能

   本实验在 Lab3 中间代码生成的基础上，实现 C-- 到 MIPS32 汇编的目标代码生成器，完成以下目标：

   - 将三地址码线性中间表示（IR）映射为 MIPS32 汇编指令
   - 实现基于轮转策略的局部寄存器分配算法（8 个 `$t` + 栈溢出槽）
   - 实现 write-through 写透策略，每次 TEMP 赋值立即同步到栈
   - 设计并实现 `$fp` 基址的活动记录（栈帧）布局
   - 实现完整的函数调用序列（ARG 收集、逆序压参、jal、返回值处理）
   - 支持递归函数调用
   - 实现预定义函数 `read` / `write`
   - 生成的目标代码在 SPIM Simulator 上可正确运行

2. 核心文件

   - `codegen.c` / `codegen.h`：目标代码生成器

3. 具体实现

   - 整体架构：两遍扫描

     - Pass 1（`build_frames`）：遍历 IR 链表，为每个函数收集参数、局部变量、临时变量信息，计算变量偏移量和栈帧大小，存入 `FrameInfo` 数组
     - Pass 2（`emit_text`）：再次遍历 IR，查帧信息获取偏移量，逐条输出 MIPS32 汇编指令

   - 栈帧布局设计

     ```
     高地址
       $fp+8+4k ──→ 第 k 个参数
       $fp+8   ──→ 第 0 个参数
       $fp+4   ──→ saved $fp (old frame pointer)
       $fp+0   ──→ saved $ra (return address)     ← $fp 固定
       $fp-4   ──→ 局部变量/数组顶部
       $fp-8   ──→ ...
       $fp-N   ──→ 局部变量底部
       $fp-M   ──→ 溢出槽区域                    ← 从 var_area 开始
       $fp-L   ──→ 溢出槽底部                     ← $sp 最终
     低地址
     ```

     参数偏移公式：`param[k]` = `8 + 4*k ($fp)`。注意 `jal` 不压栈，`0($fp)` 是 prologue 保存的 `$ra`。

   - 寄存器分配

     - 可分配池：`$t0 ~ $t7`（8 个），轮转策略选择溢出目标
     - 专用暂存：`$t8`、`$t9`（不参与分配），用于二元运算第二操作数、地址计算等
     - `$at`、`$k0`、`$k1` 完全不使用

   - write-through 写透策略

     - 每次 TEMP 被赋值时调用 `emit_store_dst`，三步操作：
       1. 确保 temp 有寄存器（无则 alloc）
       2. move 值到寄存器
       3. 确保 temp 有溢出槽（无则分配），`sw` 写栈
     - `alloc_reg` 溢出 victim 时不输出 `sw`——栈上已有最新值
     - 配合 LABEL invalidate（见下），保证控制流汇合点处从栈加载的值始终正确

   - 控制流汇合点处理

     - 每个 `IR_LABEL` 处清空全部寄存器映射（`temp_to_reg`、`reg_to_temp` 全标记为 -1）
     - 后续 `emit_load_src` 检测到 temp 不在寄存器中，自动从栈槽加载
     - write-through 保证栈值始终最新，无需额外同步

   - 函数调用序列

     - `IR_ARG`：不单独输出代码
     - `IR_CALL`：
       1. 向前遍历 IR 链表收集连续 ARG 操作数
       2. 逆序遍历 args 数组压入实参（`addiu $sp, -4; sw`）
       3. `jal func_name`
       4. `addiu $sp, argc*4` 清理实参
       5. 清空全部寄存器映射（`$t0-$t7` 可能被被调用者破坏）
       6. `$v0` 存入 result
     - `IR_RETURN`：返回值载入 `$v0`，执行 epilogue 恢复 `$sp/$ra/$fp`，`jr $ra`（main 特殊处理：`syscall 10` 退出）
     - `IR_READ` / `IR_WRITE`：`jal read` / `jal write`，调用后同样 invalidate 寄存器映射

   - 指令选择

     各 IR 到 MIPS 的映射规则：

     | IR | MIPS | 说明 |
     |------|------|------|
     | `LABEL x` | `labelN:` | |
     | `ASSIGN r, a` | `li` / `move` / `lw` + `sw` | 按操作数类型选择 |
     | `ADD r, a, b` | `add $t{dst}, $t{dst}, $t9` | 复用结果寄存器为累加器 |
     | `SUB` / `MUL` | `sub` / `mul` | 同上 |
     | `DIV` | `div` + `mflo` | |
     | `ADDR r, x` | `addiu $t{r}, $fp, off` | 变量地址 = $fp + 偏移 |
     | `LOAD r, a` | `lw $t9, 0($t8)` | 间接加载 |
     | `STORE a, b` | `sw $t9, 0($t8)` | 间接存储 |
     | `GOTO x` | `j labelN` | |
     | `IF a rop b GOTO x` | `slt $t8, ...` + `bne`/`beq` | 六种关系运算符展开 |
     | `FUNCTION f` | `_f_f:` + prologue | 非 main 加 `_f_` 前缀 |
     | `RETURN v` | `move $v0, $t8` + epilogue + `jr $ra` | |
     | `ARG x` | 不输出 | 由 CALL 统一处理 |
     | `CALL f` | 收集 ARG → 压参 → `jal` → 清理 | |
     | `READ x` | `jal read` → invalidate → 存结果 | |
     | `WRITE x` | 加载 → `$a0` → `jal write` → invalidate | |

   - 数组地址计算

     - 数组变量偏移指向其空间最低地址（元素 0 所在），确保 `base + index * 4` 向上增长不越过 `$fp`
     - 修复前数组元素 1 的地址 `$fp-4+4 = $fp` 会覆盖 `saved $ra`，修正后指向 `$fp-12+4 = $fp-8`，安全

   - 函数名冲突处理

     - 非 main 函数标签自动加 `_f_` 前缀，避免与 MIPS 保留字（`add`、`sub`、`mul` 等）冲突

   - 预定义函数

     - `read`：`li $v0, 4; la $a0, _prompt; syscall` → 提示符 → `li $v0, 5; syscall` → 读取
     - `write`：`li $v0, 1; syscall` → 打印 → `li $v0, 4; la $a0, _ret; syscall` → 换行 → `move $v0, $0; jr $ra`

4. 程序编译与运行方式

   - 环境要求：Linux + flex + bison + gcc + make + SPIM Simulator

   - 编译方式

     在 `./Code` 目录下执行：

     ```bash
     make
     ```

     编译成功后生成可执行文件 `parser`

   - 运行方式

     ```bash
     ./parser test.cmm output.s
     ```

     将 C-- 源代码翻译为 MIPS32 汇编并输出到 `output.s`

   - 在 SPIM 中验证

     ```bash
     spim -file output.s
     ```

5. 亮点与个性化实现

   - write-through 策略：每次 TEMP 赋值立即同步写栈，`alloc_reg` 溢出 temp 时无需保存（栈已有最新值），CALL 前也无需保存寄存器——利用 `IR_LABEL` 处主动 invalidate 寄存器映射来自动处理控制流汇合点的一致性问题
   - 数组地址正向增长：变量偏移指向其空间最低地址（而非顶部），使 `&a + i*4` 沿地址增长方向自然扩展，不会越过 `$fp`
   - 完整调用序列：ARG 逆序收集、逆序压参、jal / 清理 / invalidate / 返回值，配合标准栈管理，天然支持递归

6. 结论

   本实验完成了 C-- 到 MIPS32 的目标代码生成器。通过两遍扫描架构、write-through 写透策略、`$fp` 基址栈帧、轮转寄存器分配和控制流汇合点 invalidate 等设计，覆盖了 IR 全部 16 种指令到 MIPS32 的翻译。生成的代码在 SPIM Simulator 上经过验证，支持变量、数组、条件、循环、函数调用（含递归）和输入输出等完整 C-- 子集。
