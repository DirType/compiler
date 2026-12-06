#include "cfg.h"
#include "cli.h"
#include "codegen.h"
#include "diag.h"
#include "ir.h"
#include "optimize.h"
#include "sem_error.h"
#include "semantic.h"
#include "source.h"
#include "symbol.h"
#include "translate.h"
#include "tree.h"
#include "tree_dot.h"
#include "util.h"

extern FILE *yyin;
extern TreeNode *root;
extern int error_count;
void flush_errors_sorted();

int yyparse();

int main(int argc, char **argv)
{
    cli_opts opts;

    if (cli_parse(argc, argv, &opts) != 0) {
        cli_usage(stderr, argv[0]);
        return 1;
    }
    if (opts.help) {
        cli_usage(stdout, argv[0]);
        return 0;
    }
    if (!opts.input) {
        cli_usage(stderr, argv[0]);
        return 1;
    }

    diag_init(opts.input, opts.diag);

    FILE *f = fopen(opts.input, "r");
    if (!f) {
        perror(opts.input);
        return 1;
    }

    /* pretty 诊断需要源码行上下文；读完缓存后回卷给词法分析器 */
    if (opts.diag == DIAG_PRETTY) {
        source_load(f);
        rewind(f);
    }

    yyin = f;
    yyparse();
    flush_errors_sorted();

    if (error_count == 0 && root) {
        if (opts.dump_ast)
            tree_dot(stdout, root);
        if (opts.dump_ast_fold)
            tree_dot_folded(stdout, root);

        semantic_check(root);

        if (sem_error_count() == 0) {
            if (symbol_table_has_struct()) {
                fprintf(stderr, "Cannot translate: struct types are not supported\n");
            } else {
                ir_init();
                translate_Program(root);

                if (opts.opt)
                    optimize_ir();

                if (opts.dump_ir)
                    ir_print(stdout);
                if (opts.dump_cfg)
                    cfg_dot(stdout);

                if (!opts.dump_ast && !opts.dump_ast_fold && !opts.dump_ir && !opts.dump_cfg) {
                    FILE *out = stdout;
                    if (opts.output) {
                        out = fopen(opts.output, "w");
                        if (!out) {
                            perror(opts.output);
                            fclose(f);
                            return 1;
                        }
                    }
                    codegen_generate(out);
                    if (out != stdout)
                        fclose(out);
                }
            }
        }

        free_tree(root);
        symbol_table_destroy();
    }

    fclose(f);
    return 0;
}
