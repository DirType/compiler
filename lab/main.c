#include "codegen.h"
#include "ir.h"
#include "sem_error.h"
#include "semantic.h"
#include "symbol.h"
#include "translate.h"
#include "tree.h"
#include "util.h"

extern FILE *yyin;
extern TreeNode *root;
extern int error_count;
void flush_errors_sorted();

int yyparse();

int main(int argc, char **argv)
{
    if (argc <= 1)
        return 1;

    FILE *f = fopen(argv[1], "r");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    FILE *out = stdout;

    yyin = f;
    yyparse();
    flush_errors_sorted();

    if (error_count == 0 && root) {
        semantic_check(root);
        if (sem_error_count() == 0) {
            if (symbol_table_has_struct()) {
                fprintf(stderr, "Cannot translate: struct types are not supported\n");
            } else {
                if (argc >= 3) {
                    out = fopen(argv[2], "w");
                    if (!out) {
                        perror(argv[2]);
                        fclose(f);
                        return 1;
                    }
                }
                ir_init();
                translate_Program(root);
                // ir_print(out);
                codegen_generate(out);
            }
        }
#ifdef DEBUG_AST
        printf("\n AST\n");
        print_tree(root, 0);
#endif
        free_tree(root);
        symbol_table_destroy();
    }

    if (out != stdout) {
        fclose(out);
    }
    fclose(f);
    return 0;
}
