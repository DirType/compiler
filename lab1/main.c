#include "tree.h"
#include <stdio.h>

extern FILE *yyin;
extern TreeNode *root;
extern int error_count;
void flush_errors_sorted(void);

int yyparse(void);

int main(int argc, char **argv)
{
#ifdef DEBUG
    extern int yydebug;
    yydebug = 1;
#endif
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
        print_tree(root, 0);
        free_tree(root);
    }

    fclose(f);
    return 0;
}
