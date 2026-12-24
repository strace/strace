# Copyright (c) 2021 Dmitry V. Levin <ldv@strace.io>
# Copyright (c) 2021 The strace developers.
# All rights reserved.
#
# SPDX-License-Identifier: LGPL-2.1-or-later

CPPFLAGS = -std=gnu99 -O2 -D_GNU_SOURCE=1 -Wall -Wextra
TARGET = gen
OBJ = parse.tab.o lex.yy.o ast.o codegen.o symbols.o preprocess.o xmalloc.o
DEPS = $(OBJ:.o=.d)

GEN_IN = hdio.def
GEN_OUT_DIR=../../src/gen
GEN_OUT = $(patsubst %.def,$(GEN_OUT_DIR)/gen_%.c,$(GEN_IN))

all: $(TARGET) $(GEN_OUT)

$(GEN_OUT_DIR)/gen_%.c: defs/%.def $(TARGET)
	mkdir -p $(GEN_OUT_DIR)
	./gen $< $@

gen: $(OBJ)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@

lex.yy.c: lex.l parse.tab.h
	flex $<

# Multi-target pattern rules share one recipe even on older GNU Make.
# Also regenerate the pair when only the surviving output is requested.
ifneq ($(words $(wildcard parse.tab.c parse.tab.h)),2)
.PHONY: parser-output-missing
parser_force = parser-output-missing
endif

# Keep both outputs when make reaches them via the included .d files.
parse.tab.c parse.tab.h:

%.tab.c %.tab.h: %.y $(parser_force)
	bison -d $<

clean:
	$(RM) $(TARGET) $(OBJ) $(DEPS) \
		parse.tab.c parse.tab.h lex.yy.c

%.d: %.c
	$(CC) -MM $(CPPFLAGS) $< -o $@

$(DEPS): parse.tab.h

ifneq ($(MAKECMDGOALS),clean)
-include $(DEPS)
endif
