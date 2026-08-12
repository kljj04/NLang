// interpreter.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <interpreter.h>
#include <lexer.h>
#include <parser.h>

typedef enum
{
    VALUE_VOID = 0,
    VALUE_INT,
    VALUE_FLOAT,
    VALUE_BOOL,
    VALUE_CHAR,
    VALUE_STRING,
    VALUE_FUNCTION,
    VALUE_ARRAY,
    VALUE_POINTER,
    VALUE_TYPE_INFO,
    VALUE_ENUM,
    VALUE_STRUCT
} VALUE_TYPE;

typedef struct VALUE
{
    VALUE_TYPE Type;
    union
    {
        INT64     Int;
        FLOAT64   Float;
        BOOLEAN   Bool;
        CHAR8     Char;
        AST_NODE *Function;
        struct
        {
            CONST CHAR8 *Data;
            UINT32       Len;
        } String;
        struct
        {
            struct VALUE *Items;
            UINT32        Len;
        } Array;
        struct
        {
            struct VALUE *Slot;
            BOOLEAN       IsConst;
            BOOLEAN       IsPointerDecl;
            CONST CHAR8  *TypeName;
            UINT32        TypeNameLen;
        } Pointer;
        struct
        {
            CONST CHAR8 *Name;
            UINT32       NameLen;
            AST_NODE    *Definition;
        } TypeInfo;
        struct
        {
            INT64        Value;
            CONST CHAR8 *TypeName;
            UINT32       TypeNameLen;
            CONST CHAR8 *Name;
            UINT32       NameLen;
        } Enum;
        struct
        {
            CONST CHAR8  *TypeName;
            UINT32        TypeNameLen;
            CONST CHAR8 **FieldNames;
            UINT32       *FieldNameLens;
            CONST CHAR8 **FieldTypeNames;
            UINT32       *FieldTypeNameLens;
            BOOLEAN      *FieldIsPointerDecl;
            struct VALUE *Fields;
            UINT32        FieldCount;
        } Struct;
    } As;
} VALUE;

typedef struct SYMBOL
{
    CONST CHAR8   *Name;
    UINT32         NameLen;
    BOOLEAN        IsConst;
    BOOLEAN        IsPointerDecl;
    CONST CHAR8   *TypeName;
    UINT32         TypeNameLen;
    VALUE          Value;
    struct SYMBOL *Next;
} SYMBOL;

typedef struct ENV
{
    SYMBOL     *Symbols;
    struct ENV *Parent;
} ENV;

typedef struct
{
    VALUE       *Slot;
    BOOLEAN      IsConst;
    BOOLEAN      IsPointerDecl;
    CONST CHAR8 *TypeName;
    UINT32       TypeNameLen;
    TOKEN        Token;
} LVALUE;

typedef enum
{
    SIGNAL_NONE = 0,
    SIGNAL_STOP,
    SIGNAL_RESUME,
    SIGNAL_RETURN,
    SIGNAL_QUIT
} EXEC_SIGNAL;

typedef struct
{
    ENV          Global;
    BOOLEAN      HadError;
    UINT32       LoopDepth;
    UINT32       FunctionDepth;
    EXEC_SIGNAL  Signal;
    VALUE        ReturnValue;
    CONST CHAR8 *SourceCode;
    INT32        Argc;
    CHAR8      **Argv;
    BOOLEAN      HasStdoutOutput;
    CHAR8        LastStdoutChar;
} INTERPRETER;

STATIC VOID InterpreterErrorAt(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Message);
STATIC VOID InterpreterWarningAt(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Message);
STATIC VOID InterpreterPointerDeclarationNote(INTERPRETER *Interpreter, TOKEN Token);
STATIC BOOLEAN ExpectBuiltinArgCount(INTERPRETER *Interpreter, AST_NODE *Node, UINT32 Count, CONST CHAR8 *Name);

STATIC VALUE EvalExpression(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node);
STATIC VOID  ExecuteBlock(INTERPRETER *Interpreter, ENV *Parent, AST_NODE *Block);
STATIC VOID  ExecuteStatement(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node);

#include "interpreter_values.inc"
#include "interpreter_eval.inc"
#include "interpreter_exec.inc"
