#include "tree_dot.h"

#include <stdio.h>

static void dot_escape(FILE *out, const char *s)
{
    if (!s)
        return;
    for (; *s; s++) {
        switch (*s) {
        case '\\':
            fputs("\\\\", out);
            break;
        case '"':
            fputs("\\\"", out);
            break;
        case '\n':
            fputs("\\n", out);
            break;
        default:
            fputc(*s, out);
        }
    }
}

static int g_id = 0;

/* 递归输出节点，返回该节点分配的 id；未输出（空）返回 -1。 */
static int tree_dot_node(FILE *out, TreeNode *node)
{
    int cur, child_id, i;

    if (!node || node->is_empty)
        return -1;

    cur = g_id++;

    if (node->type == 1) { /* 语法节点 */
        fprintf(out, "  n%d [shape=box, style=rounded, label=\"", cur);
        dot_escape(out, node->name);
        fprintf(out, " (%d)\"];\n", node->lineno);
    } else { /* 词法节点 */
        fprintf(out, "  n%d [shape=ellipse, label=\"", cur);
        dot_escape(out, node->name);
        if (node->value) {
            fprintf(out, ": ");
            dot_escape(out, node->value);
        }
        fprintf(out, "\"];\n");
    }

    for (i = 0; i < node->children_num; i++) {
        child_id = tree_dot_node(out, node->children[i]);
        if (child_id >= 0)
            fprintf(out, "  n%d -> n%d;\n", cur, child_id);
    }

    return cur;
}

void tree_dot(FILE *out, TreeNode *root)
{
    g_id = 0;
    fprintf(out, "digraph AST {\n");
    fprintf(out, "  rankdir=TB;\n");
    fprintf(out, "  node [fontname=\"monospace\"];\n");
    tree_dot_node(out, root);
    fprintf(out, "}\n");
}
