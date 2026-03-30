# 编译原理 Lab1

## 1. 项目概述

本项目基于 Flex 与 Bison 实现了一个 C-- 前端。

- Lexer：完成词法切分与词法错误处理（A 类错误）
- Parser：完成语法分析、语法树构建与语法错误处理（B 类错误）
- AST：完成语法树节点创建、打印与内存释放

核心源文件：

- `lexical.l`：Flex 词法规则
- `syntax.y`：Bison 文法与语法错误恢复
- `tree.c` / `tree.h`：语法树数据结构与工具函数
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

若无错误，程序打印语法树；若存在词法/语法错误，程序打印对应的错误信息
