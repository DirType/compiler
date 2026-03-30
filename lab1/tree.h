#ifndef _TREE_H_
#define _TREE_H_

typedef struct TreeNode {
        char *name;
        int lineno;
        char *value;
        int children_num;
        struct TreeNode **children;
        int is_empty;
        int type; // 0 词法 1 语法
} TreeNode;

TreeNode *create_syntax(const char *name, int lineno);
TreeNode *create_lexical(const char *name, const char *value);
TreeNode *create_empty();
void add_child(TreeNode *parent, TreeNode *child);
void print_tree(TreeNode *node, int indent);
void free_tree(TreeNode *node);

#endif