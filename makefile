# makefile
# N Bootstrap Project
# Copyright(C) 2026 NLang Developer kljj04

NLANG_ON_PATH := $(shell command -v nlang 2>/dev/null)
NLANG ?= $(if $(NLANG_ON_PATH),$(NLANG_ON_PATH),../NLang/NLang/interpreter/nlang)

BUILD_DIR = build
BUNDLE    = $(BUILD_DIR)/nbootstrap.bundle.n
TARGET    = $(BUILD_DIR)/nlang
ENTRY     = nsrc/main.n
RUN_ARGS ?= fixtures/input.n

rwildcard = $(foreach d,$(wildcard $1/*),$(call rwildcard,$d,$2)) $(wildcard $1/$2)

NSRCS = $(sort $(call rwildcard,nsrc,*.n))
TESTS = $(sort $(wildcard tests/*.n))

MAKEFLAGS += --no-print-directory --silent

CYAN   := \033[36m
YELLOW := \033[33m
GREEN  := \033[32m
RESET  := \033[0m

PRINT_YELLOW = printf '%b\n' '$(YELLOW)$(1)$(RESET)'
PRINT_CYAN   = printf '%b\n' '$(CYAN)$(1)$(RESET)'
PRINT_GREEN  = printf '%b\n' '$(GREEN)$(1)$(RESET)'

ifeq ($(OS),Windows_NT)
	MKDIR_P = powershell -NoProfile -Command "New-Item -ItemType Directory -Force -Path '$(1)' | Out-Null"
	RM_RF   = powershell -NoProfile -Command "if (Test-Path '$(1)') { Remove-Item -Recurse -Force '$(1)' }"
	TOUCH   = powershell -NoProfile -Command "New-Item -ItemType File -Force -Path '$(1)' | Out-Null"
else
	MKDIR_P = mkdir -p $(1)
	RM_RF   = rm -rf $(1)
	TOUCH   = touch $(1)
endif

.PHONY: all bundle run build native test clean

all: build

bundle: $(BUNDLE)

$(BUNDLE): $(NSRCS)
	@$(call MKDIR_P,$(BUILD_DIR))
	@cp $(ENTRY) $@

run: $(NSRCS)
	@$(call PRINT_YELLOW,    [*] run:)
	@$(NLANG) $(ENTRY) $(RUN_ARGS)

build: $(NSRCS)
	@$(call PRINT_YELLOW,    [*] compile:)
	@$(call MKDIR_P,$(BUILD_DIR))
	@$(NLANG) $(ENTRY) -o $(TARGET)
	@$(call PRINT_GREEN,    [*] Done.)

native: build

test: $(BUNDLE)
	@$(call PRINT_YELLOW,    [*] test:)
	@if [ -z "$(TESTS)" ]; then \
		printf '%b\n' '$(YELLOW)        [!] no tests/*.n files yet$(RESET)'; \
	else \
		for test in $(TESTS); do \
			printf '%b\n' "$(CYAN)        [*] $$test$(RESET)"; \
			$(NLANG) "$$test"; \
		done; \
	fi

clean:
	@$(call RM_RF,$(BUILD_DIR))
