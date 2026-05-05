CC       := gcc
CFLAGS   := -std=c99 -Wall -Wextra -MMD -MP
LDFLAGS  :=
LDLIBS   := -lfl

BISON    := bison
FLEX     := flex

TARGET   := parser
INPUT    ?= test.cmm

USER_SRCS := $(filter-out syntax.tab.c lex.yy.c, $(wildcard *.c))
SRCS      := $(USER_SRCS) syntax.tab.c
OBJS      := $(SRCS:.c=.o)
DEPS      := $(OBJS:.o=.d)

GENERATED := lex.yy.c syntax.tab.c syntax.tab.h syntax.output

.PHONY: all build run clean clean-intermediate

all: build run

build: $(TARGET) clean-intermediate

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

syntax.tab.c syntax.tab.h: syntax.y
	$(BISON) -o syntax.tab.c -d -v syntax.y

lex.yy.c: lexical.l syntax.tab.h
	$(FLEX) -o $@ lexical.l

# syntax.tab.c includes lex.yy.c directly, so ensure lexer is generated first.
syntax.tab.o: lex.yy.c

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET) $(INPUT)

clean:
	rm -f $(TARGET) $(OBJS) $(DEPS) $(GENERATED) *~

clean-intermediate:
	rm -f $(OBJS) $(DEPS) $(GENERATED)

-include $(DEPS)