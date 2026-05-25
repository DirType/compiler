# 编译原理 Lab4

## 1. 项目概述

本项目基于 C, Flex 与 Bison 实现了一个 C-- 前端。

目前实现的功能：

- 词法/语法分析（A/B类错误）
- 语义分析（1-19类错误）
- 中间代码生成（三地址码）
- 目标代码生成（MIPS32 汇编，SPIM 可运行）


核心源文件：

- `util.c` / `util.h`：通用工具函数与宏定义
- `list.h`：通用链表结构
- `lexical.l`：Flex 词法规则
- `syntax.y`：Bison 文法与语法错误恢复
- `tree.c` / `tree.h`：语法树数据结构与工具函数
- `sem_error.c` / `sem_error.h`：语义分析报错结构以及工具函数
- `type.c` / `type.h`：符号表内数据类型数据结构与工具函数
- `symbol.c` / `symbol.h`：符号表数据结构与工具函数
- `semantic.c` / `semantic.h`：语义分析相关核心结构与函数
- `ir.c` / `ir.h`：中间表示数据结构、操作数/指令工厂与输出
- `translate.c` / `translate.h`：语法树到中间代码的递归翻译
- `codegen.c` / `codegen.h`：目标代码生成器（MIPS32）
- `main.c`：程序入口
- `Makefile`：编译脚本


## 2. 编译说明

建议环境：

- Linux
- flex
- bison
- gcc

使用 Makefile 编译：

在 `./Code` 目录下执行如下命令

```bash
make clean
make
```

编译成功后会生成可执行文件 `parser` 并运行


## 3. 运行说明

使用待分析文件运行：

```bash
./parser test.cmm
```

若无词法/语法/语义错误，程序进行目标代码生成；可附加第二个参数指定输出文件：

```bash
./parser test.cmm output.s
```

生成的 `output.s` 可在 SPIM Simulator 中运行：

```bash
spim -file output.s
```

若存在词法/语法/语义错误，程序打印对应的错误信息，不生成中间代码或目标代码。
