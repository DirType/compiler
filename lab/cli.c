#include "cli.h"

#include <stdio.h>
#include <string.h>

static void cli_defaults(cli_opts *opts)
{
    opts->input = NULL;
    opts->output = NULL;
    opts->dump_ast = false;
    opts->dump_ast_fold = false;
    opts->dump_ir = false;
    opts->dump_cfg = false;
    opts->diag = DIAG_CLASSIC;
    opts->opt = false;
    opts->help = false;
}

void cli_usage(FILE *out, const char *prog)
{
    fprintf(out,
            "Usage: %s [options] <input.cmm>\n"
            "\n"
            "Compile a C-- source file to MIPS32 assembly.\n"
            "\n"
            "Options:\n"
            "  -o <file>             write generated assembly to <file>\n"
            "                        (default: stdout; a positional 2nd arg also works)\n"
            "  --dump-ast            print the syntax tree as Graphviz DOT to stdout\n"
            "  --dump-ast-fold       like --dump-ast, but collapse single-child chains\n"
            "  --dump-ir             print the three-address IR to stdout\n"
            "  --dump-cfg            print the control-flow graph as Graphviz DOT\n"
            "  --diagnostics=CLASS   error style: classic (default) or pretty\n"
            "  -O                    enable IR optimization (constant folding,\n"
            "                        copy propagation, dead code elimination)\n"
            "  -h, --help            show this help and exit\n"
            "\n"
            "Examples:\n"
            "  %s test.cmm output.s\n"
            "  %s test.cmm --dump-ast | dot -Tpng -o ast.png\n"
            "  %s test.cmm --dump-ir\n"
            "  %s test.cmm --diagnostics=pretty\n",
            prog, prog, prog, prog, prog);
}

int cli_parse(int argc, char **argv, cli_opts *opts)
{
    int i;
    char *a;

    cli_defaults(opts);

    for (i = 1; i < argc; i++) {
        a = argv[i];

        if (a[0] == '-' && a[1] != '\0' && strcmp(a, "-") != 0) {
            if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
                opts->help = true;
                return 0;
            } else if (strcmp(a, "-o") == 0) {
                if (i + 1 >= argc) {
                    fprintf(stderr, "%s: option '-o' requires an argument\n", argv[0]);
                    return -1;
                }
                opts->output = argv[++i];
            } else if (strncmp(a, "-o", 2) == 0 && a[2] != '\0') {
                opts->output = a + 2;
            } else if (strcmp(a, "--dump-ast") == 0) {
                opts->dump_ast = true;
            } else if (strcmp(a, "--dump-ast-fold") == 0) {
                opts->dump_ast_fold = true;
            } else if (strcmp(a, "--dump-ir") == 0) {
                opts->dump_ir = true;
            } else if (strcmp(a, "--dump-cfg") == 0) {
                opts->dump_cfg = true;
            } else if (strcmp(a, "-O") == 0) {
                opts->opt = true;
            } else if (strncmp(a, "--diagnostics=", 14) == 0) {
                const char *m = a + 14;
                if (strcmp(m, "pretty") == 0)
                    opts->diag = DIAG_PRETTY;
                else if (strcmp(m, "classic") == 0)
                    opts->diag = DIAG_CLASSIC;
                else {
                    fprintf(stderr, "%s: unknown diagnostics mode '%s'\n", argv[0], m);
                    return -1;
                }
            } else {
                fprintf(stderr, "%s: unknown option '%s'\n", argv[0], a);
                return -1;
            }
        } else {
            /* 位置参数：输入文件，其次输出文件（兼容旧用法） */
            if (opts->input == NULL)
                opts->input = a;
            else if (opts->output == NULL)
                opts->output = a;
            else {
                fprintf(stderr, "%s: too many positional arguments\n", argv[0]);
                return -1;
            }
        }
    }

    return 0;
}
