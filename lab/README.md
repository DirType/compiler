# 编译原理 Lab5

## 1. 项目概述

本项目基于 Lab3 中间代码生成，对三地址码线性中间表示（IR）进行优化。

目前实现的功能：

- 局部常量折叠与代数化简
- 局部公共子表达式消除（CSE）
- 局部复制传播
- 局部无用代码消除（DCE）
- 循环不变代码外提（LICM）


核心源文件：

- `src/IR_optimize/IR_optimize.c` / `IR_optimize.h`：优化主流程调度（迭代至不动点）
- `src/IR_optimize/local_optimizations.c` / `local_optimizations.h`：局部常量折叠、局部 CSE、局部复制传播、局部 DCE
- `src/IR_optimize/loop_invariant_code_motion.c` / `loop_invariant_code_motion.h`：循环不变代码外提（含到达定值分析、支配树计算、自然循环检测）
- `src/IR_optimize/solver.c`：数据流分析求解器（前向工作列表算法与迭代算法）
- `src/IR_optimize/include/dataflow_analysis.h`：DataflowAnalysis 虚基类接口定义
- `src/main.c`：程序入口
- `makefile`：编译脚本


## 2. 编译说明

建议环境：

- Linux
- flex
- bison
- gcc

使用 Makefile 编译：

在 `./Code` 下执行如下命令

```bash
make clean
make
```

编译成功后会生成可执行文件 `parser`。


## 3. 运行说明

使用待优化 IR 文件运行：

```bash
./parser input.ir output.ir
```
