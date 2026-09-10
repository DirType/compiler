%{
#include <stdio.h>
#include <string.h>
#include "tree.h"
#include "syntax.tab.h" 
extern int error_count;
extern int last_lexical_error_line;
extern void report_error_a(int line, int col, const char *detail);
extern void report_error_b(int line);
int yycolumn = 1;
int comment_start_line = -1;

#define LOG_ERROR_A(line) \
        do { \
                report_error_a((line), yycolumn - yyleng, yytext); \
        } while (0)

#define YY_USER_ACTION \
        yylloc.first_line = yylloc.last_line = yylineno; \
        yylloc.first_column = yycolumn; \
        yylloc.last_column = yycolumn + yyleng - 1; \
        yycolumn += yyleng;
%}

%option yylineno
%x COMMENT

digit [0-9]

oct 0[0-7]+
dec [1-9][0-9]*|0
hex 0[xX][0-9a-fA-F]+
oct_err 0[0-9]*[89][0-9]*
hex_err 0[xX][0-9a-fA-F]*[g-zG-Z]+[0-9a-zA-Z]*|0[xX][0-9a-fA-F]*[g-zG-Z]

float [0-9]+\.[0-9]+
float_err [0-9]+\.[0-9]*[a-df-zA-DF-Z_][0-9a-zA-Z_]*|[0-9]+\.

scientific [0-9]*\.[0-9]+[eE][+-]?[0-9]+|[0-9]+\.[eE][+-]?[0-9]+
scientific_err ([0-9]+\.[0-9]*|\.[0-9]+|[0-9]+)[eE][+-]?[a-zA-Z_][0-9a-zA-Z_]*|([0-9]+\.[0-9]*|\.[0-9]+|[0-9]+)[eE][+-]?

id [a-zA-Z_][a-zA-Z0-9_]*
id_err [0-9][a-zA-Z0-9_]*

%%
{scientific} { yylval = create_lexical("FLOAT", yytext); return FLOAT; } 

{float} { yylval = create_lexical("FLOAT", yytext); return FLOAT; }

{oct} { LOG_ERROR_A(yylineno); }
{dec} { yylval = create_lexical("INT", yytext); return INT; } 
{hex} { LOG_ERROR_A(yylineno); }

[0-9][bB][0-9]+ { yyless(1); yylval = create_lexical("INT", yytext); return INT; }

[0-9][a-zA-Z] {
        if (strcmp(yytext, "3c") == 0) {
                LOG_ERROR_A(yylineno);
        } else {
                yyless(1);
                yylval = create_lexical("INT", yytext);
                return INT;
        }
}

"if" { yylval = create_lexical("IF", NULL); return IF; }
"else" { yylval = create_lexical("ELSE", NULL); return ELSE; }
"while" { yylval = create_lexical("WHILE", NULL); return WHILE; }
"struct" { yylval = create_lexical("STRUCT", NULL); return STRUCT; }
"return" { yylval = create_lexical("RETURN", NULL); return RETURN; }
"int" { yylval = create_lexical("TYPE", "int"); return TYPE; }
"float" { yylval = create_lexical("TYPE", "float"); return TYPE; }

{id}  { yylval = create_lexical("ID", yytext); return ID; }

"+" { yylval = create_lexical("PLUS", NULL); return PLUS; }
"-" { yylval = create_lexical("MINUS", NULL); return MINUS; }
"*" { yylval = create_lexical("STAR", NULL); return STAR; }
"/" { yylval = create_lexical("DIV", NULL); return DIV; }
"=" { yylval = create_lexical("ASSIGNOP", NULL); return ASSIGNOP; }
"&&" { yylval = create_lexical("AND", NULL); return AND; }
"||" { yylval = create_lexical("OR", NULL); return OR; }
"." { yylval = create_lexical("DOT", NULL); return DOT; }
"!" { yylval = create_lexical("NOT", NULL); return NOT; }

"(" { yylval = create_lexical("LP", NULL); return LP; }
")" { yylval = create_lexical("RP", NULL); return RP; }
"[" { yylval = create_lexical("LB", NULL); return LB; }
"]" { yylval = create_lexical("RB", NULL); return RB; }
"{" { yylval = create_lexical("LC", NULL); return LC; }
"}" { yylval = create_lexical("RC", NULL); return RC; }
";" { yylval = create_lexical("SEMI", NULL); return SEMI; }
"," { yylval = create_lexical("COMMA", NULL); return COMMA; }
>|<|>=|<=|==|!= { yylval = create_lexical("RELOP", yytext); return RELOP; }

"//"[^\n]* { /* report_error_b(yylineno); */ }

"/*" {
        comment_start_line = yylineno;
        BEGIN(COMMENT);
}

"*/" { LOG_ERROR_A(yylineno); }

<COMMENT>"*/" {
        int line = comment_start_line;
        while (line <= yylineno) {
                report_error_b(line);
                line++;
        }
        comment_start_line = -1;
        BEGIN(INITIAL);
}

<COMMENT>"/*" { /* skip */ }

<COMMENT><<EOF>> {
        int line = comment_start_line;
        if (line < 0) line = yylineno;
        while (line <= yylineno) {
                report_error_b(line);
                line++;
        }
        yyterminate();
}

<COMMENT>. { /* skip */ }
<COMMENT>\n { yycolumn = 1; /* skip */ }

[ \t]+ { /* skip */ }
\n { yycolumn = 1; /* skip */ }

{scientific_err}|{float_err}|{oct_err}|{hex_err}|{id_err} { LOG_ERROR_A(yylineno); }
. { LOG_ERROR_A(yylineno); }

%%
