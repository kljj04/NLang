// compiler.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <ast.h>
#include <types.h>

typedef enum
{
    COMPILER_TARGET_LINUX_X86_64 = 0,
    COMPILER_TARGET_WINDOWS_X86_64
} COMPILER_TARGET;

BOOLEAN CompilerEmitAssembly(AST_NODE *Program, CONST CHAR8 *SourceCode, CONST CHAR8 *OutputPath, COMPILER_TARGET Target);
BOOLEAN CompilerCompileExecutable(AST_NODE *Program, CONST CHAR8 *SourceCode, CONST CHAR8 *OutputPath, COMPILER_TARGET Target);
