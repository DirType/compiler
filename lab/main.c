#include "sem_error.h"
#include "semantic.h"
#include "tree.h"
#include "util.h"
#include <stdio.h>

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

    yyin = f;
    yyparse();
    flush_errors_sorted();

    if (error_count == 0 && root) {
        semantic_check(root);
        if (sem_error_count() == 0) {
            // do nothing
        }
#ifdef DEBUG_AST
        printf("\n AST\n");
        print_tree(root, 0);
#endif
        free_tree(root);
    }

    fclose(f);
    return 0;
}
