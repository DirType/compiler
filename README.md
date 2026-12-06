# compiler

编译原理课程实验 · 南京大学 2026 春

## 分支

| 分支 | 内容 |
|---|---|
| `viz-toolchain` | **当前分支** —— 可视化工具链（AST / CFG 出图） |
| `lab1` – `lab5` | 各次实验的提交点 |
| `main` | 主干（等于 lab4 的最后一个提交） |
| `master` | 旧主干 |

## 恢复

```bash
git clone git@github.com:DirType/compiler.git
cd compiler
git checkout viz-toolchain
git clone git@github.com:NijikaIjichi/nju-compiler-test.git   # 评测框架，独立仓库
```

## 依赖

```bash
sudo apt install -y build-essential bison flex libfl-dev graphviz
```

## 目录

```
lab/            编译器本体（lexical.l → syntax.y → ast → ir → cfg → codegen）
lab/bench/      自己写的基准程序（quicksort / matmul / fib …）
lab/report.md   实验报告（report.pdf 是导出）
lab/optimize.c  额外优化 pass
```

## 平台

WSL2 Ubuntu 24.04，Makefile 里 `CC := gcc`、`-std=c99`。

## 没进仓库的东西

- `lab/test/` —— 历年评测数据（100 MB / 5,249 个 `.cmm`），单独打包在 `E:\backup\4-data\wsl-keep\compiler-labtest.tar.gz`
- `lab/parser` —— 编译产物，`make` 重新生成
- `nju-compiler-test/` —— 独立仓库（`NijikaIjichi/nju-compiler-test`），单独 clone
