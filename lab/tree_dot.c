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
static int g_fold = 0;

static void emit_prefix(FILE *out, const char *prefix)
{
    if (prefix && prefix[0]) {
        dot_escape(out, prefix);
        fputs(" / ", out);
    }
}

static void tree_dot_node(FILE *out, TreeNode *node, int parent_id, const char *prefix)
{
    int cur, i;

    if (!node || node->is_empty)
        return;

    /* 折叠模式：语法节点只有一个子节点时，跳过它，把名字累积到前缀 */
    if (g_fold && node->type == 1 && node->children_num == 1) {
        char buf[512];
        if (prefix && prefix[0])
            snprintf(buf, sizeof buf, "%s / %s", prefix, node->name);
        else
            snprintf(buf, sizeof buf, "%s", node->name);
        tree_dot_node(out, node->children[0], parent_id, buf);
        return;
    }

    cur = g_id++;

    if (node->type == 1) { /* 语法节点 */
        fprintf(out, "  n%d [shape=box, style=rounded, label=\"", cur);
        emit_prefix(out, prefix);
        dot_escape(out, node->name);
        fprintf(out, " (%d)\"];\n", node->lineno);
    } else { /* 词法节点 */
        fprintf(out, "  n%d [shape=ellipse, label=\"", cur);
        emit_prefix(out, prefix);
        dot_escape(out, node->name);
        if (node->value) {
            fprintf(out, ": ");
            dot_escape(out, node->value);
        }
        fprintf(out, "\"];\n");
    }

    if (parent_id >= 0)
        fprintf(out, "  n%d -> n%d;\n", parent_id, cur);

    for (i = 0; i < node->children_num; i++)
        tree_dot_node(out, node->children[i], cur, NULL);
}

static void tree_dot_common(FILE *out, TreeNode *root, int fold)
{
    g_id = 0;
    g_fold = fold;
    fprintf(out, "digraph AST {\n");
    fprintf(out, "  rankdir=TB;\n");
    fprintf(out, "  node [fontname=\"monospace\"];\n");
    tree_dot_node(out, root, -1, NULL);
    fprintf(out, "}\n");
}

void tree_dot(FILE *out, TreeNode *root)
{
    tree_dot_common(out, root, 0);
}

void tree_dot_folded(FILE *out, TreeNode *root)
{
    tree_dot_common(out, root, 1);
}
