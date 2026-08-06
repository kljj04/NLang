// token.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

typedef enum
{
    TOKEN_EOF,
    TOKEN_INT,
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_STAR,
    TOKEN_SLASH
} TOKEN_TYPE;

typedef struct
{
    TOKEN_TYPE type;
    char      *value;
} TOKEN;