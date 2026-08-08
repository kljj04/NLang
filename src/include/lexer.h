// lexer.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <tokens.h>
#include <types.h>

typedef struct
{
    CONST CHAR8 *source;
    UINT32       SourceLen;
    UINT32       position;
    UINT32       ReadPos;
    CHAR8        ch;
    UINT32       line;
    UINT32       column;
} LEXER;

VOID  LexerInit(LEXER *lexer, CONST CHAR8 *source);
TOKEN LexerNextToken(LEXER *lexer);
VOID  LexerReadChar(LEXER *lexer);
CHAR8 LexerPeekChar(CONST LEXER *lexer);
VOID  LexerSkipWhitespace(LEXER *lexer);
