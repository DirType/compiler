.PHONY: all build run clean

all: build run

build: scanner

scanner: lex.yy.c
	gcc lex.yy.c -lfl -o scanner

lex.yy.c: lexical.l
	flex lexical.l

run: scanner
	./scanner test.cmm

clean:
	rm -f lex.yy.c scanner
