# Lab4 实验报告

1. 程序实现的功能

   本实验在 Lab3 中间代码生成的基础上，实现 C-- 到 MIPS32 汇编的目标代码生成器，完成以下目标：

   - 将三地址码线性中间表示（IR）映射为 MIPS32 汇编指令
   - 采用栈式存储策略，所有变量和临时变量的值均存放在活动记录中
   - 设计并实现 `$sp` 相对寻址的活动记录（栈帧）布局，支持 8 字节对齐
   - 实现完整的函数调用序列（逐条 ARG 压参、jal、返回值处理）

2. 核心文件

   - `codegen.c` / `codegen.h`：目标代码生成器

3. 具体实现

   - 整体架构：两遍扫描

     - Pass 1（`build_frames`）：遍历 IR 链表，为每个函数收集参数、局部变量、临时变量信息，统一存入帧表；所有条目收集完毕后一次性计算偏移量和栈帧大小，存入 `Frame` 数组
     - Pass 2（`emit_text`）：再次遍历 IR，查帧信息获取偏移量，逐条输出 MIPS32 汇编指令

   - 栈帧布局设计

     ```
     高地址
       $fp+8+4k ──→ 第 k 个参数
       $fp+8   ──→ 第 0 个参数
       $fp+4   ──→ saved $ra (return address)
       $fp+0   ──→ saved $fp (old frame pointer)     ← $fp 固定
       $fp-4   ──→ 局部变量/数组/临时变量（统一分配）
       $fp-8   ──→ ...
       $fp-M   ──→ 局部变量和临时变量区域底部
     低地址
     ```

     参数偏移公式：`param[k]` = `8 + 4*k ($fp)`。`$ra` 位于 `$fp+4`，`saved $fp` 位于 `$fp+0`。局部变量与临时变量统一从 `$fp-4` 向下分配，无需独立的溢出槽区域。

     帧分配使用单条 `addi $sp, $sp, -frame_size`，`frame_size = 8 + stack_size`，其中 `stack_size` 已做 8 字节对齐。epilogue 使用 `$sp` 相对寻址恢复 `$ra` 和 `$fp`，不依赖 `$fp` 在函数体执行期间未被破坏。

   - 变量与临时变量的统一管理

     - 帧表 `Frame` 中 `var_ids`、`var_names`、`var_offsets`、`var_sizes` 四个数组统一管理命名变量和临时变量
     - 命名变量以 `var_name` 标识（`var_id = -1`），临时变量以 `var_id` 标识（`var_name = NULL`）
     - `get_var_offset` 按名称或临时变量编号查找对应偏移量
     - Pass 1 的 `default` 分支按 IR 类型精确收集操作数（而非不加区分地扫描 `result/op1/op2`），避免将标签或函数名误作变量处理
     - `IR_DEC` 在创建条目时检查是否已存在同名隐式引用，若存在则更新大小而非重复创建

   - 栈式存取

     - `load_op`：按操作数类型从栈加载到指定寄存器（`$fp` 相对寻址），常量用 `li`，标签用 `la`
     - `store_op`：将指定寄存器的值写入操作数对应的栈位置（命名变量查 `get_var_offset`、临时变量查 `get_var_offset`）
     - 仅使用三个临时工作寄存器：`$t0` 存第一操作数，`$t1` 存第二操作数，`$t2` 存运算结果。每次使用前从栈加载，写入后立即 `sw` 到栈，无寄存器分配、无跨指令缓存

   - 函数调用序列

     - `IR_ARG`：立即输出压参代码——从栈加载实参到 `$t0`，`addi $sp, $sp, -4; sw $t0, 0($sp)`，计数器 `arg_count++`
     - `IR_CALL`：`jal func_name`，然后 `addi $sp, $sp, arg_count * 4` 清理实参并重置计数器，最后 `$v0` 存入 result
     - `IR_RETURN`：若有返回值则 `load_op` 到 `$v0`，执行 epilogue 恢复 `$ra/$fp/$sp`，`jr $ra`
     - `IR_READ`：先 `addi $sp, -4; sw $ra, 0($sp)` 保存 `$ra`，`jal read` 后 `lw $ra, 0($sp); addi $sp, 4` 恢复，结果存入目标
     - `IR_WRITE`：值加载到 `$a0`，同样保存/恢复 `$ra` 后 `jal write`

   - 指令选择

     各 IR 到 MIPS 的映射规则：

     | IR | MIPS | 说明 |
     |------|------|------|
     | `LABEL x` | `labelN:` | |
     | `ASSIGN r, a` | `load_op a, $t0` + `store_op $t0, r` | 加载源到 `$t0`，存入目标 |
     | `ADD r, a, b` | `load_op a, $t0`; `load_op b, $t1`; `add $t2, $t0, $t1`; `store_op $t2, r` | |
     | `SUB` / `MUL` | `sub` / `mul` | 同上 |
     | `DIV` | `div $t0, $t1` + `mflo $t2` | |
     | `ADDR r, x` | `addi $t0, $fp, off` + `store_op $t0, r` | 变量地址 = $fp + 偏移 |
     | `LOAD r, a` | `load_op a, $t0`; `lw $t1, 0($t0)`; `store_op $t1, r` | 间接加载 |
     | `STORE a, b` | `load_op b, $t0`; `load_op a, $t1`; `sw $t0, 0($t1)` | 间接存储 |
     | `GOTO x` | `j labelN` | |
     | `IF a rop b GOTO x` | `load_op` 到 `$t0/$t1` + `beq`/`bne`/`blt`/`bgt`/`ble`/`bge` | SPIM 伪指令直译六种关系 |
     | `FUNCTION f` | `_f:` + prologue | 非 main/read/write 加 `_` 前缀 |
     | `RETURN v` | `load_op v, $v0` + epilogue + `jr $ra` | |
     | `ARG x` | `load_op x, $t0`; `addi $sp, -4`; `sw $t0, 0($sp)` | 逐条即时压参 |
     | `CALL f` | `jal _f` + `addi $sp, arg_count*4` | 清理并重置计数器 |
     | `READ x` | 保存 `$ra` → `jal read` → 恢复 `$ra` → 存结果 | |
     | `WRITE x` | 加载到 `$a0` → 保存 `$ra` → `jal write` → 恢复 `$ra` | |

   - 数组地址计算

     - 所有条目在帧表中按出现顺序累积偏移量，`var_offsets[i] = -off`（`off` 为该条目累计大小），即偏移量指向条目空间的最低地址（数组元素 0 所在），确保 `base + index * 4` 沿地址增长方向扩展，不会越过 `$fp` 覆盖保存的寄存器

   - 函数名冲突处理

     - `func_label` 对非 `main`/`read`/`write` 的函数名自动加 `_` 前缀，避免与 MIPS 保留字或预定义符号冲突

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

   - 统一帧表管理：命名变量和临时变量纳入同一张偏移量表，Pass 1 完成全部条目收集后一次性按序分配偏移，避免了分区域管理可能产生的重叠问题
   - 逐条即时压参：`IR_ARG` 在 Pass 2 遇到时立刻输出压参指令，避免 `IR_CALL` 处的逆向扫描和复杂的参数收集逻辑，结构更清晰
   - 精确的操作数收集：Pass 1 按 IR 类型分别指定需扫描的操作数位（如 `IR_IF` 仅扫描 `op1/op2` 而不扫描标签 `result`），避免误将非变量操作数纳入帧表
   
6. 结论

   本实验完成了 C-- 到 MIPS32 的目标代码生成器。通过两遍扫描架构、栈式存储策略、统一变量/临时变量帧表、`$sp` 相对寻址栈帧、逐条即时压参的调用序列等设计，覆盖了 IR 全部 16 种指令到 MIPS32 的翻译。生成的代码在 SPIM Simulator 上经过验证，支持变量、数组、条件、循环、函数调用（含递归）和输入输出等完整 C-- 子集。
