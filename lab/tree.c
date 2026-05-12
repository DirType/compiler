#include "tree.h"
#include "util.h"

void free_tree(TreeNode *node);

static int ptr_array_push(void ***items, int *size, int *capacity, void *item)
{
    int new_capacity;
    void **new_items;

    if (!items || !size || !capacity)
        return 0;

    if (*size >= *capacity) {
        new_capacity = (*capacity == 0) ? 8 : (*capacity * 2);
        new_items = (void **)realloc(*items, sizeof(void *) * (size_t)new_capacity);
        if (!new_items)
            return 0;
        *items = new_items;
        *capacity = new_capacity;
    }

    (*items)[*size] = item;
    (*size)++;
    return 1;
}

TreeNode *create_syntax(const char *name, int lineno)
{
    TreeNode *node = (TreeNode *)malloc(sizeof(TreeNode));
    node->name = dup_string(name);
    node->lineno = lineno;
    node->value = NULL;
    node->children_num = 0;
    node->children_cap = 0;
    node->children = NULL;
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
    node->children_cap = 0;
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
    node->children_cap = 0;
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
    if (!ptr_array_push((void ***)&parent->children,
                        &parent->children_num,
                        &parent->children_cap,
                        child)) {
        free_tree(child);
    }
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

bool node_is(TreeNode *node, const char *name)
{
    return node && name && strcmp(node->name, name) == 0;
}

TreeNode *node_child(TreeNode *node, int idx)
{
    if (!node || idx < 0 || idx >= node->children_num)
        return NULL;
    return node->children[idx];
}

TreeNode *tree_get_vardec_id(TreeNode *vardec)
{
    if (!node_is(vardec, "VarDec")) {
        return NULL;
    }

    TreeNode *cur = vardec;
    while (node_is(cur, "VarDec") && cur->children_num == 4 && node_is(node_child(cur, 1), "LB")) {
        cur = node_child(cur, 0);
    }

    if (!node_is(cur, "VarDec") || cur->children_num != 1) {
        return NULL;
    }

    TreeNode *id = node_child(cur, 0);
    if (!node_is(id, "ID")) {
        return NULL;
    }

    return id;
}
