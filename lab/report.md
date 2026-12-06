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

   本实验完成了 C-- 到 MIPS32 的目标代码生成器。通过两遍扫描架构、栈式存储策略、统一变量/临时变量帧表、`$sp` 相对寻址栈帧、逐条即时压参的调用序列等设计，覆盖了 IR 全部 19 种指令到 MIPS32 的翻译。生成的代码在 SPIM Simulator 上经过验证，支持变量、数组、条件、循环、函数调用（含递归）和输入输出等完整 C-- 子集。

7. 扩展功能：命令行工具与编译过程可视化（超出课程要求）

   在课程要求的编译流水线之外，本实验额外实现了命令行界面与编译过程可视化，用于调试辅助与成果展示。

   - 命令行界面

     引入选项解析（`cli.c`），将原本仅接受位置参数的入口扩展为完整的编译器命令行：

     ```bash
     ./parser [options] <input.cmm>

       -o <file>            指定目标代码输出文件
       --dump-ast          以 Graphviz DOT 输出语法树
       --dump-ir           输出三地址码中间表示
       --dump-cfg          以 Graphviz DOT 输出控制流图
       --diagnostics=CLASS 错误诊断风格（classic / pretty）
       -h, --help          显示帮助
     ```

     同时保持向后兼容：`./parser in.cmm out.s` 等价于 `-o out.s`。

   - 语法树可视化

     `tree_dot.c` 递归遍历 `TreeNode`，以 DOT 输出语法树：语法节点用圆角矩形标注产生式名与行号，词法节点用椭圆标注词素值，并对引号/反斜杠等特殊字符做转义。用 Graphviz 即可渲染为图片：

     ```bash
     ./parser test.cmm --dump-ast | dot -Tpng -o ast.png
     ```

   - 中间代码与控制流图可视化

     恢复并接通了 `ir_print` 的三地址码文本输出（`--dump-ir`）。新增 `cfg.c`，对平铺 IR 做基本块划分（首条指令、`LABEL`、跳转指令之后为基本块入口），构造控制流图并以 DOT 输出（`--dump-cfg`）：节点为基本块及块内指令，边为 fall-through 顺序边与跳转目标边（`IR_IF` 区分 true/false 两条边）。基本块划分同时是后续寄存器分配等优化 pass 的基础设施。

   - 改进的错误诊断

     原错误输出仅含行号。新增 `source.c`（缓存源文件按行文本）与 `diag.c`（统一诊断输出）。在 `--diagnostics=pretty` 模式下，错误定位为 `file:line:col` 并附带源码行与插入符：

     ```
     test.cmm:2:13: error[A]: invalid token "0x1G"
       2 | int a = 0x1G;
         |             ^
     ```

     列号来源：词法错误取 token 起始列（`yycolumn - yyleng`），语法错误取 Bison `%locations` 的 `yylloc.first_column`。默认 `classic` 模式保持原输出格式，保证与 lab1/lab2 测试脚本的判定完全兼容。

   - 工程化说明

     新增源文件由 Makefile 的 `$(wildcard *.c)` 自动收集，无需手工维护文件清单。全部扩展功能在独立分支 `viz-toolchain` 上开发，并通过对比验证对 lab1/lab2 测试零回归。

8. 优化与性能评估（超出课程要求）

   在目标代码生成之前，新增了一个 IR 优化模块（`optimize.c`），通过命令行开关 `-O` 启用。优化器在平铺的三地址码上迭代执行三个 Pass：

   - 常量折叠与传播：识别编译期可确定的常量表达式（`#2 * #3 + #5` 直接折叠为 `#11`），把常量临时变量的值沿数据流传播，并配合代数化简（`#0 + x → x`、`x * #1 → x`、`x * #0 → #0` 等）。
   - 复写传播：消除翻译阶段产生的冗余临时变量复制（`t2 := x`），把唯一使用点直接替换为源操作数。这是消除目标代码冗余 `lw`/`sw` 的关键——翻译器对每个操作数都先复制到临时变量，`codegen` 对每次复制生成一条 `lw` + 一条 `sw`。
   - 死代码消除：删除结果不再被使用的无副作用赋值指令。

   三个 Pass 迭代执行直至收敛。用法：

   ```bash
   ./parser test.cmm -O           # 生成优化后的目标代码
   ./parser test.cmm -O --dump-ir # 查看优化后的中间代码
   ```

   以 `test.cmm` 的 `mod` 函数为例，优化前翻译出 8 条指令，优化后剩 4 条（消除 4 条冗余复制）：

   ```
   优化前：                    优化后：
   t2 := x                     t4 := x / n
   t6 := x                     t3 := t4 * n
   t7 := n                     t1 := x - t3
   t4 := t6 / t7               RETURN t1
   t5 := n
   t3 := t4 * t5
   t1 := t2 - t3
   RETURN t1
   ```

   - 性能基准测试

     在 `bench/` 目录下编写了 5 个典型算法程序（递归/迭代斐波那契、矩阵乘法、冒泡排序、快速幂），配合 `bench.py` 脚本用 irsim 统计每个程序优化前后的 IR 执行条数：

     | 程序 | O0 条数 | O1 条数 | 减少比例 |
     |------|---------|---------|----------|
     | 递归斐波那契 | 251748 | 197020 | 21.7% |
     | 迭代斐波那契 | 742 | 496 | 33.2% |
     | 矩阵乘法 | 4330 | 2986 | 31.0% |
     | 冒泡排序 | 3269 | 2334 | 28.6% |
     | 快速幂 | 306 | 203 | 33.7% |

     合计平均减少 **22.0%** 的执行指令；IR 代码体积（行数）同步减少 16.7%~28.6%；`test.cmm` 的 MIPS 指令从 159 条降为 133 条（-16.4%）。运行 `cd bench && python3 bench.py` 可复现上述结果并输出柱状图。优化后的目标代码在 SPIM 上验证语义不变。
