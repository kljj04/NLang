# makefile
# NLang Project
# Copyright(C) 2026 NLang Developer kljj04

TARGET_DIR   = $(CURDIR)/NLang/interpreter

TARGET_LINUX = $(TARGET_DIR)/nlang
TARGET_WIN   = $(TARGET_DIR)/nlang.exe
LEGACY_TARGET_LINUX = $(TARGET_DIR)/NLang
LEGACY_TARGET_WIN   = $(TARGET_DIR)/NLang.exe

CC = clang

CFLAGS = -Wall -Wextra \
		 -std=c11 -I$(CURDIR)/include \
		 -g -Wno-unused-parameter \
		 -Isrc/include \
		 -Isrc/common

WIN_TARGET_FLAG = --target=x86_64-w64-mingw32

LDFLAGS_LINUX = -fuse-ld=lld
LDFLAGS_WIN   = $(WIN_TARGET_FLAG) -fuse-ld=lld

MAKEFLAGS += --no-print-directory --silent

CYAN   := \033[36m
YELLOW := \033[33m
GREEN  := \033[32m
RESET  := \033[0m

PRINT_YELLOW = printf '%b\n' '$(YELLOW)$(1)$(RESET)'
PRINT_CYAN   = printf '%b\n' '$(CYAN)$(1)$(RESET)'
PRINT_GREEN  = printf '%b\n' '$(GREEN)$(1)$(RESET)'

rwildcard = $(foreach d,$(wildcard $1/*),$(call rwildcard,$d,$2)) $(wildcard $1/$2)

SRCS = $(call rwildcard,src,*.c)
DEPS = $(call rwildcard,src,*.h) $(call rwildcard,src,*.inc)

OBJS_LINUX = $(patsubst src/%.c,build/obj/linux/%.o,$(SRCS))
OBJS_WIN   = $(patsubst src/%.c,build/obj/windows/%.o,$(SRCS))

ifeq ($(OS),Windows_NT)

	HOST_OS = windows

	MKDIR_P = powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path '$(1)' | Out-Null"
	RM_RF   = powershell -NoProfile -Command "if (Test-Path '$(1)') { Remove-Item -Recurse -Force '$(1)' }"

	BUILD_OBJS    = $(OBJS_WIN)
	BUILD_TARGETS = $(TARGET_WIN)

else

	UNAME_S := $(shell uname -s)

	ifeq ($(UNAME_S),Linux)

		HOST_OS = linux

		MKDIR_P = mkdir -p $(1)
		RM_RF   = rm -rf $(1)

		BUILD_OBJS    = $(OBJS_LINUX) $(OBJS_WIN)
		BUILD_TARGETS = $(TARGET_LINUX) $(TARGET_WIN)

	else

		$(error Unsupported host OS: $(UNAME_S))

	endif

endif

.PHONY: all clean compile link

all:
	@$(call PRINT_YELLOW,    [*] compile:)
	@$(MAKE) compile
	@$(call PRINT_CYAN,        [*] Success)
	@$(call PRINT_YELLOW,    [*] link:)
	@$(MAKE) link
	@$(call PRINT_CYAN,        [*] Success)
	@$(call PRINT_GREEN,    [*] Done.)

compile: $(BUILD_OBJS)

link: $(BUILD_TARGETS)

build/obj/linux/%.o: src/%.c $(DEPS)
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(CFLAGS) -c $< -o $@

build/obj/windows/%.o: src/%.c $(DEPS)
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(WIN_TARGET_FLAG) $(CFLAGS) -c $< -o $@

$(TARGET_LINUX): $(OBJS_LINUX)
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(OBJS_LINUX) -o $@ $(CFLAGS) $(LDFLAGS_LINUX)

$(TARGET_WIN): $(OBJS_WIN)
	@$(call MKDIR_P,$(dir $@))
	@$(CC) $(OBJS_WIN) -o $@ $(CFLAGS) $(LDFLAGS_WIN)

clean:
	@$(call RM_RF,build)
	@$(call RM_RF,$(TARGET_LINUX))
	@$(call RM_RF,$(TARGET_WIN))
	@$(call RM_RF,$(LEGACY_TARGET_LINUX))
	@$(call RM_RF,$(LEGACY_TARGET_WIN))
