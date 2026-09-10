%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "diag.h"
#include "tree.h"
int fileno(FILE *stream);
#include "lex.yy.c"
extern FILE *yyin;
extern int yylineno;
extern int yychar;
int yylex();
void yyerror(const char *msg);
void report_error_a(int line, int col, const char *detail);
void report_error_b(int line);
void flush_errors_sorted();
int error_count = 0;
int error_lineno = 0;
int last_error_line = -1;
int last_lexical_error_line = -1;
#define MAX_REPORTED_LINE 65536
#define MAX_ERROR_MSG_LEN 256
unsigned char reported_a_line[MAX_REPORTED_LINE] = {0};
unsigned char reported_b_line[MAX_REPORTED_LINE] = {0};
int reported_a_col[MAX_REPORTED_LINE] = {0};
int reported_b_col[MAX_REPORTED_LINE] = {0};
char a_error_msg[MAX_REPORTED_LINE][MAX_ERROR_MSG_LEN] = {{0}};
char b_error_msg[MAX_REPORTED_LINE][MAX_ERROR_MSG_LEN] = {{0}};
char pending_bison_msg[MAX_ERROR_MSG_LEN] = {0};

TreeNode *root;

#define YYSTYPE TreeNode*

//#define DEBUG_SYN
#ifdef DEBUG_SYN
extern int yydebug;
#define YYDEBUG 1
#endif

#define LOG_ERROR_B(line) \
    if ((line) >= 0 && (line) < MAX_REPORTED_LINE && \
        !reported_b_line[(line)] && \
        !reported_a_line[(line)]) { \
        error_count++; \
        reported_b_line[(line)] = 1; \
        reported_b_col[(line)] = yylloc.first_column; \
        last_error_line = (line); \
        if (pending_bison_msg[0] != '\0') { \
            snprintf(b_error_msg[(line)], MAX_ERROR_MSG_LEN, "%s", pending_bison_msg); \
        } else { \
            snprintf(b_error_msg[(line)], MAX_ERROR_MSG_LEN, "illegal syntax format"); \
        } \
        pending_bison_msg[0] = '\0'; \
    } else { \
        pending_bison_msg[0] = '\0'; \
    }

#define LOG_ERROR_B_UNLESS_LEXICAL(line) \
    if ((line) != last_lexical_error_line) { \
        LOG_ERROR_B(line); \
    }
%}

%define api.value.type {TreeNode*}
%define parse.trace
%define parse.error verbose

%locations

%token TYPE STRUCT
%token INT FLOAT FLOAT_ERR
%token IF ELSE WHILE RETURN
%token PLUS MINUS STAR DIV ASSIGNOP
%token AND OR 
%token NOT UMINUS
%token LP RP LB RB LC RC 
%token SEMI COMMA DOT
%token RELOP ID
%token OCT_ERR HEX_ERR

%locations

%right ASSIGNOP
%left OR
%left AND
%left RELOP
%left PLUS MINUS
%left STAR DIV
%right UMINUS NOT
%left LB DOT
%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE

%%

// high level definitions
Program : ExtDefList { root = create_syntax("Program", @$.first_line);
        if ($1) add_child(root, $1);
        $$ = root;
        };

ExtDefList : ExtDef ExtDefList { TreeNode *node = create_syntax("ExtDefList", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | { $$ = create_empty(); };

ExtDef : Specifier ExtDecList SEMI { TreeNode *node = create_syntax("ExtDef", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Specifier SEMI { TreeNode *node = create_syntax("ExtDef", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | STRUCT SEMI { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | Specifier FunDec CompSt { TreeNode *node = create_syntax("ExtDef", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Specifier FunDec SEMI {  TreeNode *node = create_syntax("ExtDef", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
    }
    | error SEMI { LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | error ID { LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line); yyerrok; $$ = create_empty(); }
    | error INT { LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line); yyerrok; $$ = create_empty(); }
    | error FLOAT { LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line); yyerrok; $$ = create_empty(); };

ExtDecList : VarDec { TreeNode *node = create_syntax("ExtDecList", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | VarDec COMMA ExtDecList { TreeNode *node = create_syntax("ExtDecList", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | VarDec COMMA error { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; }
    | VarDec ASSIGNOP error { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; }
    | VarDec ASSIGNOP error COMMA ExtDecList { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; };

// Specifiers
Specifier : TYPE { TreeNode *node = create_syntax("Specifier", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | StructSpecifier { TreeNode *node = create_syntax("Specifier", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        };

StructSpecifier : STRUCT OptTag LC DefList RC { TreeNode *node = create_syntax("StructSpecifier", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2 && !$2->is_empty) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4 && !$4->is_empty) add_child(node, $4);
        if ($5) add_child(node, $5);
        $$ = node;
        }
    | STRUCT Tag { TreeNode *node = create_syntax("StructSpecifier", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        };

OptTag : ID { TreeNode *node = create_syntax("OptTag", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | IF { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | ELSE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | WHILE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | RETURN { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | STRUCT { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | TYPE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | { $$ = create_empty(); };

Tag : ID { TreeNode *node = create_syntax("Tag", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | IF { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | ELSE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | WHILE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | RETURN { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | STRUCT { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | TYPE { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); };

// Declarators
VarDec : ID { TreeNode *node = create_syntax("VarDec", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | VarDec LB INT RB { TreeNode *node = create_syntax("VarDec", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4) add_child(node, $4);
        $$ = node;
        }
    | VarDec LB error RB { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; };

FunDec : ID LP VarList RP { TreeNode *node = create_syntax("FunDec", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3 && !$3->is_empty) add_child(node, $3);
        if ($4) add_child(node, $4);
        $$ = node;
        }
    | ID LP error RP { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | ID LP RP { TreeNode *node = create_syntax("FunDec", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | TYPE LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | TYPE LP VarList RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | IF LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | ELSE LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | WHILE LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | RETURN LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); }
    | STRUCT LP RP { LOG_ERROR_B(@$.first_line); $$ = create_empty(); };

VarList : ParamDec COMMA VarList { TreeNode *node = create_syntax("VarList", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | ParamDec COMMA error VarList { LOG_ERROR_B(@$.first_line); yyerrok; $$ = $4; }
    | ParamDec COMMA error { LOG_ERROR_B(@$.first_line); yyerrok; $$ = $1; }
    | error COMMA VarList { LOG_ERROR_B(@$.first_line); yyerrok; $$ = $3; }
    | error { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); }
    | ParamDec { TreeNode *node = create_syntax("VarList", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        };

ParamDec : Specifier VarDec { TreeNode *node = create_syntax("ParamDec", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | Specifier { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); };

// statements
CompSt : LC DefList StmtList RC { TreeNode *node = create_syntax("CompSt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2 && !$2->is_empty) add_child(node, $2);
        if ($3 && !$3->is_empty) add_child(node, $3);
        if ($4) add_child(node, $4);
        $$ = node;
        }
    | error RC { yyerrok; yyclearin; $$ = create_empty(); };

StmtList : Stmt StmtList { TreeNode *node = create_syntax("StmtList", @1.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | error StmtList {
        if (!(yychar == RC && yylineno == @$.first_line + 1 && @$.first_line == last_error_line + 1)) {
        LOG_ERROR_B(@$.first_line);
        }
        yyerrok;
        $$ = $2;
        }
    | { $$ = create_empty(); };

Stmt : Exp SEMI { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | Exp error { LOG_ERROR_B(@1.first_line); yyerrok; $$ = create_empty(); }
    | CompSt { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | RETURN Exp SEMI { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | RETURN Exp error { LOG_ERROR_B(@3.first_line); yyerrok; $$ = create_empty(); }
    | IF LP error RP Stmt ELSE Stmt { LOG_ERROR_B(@3.first_line); yyerrok; $$ = create_empty(); }
    | IF LP Exp RP Stmt %prec LOWER_THAN_ELSE { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4) add_child(node, $4);
        if ($5) add_child(node, $5);
        $$ = node;
        }
    | IF LP Exp RP Stmt ELSE Stmt { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4) add_child(node, $4);
        if ($5) add_child(node, $5);
        if ($6) add_child(node, $6);
        if ($7) add_child(node, $7);
        $$ = node;
        }
    | WHILE LP Exp RP Stmt { TreeNode *node = create_syntax("Stmt", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4) add_child(node, $4);
        if ($5) add_child(node, $5);
        $$ = node;
        }
    | error SEMI { LOG_ERROR_B(@$.first_line); yyerrok; $$ = create_empty(); };

// local definitions
DefList : Def DefList { TreeNode *node = create_syntax("DefList", @1.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | error DefList { LOG_ERROR_B(@1.first_line); yyerrok; $$ = $2; }
    | { $$ = create_empty(); };

Def : Specifier DecList SEMI { TreeNode *node = create_syntax("Def", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | StructSpecifier SEMI { LOG_ERROR_B(@2.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | Specifier SEMI { TreeNode *node = create_syntax("Def", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | STRUCT SEMI { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | error SEMI { yyerrok; yyclearin; $$ = create_empty(); };

DecList : Dec { TreeNode *node = create_syntax("DecList", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | Dec COMMA DecList { TreeNode *node = create_syntax("DecList", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Dec COMMA error { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; };

Dec : VarDec { TreeNode *node = create_syntax("Dec", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | VarDec ASSIGNOP Exp { TreeNode *node = create_syntax("Dec", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | VarDec ASSIGNOP error {
        LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line);
        yyerrok;
        $$ = create_empty();
        }
    | error {
        if (yychar != RC) {
        LOG_ERROR_B_UNLESS_LEXICAL(@$.first_line);
        }
        yyerrok; yyclearin; $$ = create_empty();};

Exp : Exp ASSIGNOP Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp AND Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp OR Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp RELOP Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp PLUS Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp MINUS Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp STAR Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp DIV Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | LP Exp RP { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | MINUS Exp %prec UMINUS { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | NOT Exp { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        $$ = node;
        }
    | ID LP Args RP { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3 && !$3->is_empty) add_child(node, $3);
        if ($4) add_child(node, $4);
        $$ = node;
        }
    | ID LP error RP { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | ID LP RP { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp LB Exp RB { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        if ($4) add_child(node, $4);
        $$ = node;
        }
    | Exp DOT ID { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | ID { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | INT { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | FLOAT { TreeNode *node = create_syntax("Exp", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        }
    | FLOAT DOT FLOAT { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | FLOAT DOT INT { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | INT DOT FLOAT { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); }
    | INT DOT INT { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = create_empty(); };

Args : Exp COMMA Args { TreeNode *node = create_syntax("Args", @$.first_line);
        if ($1) add_child(node, $1);
        if ($2) add_child(node, $2);
        if ($3) add_child(node, $3);
        $$ = node;
        }
    | Exp COMMA error { LOG_ERROR_B(@$.first_line); yyerrok; yyclearin; $$ = $1; }
    | Exp { TreeNode *node = create_syntax("Args", @$.first_line);
        if ($1) add_child(node, $1);
        $$ = node;
        };


%%
void yyerror(const char *msg) {
    if (msg) {
        snprintf(pending_bison_msg, MAX_ERROR_MSG_LEN, "%s", msg);
    }
    error_count++;
}

void report_error_a(int line, int col, const char *detail) {
    last_lexical_error_line = line;
    if (line >= 0 && line < MAX_REPORTED_LINE && !reported_a_line[line]) {
        reported_a_line[line] = 1;
        reported_a_col[line] = col;
        if (detail && detail[0] != '\0') {
            snprintf(a_error_msg[line], MAX_ERROR_MSG_LEN, "invalid token \"%s\"", detail);
        } else {
            snprintf(a_error_msg[line], MAX_ERROR_MSG_LEN, "invalid lexical token");
        }
        error_count++;
    }
}

void report_error_b(int line) {
    LOG_ERROR_B(line);
}

void flush_errors_sorted() {
    int line;
    for (line = 1; line < MAX_REPORTED_LINE; line++) {
        if (reported_b_line[line]) {
            diag_report(line, reported_b_col[line], "B", "%s", b_error_msg[line]);
            continue;
        }
        if (reported_a_line[line]) {
            diag_report(line, reported_a_col[line], "A", "%s", a_error_msg[line]);
        }
    }
}

