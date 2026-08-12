// interpreter.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <ast.h>
#include <types.h>

BOOLEAN InterpreterExecute(AST_NODE *Program, CONST CHAR8 *SourceCode);
BOOLEAN InterpreterExecuteWithArgs(AST_NODE *Program, CONST CHAR8 *SourceCode, INT32 Argc, CHAR8 **Argv);
