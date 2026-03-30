#include "tree.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void free_tree(TreeNode *node);

static char *dup_string(const char *s)
{
        size_t len = strlen(s) + 1;
        char *copy = (char *)malloc(len);
        if (!copy)
                return NULL;
        memcpy(copy, s, len);
        return copy;
}

TreeNode *create_syntax(const char *name, int lineno)
{
        TreeNode *node = (TreeNode *)malloc(sizeof(TreeNode));
        node->name = dup_string(name);
        node->lineno = lineno;
        node->value = NULL;
        node->children_num = 0;
        node->children = (TreeNode **)malloc(sizeof(TreeNode *) * 20);
        node->type = 1;
        node->is_empty = 0;
        return node;
}

TreeNode *create_lexical(const char *name, const char *value)
{
        TreeNode *node = (TreeNode *)malloc(sizeof(TreeNode));
        node->name = dup_string(name);
        node->lineno = 0;
        node->value = value ? dup_string(value) : NULL;
        node->children_num = 0;
        node->children = NULL;
        node->type = 0;
        node->is_empty = 0;
        return node;
}

TreeNode *create_empty()
{
        TreeNode *node = (TreeNode *)malloc(sizeof(TreeNode));
        node->name = dup_string("empty_node");
        node->lineno = 0;
        node->value = NULL;
        node->children_num = 0;
        node->children = NULL;
        node->type = 0;
        node->is_empty = 1;
        return node;
}

void add_child(TreeNode *parent, TreeNode *child)
{
        if (child == NULL)
                return;
        if (child->is_empty) { // Skip empty nodes (epsilon productions)
                free_tree(child);
                return;
        }
        parent->children[parent->children_num++] = child;
}

void print_tree(TreeNode *node, int indent)
{
        if (!node || node->is_empty)
                return;

        for (int i = 0; i < indent; i++)
                printf("  ");

        if (node->type == 1) { // 语法
                printf("%s (%d)\n", node->name, node->lineno);
                for (int i = 0; i < node->children_num; i++) {
                        print_tree(node->children[i], indent + 1);
                }
        } else { // 词法
                printf("%s", node->name);
                if (node->value) {
                        if (strcmp(node->name, "FLOAT") == 0) {
                                printf(": %f", (double)((float)atof(node->value)));
                        } else {
                                printf(": %s", node->value);
                        }
                }
                printf("\n");
        }
}

void free_tree(TreeNode *node)
{
        if (!node)
                return;

        free(node->name);
        if (node->value)
                free(node->value);

        for (int i = 0; i < node->children_num; i++) {
                free_tree(node->children[i]);
        }

        if (node->children)
                free(node->children);
        free(node);
}