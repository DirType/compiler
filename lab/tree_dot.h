#ifndef TREE_DOT_H
#define TREE_DOT_H

#include "tree.h"

/* 以 Graphviz DOT 输出完整语法树（每个产生式节点都保留）。 */
void tree_dot(FILE *out, TreeNode *root);

/* 折叠版：把「只有一个子节点」的单链语法节点合并，减少节点数，图更清爽。 */
void tree_dot_folded(FILE *out, TreeNode *root);

#endif
