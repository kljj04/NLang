// token.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <types.h>

typedef enum
{
    TOKEN_EOF = 0,         // EOF
    TOKEN_UNKNOWN,         // ERR

    TOKEN_TYPE_INTEGER,    // int [ex) 100]
    TOKEN_TYPE_FLOAT,      // float [ex) 1.23]
    TOKEN_TYPE_STRING,     // string [ex) Hello World]
    TOKEN_TYPE_CHAR,       // char [ex)a]
    TOKEN_IDENTIFIER,      // identifier [ex) var]

    TOKEN_KW_SET,          // set
    TOKEN_KW_CONST,        // const
    TOKEN_KW_IF,           // if
    TOKEN_KW_ELSE,         // else
    TOKEN_KW_LOOP,         // loop
    TOKEN_KW_RETURN,       // return
    TOKEN_KW_STOP,         // stop
    TOKEN_KW_RESUME,       // resume
    TOKEN_KW_TRUE,         // TRUE
    TOKEN_KW_FALSE,        // FALSE
    TOKEN_KW_QUIT,         // quit
    TOKEN_KW_TYPE,         // type
    TOKEN_KW_ENUM,         // enum
    TOKEN_KW_STRUCT,       // struct

    TOKEN_OP_PLUS,         // +
    TOKEN_OP_INCREMENT,    // ++
    TOKEN_OP_MINUS,        // -
    TOKEN_OP_DECREMENT,    // --
    TOKEN_OP_STAR,         // *
    TOKEN_OP_SLASH,        // /
    TOKEN_OP_PERCENT,      // %
    TOKEN_OP_ASSIGN,       // =
    TOKEN_OP_EQ,           // ==
    TOKEN_OP_NEQ,          // !=
    TOKEN_OP_LT,           // <
    TOKEN_OP_GT,           // >
    TOKEN_OP_LTE,          // <=
    TOKEN_OP_GTE,          // >=
    TOKEN_OP_AND,          // &&
    TOKEN_OP_OR,           // ||
    TOKEN_OP_NOT,          // !
    TOKEN_OP_BIT_AND,      // &
    TOKEN_OP_BIT_OR,       // |
    TOKEN_OP_BIT_XOR,      // ^
    TOKEN_OP_BIT_NOT,      // ~
    TOKEN_OP_LSHIFT,       // <<
    TOKEN_OP_RSHIFT,       // >>
    TOKEN_OP_NAND,         // ~&
    TOKEN_OP_NOR,          // ~|
    TOKEN_OP_RLSHIFT,      // <<<
    TOKEN_OP_RRSHIFT,      // >>>
    TOKEN_OP_SWAP,         // <=>
    TOKEN_OP_DOT,          // .
    TOKEN_OP_ARROW,        // ->

    TOKEN_DELIM_LPAREN,    // (
    TOKEN_DELIM_RPAREN,    // )
    TOKEN_DELIM_LBRACE,    // {
    TOKEN_DELIM_RBRACE,    // }
    TOKEN_DELIM_LBRACKET,  // [
    TOKEN_DELIM_RBRACKET,  // ]
    TOKEN_DELIM_COMMA,     // ,
    TOKEN_DELIM_COLON,     // :
    TOKEN_DELIM_SEMICOLON, // ;

    TOKEN_INTERP_START,    // <
    TOKEN_INTERP_END,      // >
    TOKEN_STRING_PART      // STRING
} TOKEN_TYPES;

typedef enum
{
    PREC_NONE = 0,
    PREC_ASSIGNMENT,   // =
    PREC_SWAP,         // <=>
    PREC_LOGICAL_OR,   // ||
    PREC_LOGICAL_AND,  // &&
    PREC_EQUALITY,     // ==, !=
    PREC_RELATIONAL,   // <, >, <=, >=
    PREC_BIT_OR,       // |
    PREC_BIT_XOR,      // ^
    PREC_BIT_AND,      // &
    PREC_BIT_NAND_NOR, // ~&, ~|
    PREC_SHIFT,        // <<, >>, <<<, >>>
    PREC_TERM,         // +, -
    PREC_FACTOR,       // *, /, %
    PREC_UNARY,        // !, ~, +, -
    PREC_CALL          // (), []
} PRECEDENCE;

typedef struct
{
    UINT32 line;
    UINT32 column;
} LOCATION;

typedef struct
{
    TOKEN_TYPES  type;
    CONST CHAR8 *value;
    UINT32       ValueLen;
    LOCATION     location;
} TOKEN;
