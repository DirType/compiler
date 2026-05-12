#ifndef TRANSLATE_H
#define TRANSLATE_H

#include "tree.h"

/* Entry point: generate IR from the AST after semantic analysis. */
void translate_Program(TreeNode *root);

#endif
