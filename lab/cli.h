#ifndef CLI_H
#define CLI_H

#include "diag.h"

typedef struct {
    char *input;   /* 输入源文件路径 */
    char *output;  /* -o 指定的目标代码输出路径；NULL 表示 stdout */
    bool dump_ast;      /* --dump-ast */
    bool dump_ast_fold; /* --dump-ast-fold：折叠单链节点的语法树 */
    bool dump_ir;       /* --dump-ir */
    bool dump_cfg;      /* --dump-cfg */
    diag_mode_t diag;   /* --diagnostics=... */
    bool opt;           /* -O：开启 IR 优化 */
    bool help;          /* -h/--help */
} cli_opts;

/* 解析命令行参数到 opts。成功返回 0，失败返回 -1。 */
int cli_parse(int argc, char **argv, cli_opts *opts);

void cli_usage(FILE *out, const char *prog);

#endif
