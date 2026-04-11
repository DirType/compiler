.PHONY: all build run clean

all: build run

build: parser

parser: syntax.tab.o tree.o main.o
	gcc -o parser tree.o syntax.tab.o main.o -lfl

lex.yy.c: lexical.l syntax.tab.h
	flex -o lex.yy.c lexical.l

syntax.tab.c syntax.tab.h: syntax.y
	bison -o syntax.tab.c -d -v syntax.y

syntax.tab.o: syntax.tab.c lex.yy.c
	gcc -std=c99 -c syntax.tab.c -o syntax.tab.o

tree.o: tree.c tree.h
	gcc -std=c99 -c tree.c -o tree.o

main.o: main.c tree.h
	gcc -std=c99 -c main.c -o main.o

run: parser
	./parser test.cmm

clean:
	rm -f parser lex.yy.c syntax.tab.c syntax.tab.h syntax.output
	rm -f tree.o main.o syntax.tab.o lex.yy.o tree.d main.d
	rm -f lex.yy.c syntax.tab.c syntax.tab.h
	rm -f *~