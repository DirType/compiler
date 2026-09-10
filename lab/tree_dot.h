#ifndef TREE_DOT_H
#define TREE_DOT_H

#include "tree.h"

/* 把语法树以 Graphviz DOT 格式输出到 out。 */
void tree_dot(FILE *out, TreeNode *root);

#endif
