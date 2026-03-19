%{
#include <stdio.h>
int comment_depth = 0;
%}

%x COMMENT

digit [0-9]

oct 0[0-7]+
dec [1-9][0-9]*|0
hex 0[xX][0-9a-fA-F]+
oct_err 0[0-9]*[89][0-9]*
hex_err 0[xX][0-9a-fA-F]*[g-zG-Z]+[0-9a-zA-Z]*|0[xX][0-9a-fA-F]*[g-zG-Z]

float [0-9]+\.[0-9]+
float_err [0-9]+\.[0-9]*[a-df-zA-DF-Z_][0-9a-zA-Z_]*|[0-9]+\.

scientific [0-9]*\.[0-9]+[eE][+-]?[0-9]+|[0-9]+\.[eE][+-]?[0-9]+|[0-9]+[eE][+-]?[0-9]+
scientific_err [0-9]+[eE][+-]?[a-zA-Z]|[0-9]+[eE][+-]?|[0-9]*\.[0-9]*[eE][+-]?[a-zA-Z]|[0-9]*\.[0-9]*[eE][+-]?

%%
{scientific} { printf("SCIENTIFIC\n"); } 
{scientific_err} { printf("SCIENTIFIC_ERR\n"); } 

{float} { printf("FLOAT\n"); } 
{float_err} { printf("FLOAT_ERR\n"); } 

{oct} { printf("OCT\n"); } 
{dec} { printf("DEC\n"); } 
{hex} { printf("HEX\n"); } 
{oct_err} { printf("OCT_ERR\n"); } 
{hex_err} { printf("HEX_ERR\n"); } 

"if" { printf("IF\n"); }
"else" { printf("ELSE\n"); }
"while" { printf("WHILE\n"); }
"struct" { printf("STRUCT\n"); }
"return" { printf("RETURN\n"); }

[a-zA-Z_][a-zA-Z0-9_]*  { printf("ID: %s\n", yytext); }

"+" { printf("PLUS\n"); }
"-" { printf("MINUS\n"); }
"*" { printf("MUL STAR\n"); }
"/" { printf("DIV\n"); }
"=" { printf("ASSIGNOP\n"); }
"&&" { printf("AND\n"); }
"||" { printf("OR\n"); }
"." { printf("DOT\n"); }
"!" { printf("NOT\n"); }

"(" { printf("LP\n"); }
")" { printf("RP\n"); }
"[" { printf("LB\n"); }
"]" { printf("RB\n"); }
"{" { printf("LC\n"); }
"}" { printf("RC\n"); }
";" { printf("SEMI\n"); }
"," { printf("COMMA\n"); }
>|<|>=|<=|==|!= { printf("RELOP\n"); }

"//"[^\n]* { /* skip */ }

"/*" {
    comment_depth++;
    BEGIN(COMMENT);
}

<COMMENT>"*/" {
    comment_depth--;
    if (comment_depth == 0) {
        BEGIN(INITIAL);
    }
}

<COMMENT>"/*" { 
    comment_depth++;
    printf("ERROR\n");
}
<COMMENT>[^*/]+ { /* skip */ }
<COMMENT>. { /* skip */ }
<COMMENT>\n { /* skip */ }

[ \t\n]+ { /* skip */ }

. { printf("UNKNOWN: %s\n", yytext); }

%%

int main(int argc, char** argv) { 
    if (argc > 1) { 
        if (!(yyin = fopen(argv[1], "r"))) { 
            perror(argv[1]); 
            return 1;
        }
    }
    while (yylex() != 0);
    return 0;
}
