// ast.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <tokens.h>
#include <types.h>

typedef enum
{
    AST_NODE_PROGRAM = 0,
    AST_NODE_BLOCK,

    AST_NODE_INTEGER,
    AST_NODE_FLOAT,
    AST_NODE_STRING,
    AST_NODE_CHAR,
    AST_NODE_BOOLEAN,
    AST_NODE_IDENTIFIER,

    AST_NODE_FUNCTION,
    AST_NODE_PARAM,
    AST_NODE_SET,
    AST_NODE_CONST,
    AST_NODE_ASSIGN,
    AST_NODE_IF,
    AST_NODE_LOOP,
    AST_NODE_RETURN,
    AST_NODE_STOP,
    AST_NODE_RESUME,
    AST_NODE_QUIT,
    AST_NODE_TYPE_DECL,
    AST_NODE_ENUM,
    AST_NODE_ENUM_MEMBER,
    AST_NODE_STRUCT,
    AST_NODE_FIELD,
    AST_NODE_EXPR_STMT,

    AST_NODE_BINARY,
    AST_NODE_UNARY,
    AST_NODE_POSTFIX,
    AST_NODE_CALL,
    AST_NODE_INDEX,
    AST_NODE_MEMBER,
    AST_NODE_ARRAY
} AST_NODE_TYPE;

#define AST_NODE_FLAG_POINTER_DECL     0x00000001u
#define AST_NODE_FLAG_TYPE_REGISTERED  0x00000002u
#define AST_NODE_FLAG_ARRAY_PARAM      0x00000004u

typedef struct AST_NODE
{
    AST_NODE_TYPE Type;
    TOKEN         Token;
    UINT32        Flags;

    struct AST_NODE *Left;
    struct AST_NODE *Right;

    struct AST_NODE **Children;
    UINT32            ChildCount;
    UINT32            ChildCapacity;
} AST_NODE;

AST_NODE *AstCreateNode(AST_NODE_TYPE Type, TOKEN Token);
BOOLEAN   AstAddChild(AST_NODE *Parent, AST_NODE *Child);
VOID      AstPrint(CONST AST_NODE *Node, UINT32 Indent);
VOID      AstFree(AST_NODE *Node);
