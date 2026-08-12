// parser.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <ast.h>
#include <lexer.h>
#include <types.h>

typedef struct
{
    LEXER  *Lexer;
    TOKEN   CurrentToken;
    TOKEN   PeekToken;
    BOOLEAN HadError;
    BOOLEAN PanicMode;
    struct PARSER_TYPE_NAME *TypeNames;
} PARSER;

VOID      ParserInit(PARSER *Parser, LEXER *Lexer);
AST_NODE *ParserParseProgram(PARSER *Parser);
