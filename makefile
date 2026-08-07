# makefile
# NLang Project
# Copyright(C) 2026 NLang Developer kljj04

TARGET      = $(HOME)/바탕화면/NLang/NLang/interpreter/NLang

CC          = clang

CFLAGS      = -Wall -Wextra \
			  -std=c11 -I$(CURDIR)/include \
			  -g -Wno-unused-parameter \
			  -Isrc/include \
			  -Isrc/common

LDFLAGS     = -fuse-ld=lld -Wl,-e,NMain -nostartfiles

MAKEFLAGS  += --no-print-directory --silent

CYAN       := \033[36m
YELLOW     := \033[33m
GREEN      := \033[32m
RESET      := \033[0m

MKDIR_P      = mkdir -p $(1)
RM_RF        = rm -rf $(1)
PRINT_YELLOW = printf '%b\n' '$(YELLOW)$(1)$(RESET)'
PRINT_CYAN   = printf '%b\n' '$(CYAN)$(1)$(RESET)'
PRINT_GREEN  = printf '%b\n' '$(GREEN)$(1)$(RESET)'

.PHONY: all clean compile link

rwildcard    = $(foreach d,$(wildcard $1/*),$(call rwildcard,$d,$2)) $(wildcard $1/$2)

SRCS         = $(call rwildcard,src,*.c)
OBJS         = $(patsubst src/%.c,build/obj/%.o,$(SRCS))

all:
	@$(call PRINT_YELLOW,    [*] compile:)
	@$(MAKE) compile
	@$(call PRINT_CYAN,        [*] Success)
	@$(call PRINT_YELLOW,    [*] link:)
	@$(MAKE) link
	@$(call PRINT_CYAN,        [*] Success)
	@$(call PRINT_GREEN,    [*] Done.)

compile: $(OBJS)

link: $(TARGET)

$(TARGET): $(OBJS)
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(OBJS) -o $@ $(CFLAGS) $(LDFLAGS)

build/obj/%.o: src/%.c
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@$(call RM_RF,build)
	@$(call RM_RF,$(TARGET))