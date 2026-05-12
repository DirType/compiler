#ifndef TYPE_H
#define TYPE_H

#include "util.h"

struct TreeNode;

typedef enum {
    TYPE_INT,
    TYPE_FLOAT,
    TYPE_ARRAY,
    TYPE_STRUCT,
    TYPE_FUNCTION
} TypeKind;

typedef struct Type Type;
typedef struct Field Field;

struct Field {
    char *name; // 域名/形参名
    Type *type; // 该域的类型
    Field *next;
};

struct Type {
    TypeKind kind;
    union {
        struct {
            Type *elem;    // 元素类型
            int dim_count; // 维数
            int *dims;     // 各维长度，可选
        } array;
        struct {
            char *tag;     // 结构体名，匿名可用隐藏名
            Field *fields; // 域列表
        } st;
        struct {
            Type *ret;     // 返回类型
            Field *params; // 形参类型链
            int param_cnt;
            int defined; // 是否是定义(为3.1/18/19预留也可用)
        } fn;
    } u;
};

Field *field_new(const char *name, Type *type);
Field *field_append(Field *head, Field *node);
Field *field_clone(const Field *src);
int field_count(const Field *head);
void field_free(Field *field);
bool field_equal(const Field *a, const Field *b);
const Field *field_find(const Field *head, const char *name);
bool find_field_name(const Field *head, const char *name);

Type *type_new_int();
Type *type_new_float();
Type *type_new_array(Type *elem, int dim_count, const int *dims);
Type *type_new_struct(const char *tag, Field *fields);
Type *type_new_function(Type *ret, Field *params, int defined);

Type *type_clone(const Type *src);
bool type_equal(const Type *a, const Type *b);
const char *type_kind_name(TypeKind kind);
int type_size(const Type *type);
void type_free(Type *type);
Type *type_from_specifier(struct TreeNode *specifier);
bool type_contains_struct(const Type *type);

#endif