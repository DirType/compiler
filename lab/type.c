#include "type.h"
#include "symbol.h"
#include "tree.h"

#include <stdlib.h>
#include <string.h>

static Type *type_alloc(TypeKind kind)
{
    Type *type = (Type *)calloc(1, sizeof(Type));
    if (!type) {
        return NULL;
    }
    type->kind = kind;
    return type;
}

Field *field_new(const char *name, Type *type)
{
    Field *field = (Field *)calloc(1, sizeof(Field));
    if (!field) {
        return NULL;
    }

    field->name = dup_string(name);
    field->type = type;
    field->next = NULL;
    return field;
}

Field *field_append(Field *head, Field *node)
{
    Field *cur;

    if (!node) {
        return head;
    }
    if (!head) {
        return node;
    }

    cur = head;
    while (cur->next) {
        cur = cur->next;
    }
    cur->next = node;
    return head;
}

int field_count(const Field *head)
{
    int count = 0;
    const Field *cur = head;
    while (cur) {
        count++;
        cur = cur->next;
    }
    return count;
}

void field_free(Field *field)
{
    Field *cur = field;
    while (cur) {
        Field *next = cur->next;
        free(cur->name);
        type_free(cur->type);
        free(cur);
        cur = next;
    }
}

bool find_field_name(const Field *head, const char *name)
{
    const Field *cur = head;
    while (cur) {
        if (cur->name && name && strcmp(cur->name, name) == 0) {
            return true;
        }
        cur = cur->next;
    }
    return false;
}

Type *type_new_int()
{
    return type_alloc(TYPE_INT);
}

Type *type_new_float()
{
    return type_alloc(TYPE_FLOAT);
}

Type *type_new_array(Type *elem, int dim_count, const int *dims)
{
    if (!elem) {
        return NULL;
    }
    if (dim_count <= 0 || !dims) {
        type_free(elem);
        return NULL;
    }

    Type *type = type_alloc(TYPE_ARRAY);
    if (!type) {
        type_free(elem);
        return NULL;
    }

    type->u.array.elem = elem;
    type->u.array.dim_count = dim_count;

    size_t bytes = (size_t)type->u.array.dim_count * sizeof(int);
    type->u.array.dims = (int *)malloc(bytes);
    if (!type->u.array.dims) {
        type_free(type);
        return NULL;
    }
    memcpy(type->u.array.dims, dims, bytes);

    return type;
}

Type *type_new_struct(const char *tag, Field *fields)
{
    Type *type = type_alloc(TYPE_STRUCT);
    if (!type) {
        field_free(fields);
        return NULL;
    }

    type->u.st.tag = dup_string(tag);
    type->u.st.fields = fields;
    return type;
}

Type *type_new_function(Type *ret, Field *params, int defined)
{

    if (!ret) {
        field_free(params);
        return NULL;
    }

    Type *type = type_alloc(TYPE_FUNCTION);
    if (!type) {
        type_free(ret);
        field_free(params);
        return NULL;
    }

    type->u.fn.ret = ret;
    type->u.fn.params = params;
    type->u.fn.param_cnt = field_count(params);
    type->u.fn.defined = defined ? 1 : 0;
    return type;
}

Type *type_clone(const Type *src)
{
    if (!src) {
        return NULL;
    }

    switch (src->kind) {
    case TYPE_INT:
        return type_new_int();
    case TYPE_FLOAT:
        return type_new_float();
    case TYPE_ARRAY:
        return type_new_array(type_clone(src->u.array.elem), src->u.array.dim_count, src->u.array.dims);
    case TYPE_STRUCT:
        return type_new_struct(src->u.st.tag, field_clone(src->u.st.fields));
    case TYPE_FUNCTION:
        return type_new_function(type_clone(src->u.fn.ret), field_clone(src->u.fn.params), src->u.fn.defined);
    default:
        return NULL;
    }
}

Field *field_clone(const Field *src)
{
    Field *head = NULL;
    Field *tail = NULL;

    while (src) {
        Field *node = field_new(src->name, type_clone(src->type));
        if (!node) {
            field_free(head);
            return NULL;
        }
        if (!head) {
            head = node;
            tail = node;
        } else {
            tail->next = node;
            tail = node;
        }
        src = src->next;
    }

    return head;
}

bool field_equal(const Field *a, const Field *b)
{
    const Field *pa = a;
    const Field *pb = b;

    while (pa && pb) {
        if (!type_equal(pa->type, pb->type)) {
            return false;
        }
        pa = pa->next;
        pb = pb->next;
    }
    return pa == NULL && pb == NULL;
}

const Field *field_find(const Field *head, const char *name)
{
    const Field *cur = head;
    while (cur) {
        if (cur->name && name && strcmp(cur->name, name) == 0) {
            return cur;
        }
        cur = cur->next;
    }
    return NULL;
}

bool type_equal(const Type *a, const Type *b)
{
    if (a == b) {
        return true;
    }
    if (!a || !b) {
        return false;
    }
    if (a->kind != b->kind) {
        return false;
    }

    switch (a->kind) {
    case TYPE_INT:
    case TYPE_FLOAT:
        return true;
    case TYPE_ARRAY:
        return type_equal(a->u.array.elem, b->u.array.elem);
    case TYPE_STRUCT:
        if (a->u.st.tag && b->u.st.tag) {
            return strcmp(a->u.st.tag, b->u.st.tag) == 0;
        }
        return field_equal(a->u.st.fields, b->u.st.fields);
    case TYPE_FUNCTION:
        return type_equal(a->u.fn.ret, b->u.fn.ret) && field_equal(a->u.fn.params, b->u.fn.params);
    default:
        return false;
    }
}

const char *type_kind_name(TypeKind kind)
{
    switch (kind) {
    case TYPE_INT:
        return "INT";
    case TYPE_FLOAT:
        return "FLOAT";
    case TYPE_ARRAY:
        return "ARRAY";
    case TYPE_STRUCT:
        return "STRUCT";
    case TYPE_FUNCTION:
        return "FUNCTION";
    default:
        return "UNKNOWN";
    }
}

int type_size(const Type *type)
{
    if (!type) {
        return 0;
    }
    switch (type->kind) {
    case TYPE_INT:
    case TYPE_FLOAT:
        return 4;
    case TYPE_ARRAY: {
        int elem = type_size(type->u.array.elem);
        int total = elem;
        for (int i = 0; i < type->u.array.dim_count; i++) {
            total *= type->u.array.dims[i];
        }
        return total;
    }
    case TYPE_STRUCT: {
        int total = 0;
        for (const Field *f = type->u.st.fields; f; f = f->next) {
            total += type_size(f->type);
        }
        return total;
    }
    case TYPE_FUNCTION:
        return 0;
    }
    return 0;
}

void type_free(Type *type)
{
    if (!type) {
        return;
    }

    switch (type->kind) {
    case TYPE_ARRAY:
        type_free(type->u.array.elem);
        free(type->u.array.dims);
        break;
    case TYPE_STRUCT:
        free(type->u.st.tag);
        field_free(type->u.st.fields);
        break;
    case TYPE_FUNCTION:
        type_free(type->u.fn.ret);
        field_free(type->u.fn.params);
        break;
    case TYPE_INT:
    case TYPE_FLOAT:
    default:
        break;
    }

    free(type);
}

Type *type_from_specifier(struct TreeNode *specifier)
{
    if (!node_is(specifier, "Specifier"))
        return NULL;

    struct TreeNode *first = node_child(specifier, 0);

    // TYPE → int | float
    if (node_is(first, "TYPE")) {
        if (first->value && strcmp(first->value, "int") == 0)
            return type_new_int();
        if (first->value && strcmp(first->value, "float") == 0)
            return type_new_float();
        return NULL;
    }

    // StructSpecifier → STRUCT Tag
    if (node_is(first, "StructSpecifier")) {
        struct TreeNode *second = node_child(first, 1);

        // STRUCT Tag
        if (node_is(second, "Tag")) {
            struct TreeNode *id_node = node_child(second, 0);
            if (node_is(id_node, "ID") && id_node->value) {
                Symbol *sym = symbol_lookup(id_node->value);
                if (sym && sym->type)
                    return type_clone(sym->type);
            }
            return NULL;
        }
        return NULL;
    }

    return NULL;
}

bool type_contains_struct(const Type *type)
{
    if (!type)
        return false;

    switch (type->kind) {
    case TYPE_STRUCT:
        return true;
    case TYPE_ARRAY:
        return type_contains_struct(type->u.array.elem);
    case TYPE_FUNCTION:
        if (type_contains_struct(type->u.fn.ret))
            return true;
        for (const Field *f = type->u.fn.params; f; f = f->next)
            if (type_contains_struct(f->type))
                return true;
        return false;
    default:
        return false;
    }
}
