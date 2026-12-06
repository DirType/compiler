#!/usr/bin/env python3
"""Benchmark：对比 -O0 与 -O1 的 IR 执行条数与代码体积。

用法：在 bench/ 目录下运行 `python3 bench.py`。
依赖：../parser（编译器）、../test/lab4/irsim/build/irsim（IR 解释器）。
"""
import os
import subprocess
import sys
import tempfile

PARSER = os.environ.get("PARSER", "../parser")
IRSIM = os.environ.get("IRSIM", "../test/lab4/irsim/build/irsim")

# (文件名, 描述, 程序输入)
BENCHMARKS = [
    ("fib_rec.cmm", "递归斐波那契", []),
    ("fib_iter.cmm", "迭代斐波那契", []),
    ("matmul.cmm", "矩阵乘法", []),
    ("bubble.cmm", "冒泡排序", [10, 9, 8, 7, 6, 5, 4, 3, 2, 1]),
    ("powmod.cmm", "快速幂", []),
]


def compile_ir(src, opt):
    args = [PARSER, src]
    if opt:
        args.append("-O")
    args.append("--dump-ir")
    p = subprocess.run(args, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True)
    if p.returncode != 0:
        raise RuntimeError(f"compile failed: {src}")
    return p.stdout


def run_irsim(ir_text, inputs):
    fd, path = tempfile.mkstemp(suffix=".ir")
    try:
        with os.fdopen(fd, "w") as f:
            f.write(ir_text)
        inp = "".join(f"{x}\n" for x in inputs)
        p = subprocess.run([IRSIM, path], input=inp,
                           stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        inst = None
        out = []
        for line in p.stdout.splitlines():
            if "execute" in line:
                inst = int(line.split()[3])
            elif line.strip().isdigit() or (line.strip().startswith("-") and line.strip()[1:].isdigit()):
                out.append(int(line.strip()))
        return inst, out
    finally:
        os.unlink(path)


def bar(label, pct, width=30):
    n = int(pct / 100 * width)
    return f"{label:<12} {'#' * n}{'.' * (width - n)} {pct:5.1f}%"


def main():
    rows = []
    for name, desc, inputs in BENCHMARKS:
        ir0 = compile_ir(name, False)
        ir1 = compile_ir(name, True)
        c0, o0 = run_irsim(ir0, inputs)
        c1, o1 = run_irsim(ir1, inputs)
        if o0 != o1:
            print(f"[!] {name}: 输出不一致 O0={o0} O1={o1}")
        if c0 is None or c1 is None:
            print(f"[!] {name}: 未能提取执行条数")
            continue
        red = (c0 - c1) / c0 * 100 if c0 else 0.0
        rows.append((desc, len(ir0.splitlines()), len(ir1.splitlines()), c0, c1, red))

    print("## IR 执行条数对比\n")
    print("| 程序 | O0 条数 | O1 条数 | 减少比例 |")
    print("|------|---------|---------|----------|")
    total0 = total1 = 0
    for desc, _, _, c0, c1, red in rows:
        print(f"| {desc} | {c0} | {c1} | {red:.1f}% |")
        total0 += c0
        total1 += c1
    avg = (total0 - total1) / total0 * 100 if total0 else 0.0
    print(f"\n合计：{total0} 条 → {total1} 条，平均减少 **{avg:.1f}%**\n")

    print("## IR 代码体积（行数）对比\n")
    print("| 程序 | O0 行 | O1 行 | 减少比例 |")
    print("|------|-------|-------|----------|")
    for desc, l0, l1, _, _, _ in rows:
        r = (l0 - l1) / l0 * 100 if l0 else 0.0
        print(f"| {desc} | {l0} | {l1} | {r:.1f}% |")

    print("\n## 减少比例柱状图\n")
    for desc, _, _, _, _, red in rows:
        print(bar(desc, red))


if __name__ == "__main__":
    main()
