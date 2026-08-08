// interpreter.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <ast.h>
#include <types.h>

BOOLEAN InterpreterExecute(AST_NODE *Program, CONST CHAR8 *SourceCode);
