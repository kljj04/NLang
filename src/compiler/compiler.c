// compiler.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <compiler.h>
#include <lexer.h>
#include <parser.h>

typedef struct STRING_BUILDER
{
    CHAR8 *Data;
    UINT32 Len;
    UINT32 Capacity;
} STRING_BUILDER;

typedef enum COMPILER_VALUE_KIND
{
    COMPILER_VALUE_INT = 0,
    COMPILER_VALUE_BOOL,
    COMPILER_VALUE_CHAR,
    COMPILER_VALUE_STRING,
    COMPILER_VALUE_ENUM,
    COMPILER_VALUE_ARRAY,
    COMPILER_VALUE_POINTER,
    COMPILER_VALUE_STRUCT
} COMPILER_VALUE_KIND;

typedef struct COMPILER_SYMBOL
{
    CONST CHAR8            *Name;
    UINT32                  NameLen;
    INT32                   Offset;
    COMPILER_VALUE_KIND     Kind;
    BOOLEAN                 IsImmediate;
    BOOLEAN                 IsGlobal;
    BOOLEAN                 IsConst;
    INT64                   Immediate;
    CONST CHAR8            *TypeName;
    UINT32                  TypeNameLen;
    struct COMPILER_SYMBOL *Next;
} COMPILER_SYMBOL;

typedef struct COMPILER
{
    STRING_BUILDER   Rodata;
    STRING_BUILDER   Text;
    COMPILER_SYMBOL *Symbols;
    AST_NODE        *Program;
    CONST CHAR8     *SourceCode;
    COMPILER_TARGET  Target;
    UINT32           LocalBytes;
    UINT32           LabelCounter;
    UINT32           StringCounter;
    UINT32           ReturnLabel;
    UINT32           LoopDepth;
    UINT32           LoopBreakLabels[64];
    UINT32           LoopContinueLabels[64];
    BOOLEAN          HadError;
} COMPILER;

STATIC BOOLEAN SbReserve(STRING_BUILDER *Sb, UINT32 Extra)
{
    CHAR8 *Data;
    UINT32 NewCapacity;

    if (Sb->Len + Extra + 1 <= Sb->Capacity)
    {
        return TRUE;
    }

    NewCapacity = Sb->Capacity == 0 ? 4096 : Sb->Capacity;
    while (NewCapacity < Sb->Len + Extra + 1)
    {
        NewCapacity *= 2;
    }

    Data = (CHAR8 *)realloc(Sb->Data, NewCapacity);
    if (Data == NULL)
    {
        return FALSE;
    }

    Sb->Data     = Data;
    Sb->Capacity = NewCapacity;
    return TRUE;
}

STATIC BOOLEAN SbAppendRaw(STRING_BUILDER *Sb, CONST CHAR8 *Text, UINT32 Len)
{
    if (!SbReserve(Sb, Len))
    {
        return FALSE;
    }

    memcpy(Sb->Data + Sb->Len, Text, Len);
    Sb->Len += Len;
    Sb->Data[Sb->Len] = 0;
    return TRUE;
}

STATIC BOOLEAN SbAppend(STRING_BUILDER *Sb, CONST CHAR8 *Text) { return SbAppendRaw(Sb, Text, (UINT32)strlen(Text)); }

STATIC BOOLEAN SbAppendFormat(STRING_BUILDER *Sb, CONST CHAR8 *Format, ...)
{
    va_list Args;
    va_list Copy;
    INT32   Needed;
    UINT32  OldLen;

    va_start(Args, Format);
    va_copy(Copy, Args);
    Needed = vsnprintf(NULL, 0, Format, Copy);
    va_end(Copy);
    if (Needed < 0)
    {
        va_end(Args);
        return FALSE;
    }

    if (!SbReserve(Sb, (UINT32)Needed))
    {
        va_end(Args);
        return FALSE;
    }

    OldLen = Sb->Len;
    vsnprintf(Sb->Data + OldLen, (size_t)Needed + 1, Format, Args);
    va_end(Args);
    Sb->Len = OldLen + (UINT32)Needed;
    return TRUE;
}

STATIC VOID CompilerDiagnosticPrintSourceLine(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Color)
{
    CONST CHAR8 *Source;
    CONST CHAR8 *LineStart;
    CONST CHAR8 *LineEnd;
    UINT32       CurrentLine;
    UINT32       CaretLen;
    UINT32       Index;

    Source = Compiler == NULL ? NULL : Compiler->SourceCode;
    if (Source == NULL || Token.location.line == 0 || Token.location.column == 0)
    {
        return;
    }

    LineStart   = Source;
    CurrentLine = 1;
    while (*LineStart != 0 && CurrentLine < Token.location.line)
    {
        if (*LineStart == '\n')
        {
            CurrentLine++;
        }
        LineStart++;
    }

    if (CurrentLine != Token.location.line)
    {
        return;
    }

    LineEnd = LineStart;
    while (*LineEnd != 0 && *LineEnd != '\n' && *LineEnd != '\r')
    {
        LineEnd++;
    }

    fprintf(stderr, " %4u | %.*s\n", Token.location.line, (INT32)(LineEnd - LineStart), LineStart);
    fprintf(stderr, "      | ");

    for (Index = 1; Index < Token.location.column; Index++)
    {
        fputc(' ', stderr);
    }

    CaretLen = Token.ValueLen == 0 ? 1 : Token.ValueLen;
    fprintf(stderr, "%s^", Color);
    for (Index = 1; Index < CaretLen; Index++)
    {
        fputc('~', stderr);
    }
    fprintf(stderr, "\033[0m\n");
}

STATIC VOID CompilerError(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Message)
{
    if (!Compiler->HadError)
    {
        fprintf(stderr, "nlang: \033[31merror\033[0m at line %u, col %u: %s\n", Token.location.line, Token.location.column, Message);
        CompilerDiagnosticPrintSourceLine(Compiler, Token, "\033[31m");
    }
    Compiler->HadError = TRUE;
}

STATIC BOOLEAN TokenEquals(TOKEN Token, CONST CHAR8 *Text)
{
    UINT32 Len;

    Len = (UINT32)strlen(Text);
    return Token.ValueLen == Len && Token.value != NULL && strncmp(Token.value, Text, Len) == 0;
}

STATIC COMPILER_SYMBOL *FindSymbol(COMPILER *Compiler, TOKEN Name)
{
    COMPILER_SYMBOL *Symbol;

    Symbol = Compiler->Symbols;
    while (Symbol != NULL)
    {
        if (Symbol->NameLen == Name.ValueLen && Name.value != NULL && strncmp(Symbol->Name, Name.value, Name.ValueLen) == 0)
        {
            return Symbol;
        }
        Symbol = Symbol->Next;
    }

    return NULL;
}

STATIC BOOLEAN AddSymbolTyped(COMPILER *Compiler, TOKEN Name, COMPILER_VALUE_KIND Kind, BOOLEAN IsConst, CONST CHAR8 *TypeName, UINT32 TypeNameLen)
{
    COMPILER_SYMBOL *Symbol;

    Symbol = (COMPILER_SYMBOL *)calloc(1, sizeof(COMPILER_SYMBOL));
    if (Symbol == NULL)
    {
        CompilerError(Compiler, Name, "out of memory");
        return FALSE;
    }

    Compiler->LocalBytes += 8;
    Symbol->Name      = Name.value;
    Symbol->NameLen   = Name.ValueLen;
    Symbol->Offset    = (INT32)Compiler->LocalBytes;
    Symbol->Kind      = Kind;
    Symbol->IsConst   = IsConst;
    Symbol->TypeName  = TypeName;
    Symbol->TypeNameLen = TypeNameLen;
    Symbol->Next      = Compiler->Symbols;
    Compiler->Symbols = Symbol;
    return TRUE;
}

STATIC BOOLEAN AddGlobalSymbolTyped(COMPILER *Compiler, TOKEN Name, COMPILER_VALUE_KIND Kind, BOOLEAN IsConst, CONST CHAR8 *TypeName, UINT32 TypeNameLen)
{
    COMPILER_SYMBOL *Symbol;

    if (FindSymbol(Compiler, Name) != NULL)
    {
        CompilerError(Compiler, Name, "duplicate global variable");
        return FALSE;
    }

    Symbol = (COMPILER_SYMBOL *)calloc(1, sizeof(COMPILER_SYMBOL));
    if (Symbol == NULL)
    {
        CompilerError(Compiler, Name, "out of memory");
        return FALSE;
    }

    Symbol->Name        = Name.value;
    Symbol->NameLen     = Name.ValueLen;
    Symbol->Kind        = Kind;
    Symbol->IsGlobal    = TRUE;
    Symbol->IsConst     = IsConst;
    Symbol->TypeName    = TypeName;
    Symbol->TypeNameLen = TypeNameLen;
    Symbol->Next        = Compiler->Symbols;
    Compiler->Symbols   = Symbol;

    return SbAppendFormat(&Compiler->Rodata, ".section .data\n.LG_%.*s:\n    .quad 0\n", (INT32)Name.ValueLen, Name.value);
}

STATIC BOOLEAN AddImmediateSymbol(COMPILER *Compiler, TOKEN Name, INT64 Value, TOKEN TypeName)
{
    COMPILER_SYMBOL *Symbol;

    if (FindSymbol(Compiler, Name) != NULL)
    {
        CompilerError(Compiler, Name, "duplicate symbol");
        return FALSE;
    }

    Symbol = (COMPILER_SYMBOL *)calloc(1, sizeof(COMPILER_SYMBOL));
    if (Symbol == NULL)
    {
        CompilerError(Compiler, Name, "out of memory");
        return FALSE;
    }

    Symbol->Name        = Name.value;
    Symbol->NameLen     = Name.ValueLen;
    Symbol->Kind        = TypeName.value != NULL ? COMPILER_VALUE_ENUM : COMPILER_VALUE_INT;
    Symbol->IsImmediate = TRUE;
    Symbol->IsConst     = TRUE;
    Symbol->Immediate   = Value;
    Symbol->TypeName    = TypeName.value;
    Symbol->TypeNameLen = TypeName.ValueLen;
    Symbol->Next        = Compiler->Symbols;
    Compiler->Symbols   = Symbol;
    return TRUE;
}

STATIC BOOLEAN TypeNodeIsString(AST_NODE *TypeNode) { return TypeNode != NULL && TypeNode->Type == AST_NODE_IDENTIFIER && TokenEquals(TypeNode->Token, "string"); }

STATIC BOOLEAN TypeNodeIsBool(AST_NODE *TypeNode) { return TypeNode != NULL && TypeNode->Type == AST_NODE_IDENTIFIER && (TokenEquals(TypeNode->Token, "bool") || TokenEquals(TypeNode->Token, "boolean")); }

STATIC BOOLEAN TypeNodeIsChar(AST_NODE *TypeNode) { return TypeNode != NULL && TypeNode->Type == AST_NODE_IDENTIFIER && TokenEquals(TypeNode->Token, "char"); }

STATIC AST_NODE *FindTypeDecl(COMPILER *Compiler, TOKEN Name)
{
    UINT32 Index;

    if (Compiler == NULL || Compiler->Program == NULL)
    {
        return NULL;
    }

    for (Index = 0; Index < Compiler->Program->ChildCount; Index++)
    {
        AST_NODE *Node = Compiler->Program->Children[Index];
        if (Node != NULL && Node->Type == AST_NODE_TYPE_DECL && Node->Token.ValueLen == Name.ValueLen && Node->Token.value != NULL && Name.value != NULL && strncmp(Node->Token.value, Name.value, Name.ValueLen) == 0)
        {
            return Node;
        }
    }

    return NULL;
}

STATIC AST_NODE *FindFunction(COMPILER *Compiler, TOKEN Name)
{
    UINT32 Index;

    if (Compiler == NULL || Compiler->Program == NULL)
    {
        return NULL;
    }

    for (Index = 0; Index < Compiler->Program->ChildCount; Index++)
    {
        AST_NODE *Node = Compiler->Program->Children[Index];
        if (Node != NULL && Node->Type == AST_NODE_FUNCTION && Node->Token.ValueLen == Name.ValueLen && Node->Token.value != NULL && Name.value != NULL && strncmp(Node->Token.value, Name.value, Name.ValueLen) == 0)
        {
            return Node;
        }
    }

    return NULL;
}

STATIC COMPILER_VALUE_KIND TypeNodeKind(COMPILER *Compiler, AST_NODE *TypeNode)
{
    AST_NODE *TypeDecl;

    if (TypeNodeIsString(TypeNode))
    {
        return COMPILER_VALUE_STRING;
    }
    if (TypeNodeIsBool(TypeNode))
    {
        return COMPILER_VALUE_BOOL;
    }
    if (TypeNodeIsChar(TypeNode))
    {
        return COMPILER_VALUE_CHAR;
    }
    if (TypeNode != NULL && TypeNode->Type == AST_NODE_IDENTIFIER)
    {
        TypeDecl = FindTypeDecl(Compiler, TypeNode->Token);
        if (TypeDecl != NULL && TypeDecl->Left != NULL && TypeDecl->Left->Type == AST_NODE_STRUCT)
        {
            return COMPILER_VALUE_STRUCT;
        }
    }

    return COMPILER_VALUE_INT;
}

STATIC COMPILER_VALUE_KIND InferDeclarationKind(COMPILER *Compiler, AST_NODE *Node, AST_NODE *Decl)
{
    if (Decl != NULL && ((Decl->Flags & AST_NODE_FLAG_POINTER_DECL) != 0))
    {
        return COMPILER_VALUE_POINTER;
    }
    if (Decl != NULL && (Decl->Left != NULL && Decl->Left->Type == AST_NODE_ARRAY))
    {
        return COMPILER_VALUE_ARRAY;
    }
    if (Node != NULL && Node->Left != NULL && TypeNodeKind(Compiler, Node->Left) == COMPILER_VALUE_STRUCT)
    {
        return COMPILER_VALUE_STRUCT;
    }
    if ((Node != NULL && TypeNodeIsString(Node->Left)) || (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_STRING))
    {
        return COMPILER_VALUE_STRING;
    }
    if ((Node != NULL && TypeNodeIsBool(Node->Left)) || (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_BOOLEAN))
    {
        return COMPILER_VALUE_BOOL;
    }
    if ((Node != NULL && TypeNodeIsChar(Node->Left)) || (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_CHAR))
    {
        return COMPILER_VALUE_CHAR;
    }
    if (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_ARRAY)
    {
        return COMPILER_VALUE_ARRAY;
    }
    if (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_IDENTIFIER)
    {
        COMPILER_SYMBOL *InitSymbol = FindSymbol(Compiler, Decl->Right->Token);
        if (InitSymbol != NULL && InitSymbol->Kind == COMPILER_VALUE_ENUM)
        {
            return COMPILER_VALUE_ENUM;
        }
    }
    if (Decl != NULL && Decl->Right != NULL && Decl->Right->Type == AST_NODE_CALL && Decl->Right->Left != NULL && Decl->Right->Left->Type == AST_NODE_IDENTIFIER)
    {
        if (TokenEquals(Decl->Right->Left->Token, "readfile") || TokenEquals(Decl->Right->Left->Token, "substr") || TokenEquals(Decl->Right->Left->Token, "arg"))
        {
            return COMPILER_VALUE_STRING;
        }
        if (TokenEquals(Decl->Right->Left->Token, "exists") || TokenEquals(Decl->Right->Left->Token, "writefile") || TokenEquals(Decl->Right->Left->Token, "appendfile"))
        {
            return COMPILER_VALUE_BOOL;
        }
        if (TokenEquals(Decl->Right->Left->Token, "charat"))
        {
            return COMPILER_VALUE_CHAR;
        }
    }

    return COMPILER_VALUE_INT;
}

STATIC VOID CollectLocals(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 Index;

    if (Node == NULL || Compiler->HadError)
    {
        return;
    }

    if (Node->Type == AST_NODE_FUNCTION || Node->Type == AST_NODE_TYPE_DECL || Node->Type == AST_NODE_ENUM || Node->Type == AST_NODE_ENUM_MEMBER || Node->Type == AST_NODE_STRUCT || Node->Type == AST_NODE_FIELD || Node->Type == AST_NODE_PARAM)
    {
        return;
    }

    if (Node->Type == AST_NODE_SET || Node->Type == AST_NODE_CONST)
    {
        for (Index = 0; Index < Node->ChildCount && !Compiler->HadError; Index++)
        {
            COMPILER_SYMBOL    *InitSymbol;
            COMPILER_VALUE_KIND Kind;
            CONST CHAR8        *TypeName;
            UINT32              TypeNameLen;

            Kind = InferDeclarationKind(Compiler, Node, Node->Children[Index]);
            TypeName = Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER ? Node->Left->Token.value : NULL;
            TypeNameLen = Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER ? Node->Left->Token.ValueLen : 0;
            InitSymbol = Node->Children[Index]->Right != NULL && Node->Children[Index]->Right->Type == AST_NODE_IDENTIFIER ? FindSymbol(Compiler, Node->Children[Index]->Right->Token) : NULL;
            if (Kind == COMPILER_VALUE_ENUM && InitSymbol != NULL)
            {
                TypeName    = InitSymbol->TypeName;
                TypeNameLen = InitSymbol->TypeNameLen;
            }
            AddSymbolTyped(
                Compiler,
                Node->Children[Index]->Token,
                Kind,
                Node->Type == AST_NODE_CONST,
                TypeName,
                TypeNameLen
            );
        }
    }

    CollectLocals(Compiler, Node->Left);
    for (Index = 0; Index < Node->ChildCount && !Compiler->HadError; Index++)
    {
        CollectLocals(Compiler, Node->Children[Index]);
    }
    CollectLocals(Compiler, Node->Right);
}

STATIC VOID CollectGlobals(COMPILER *Compiler, AST_NODE *Program)
{
    UINT32 Index;

    if (Program == NULL)
    {
        return;
    }

    for (Index = 0; Index < Program->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE *Node;
        UINT32    DeclIndex;

        Node = Program->Children[Index];
        if (Node == NULL || (Node->Type != AST_NODE_SET && Node->Type != AST_NODE_CONST))
        {
            continue;
        }

        for (DeclIndex = 0; DeclIndex < Node->ChildCount && !Compiler->HadError; DeclIndex++)
        {
            COMPILER_SYMBOL    *InitSymbol;
            COMPILER_VALUE_KIND Kind;
            CONST CHAR8        *TypeName;
            UINT32              TypeNameLen;
            AST_NODE           *Decl;

            Decl        = Node->Children[DeclIndex];
            Kind        = InferDeclarationKind(Compiler, Node, Decl);
            TypeName    = Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER ? Node->Left->Token.value : NULL;
            TypeNameLen = Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER ? Node->Left->Token.ValueLen : 0;
            InitSymbol  = Decl->Right != NULL && Decl->Right->Type == AST_NODE_IDENTIFIER ? FindSymbol(Compiler, Decl->Right->Token) : NULL;
            if (Kind == COMPILER_VALUE_ENUM && InitSymbol != NULL)
            {
                TypeName    = InitSymbol->TypeName;
                TypeNameLen = InitSymbol->TypeNameLen;
            }

            AddGlobalSymbolTyped(Compiler, Decl->Token, Kind, Node->Type == AST_NODE_CONST, TypeName, TypeNameLen);
        }
    }
}

STATIC VOID CollectMainLocals(COMPILER *Compiler, AST_NODE *Program)
{
    UINT32 Index;

    if (Program == NULL)
    {
        return;
    }

    for (Index = 0; Index < Program->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE *Node;

        Node = Program->Children[Index];
        if (Node == NULL || Node->Type == AST_NODE_FUNCTION || Node->Type == AST_NODE_SET || Node->Type == AST_NODE_CONST || Node->Type == AST_NODE_TYPE_DECL)
        {
            continue;
        }

        CollectLocals(Compiler, Node);
    }
}

STATIC INT64 ParseIntegerToken(TOKEN Token)
{
    CHAR8  Buffer[128];
    UINT32 Len;

    Len = Token.ValueLen < sizeof(Buffer) - 1 ? Token.ValueLen : sizeof(Buffer) - 1;
    memcpy(Buffer, Token.value, Len);
    Buffer[Len] = 0;
    return strtoll(Buffer, NULL, 10);
}

STATIC BOOLEAN EvalConstInteger(AST_NODE *Node, INT64 *OutValue)
{
    if (Node == NULL || OutValue == NULL)
    {
        return FALSE;
    }

    if (Node->Type == AST_NODE_INTEGER)
    {
        *OutValue = ParseIntegerToken(Node->Token);
        return TRUE;
    }

    if (Node->Type == AST_NODE_UNARY && Node->Left != NULL && Node->Left->Type == AST_NODE_INTEGER)
    {
        if (Node->Token.type == TOKEN_OP_MINUS)
        {
            *OutValue = -ParseIntegerToken(Node->Left->Token);
            return TRUE;
        }
        if (Node->Token.type == TOKEN_OP_PLUS)
        {
            *OutValue = ParseIntegerToken(Node->Left->Token);
            return TRUE;
        }
    }

    return FALSE;
}

STATIC VOID CollectEnumConstants(COMPILER *Compiler, AST_NODE *Program)
{
    UINT32 Index;

    if (Program == NULL)
    {
        return;
    }

    for (Index = 0; Index < Program->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE *Node;
        INT64     NextValue;
        UINT32    MemberIndex;

        Node = Program->Children[Index];
        if (Node == NULL || Node->Type != AST_NODE_TYPE_DECL || Node->Left == NULL || Node->Left->Type != AST_NODE_ENUM)
        {
            continue;
        }

        NextValue = 0;
        for (MemberIndex = 0; MemberIndex < Node->Left->ChildCount && !Compiler->HadError; MemberIndex++)
        {
            AST_NODE *Member;
            INT64     Value;

            Member = Node->Left->Children[MemberIndex];
            Value  = NextValue;
            if (Member->Right != NULL && !EvalConstInteger(Member->Right, &Value))
            {
                CompilerError(Compiler, Member->Right->Token, "native enum value must be an integer constant");
                break;
            }
            AddImmediateSymbol(Compiler, Member->Token, Value, Node->Token);
            NextValue = Value + 1;
        }
    }
}

STATIC CHAR8 DecodeEscape(CHAR8 Ch)
{
    switch (Ch)
    {
    case 'n':
        return '\n';
    case 't':
        return '\t';
    case 'b':
        return '\b';
    case 'a':
        return '\a';
    case 'v':
        return '\v';
    case 'r':
        return '\r';
    case '\\':
        return '\\';
    case '"':
        return '"';
    case '\'':
        return '\'';
    default:
        return Ch;
    }
}

STATIC BOOLEAN EmitStringBytes(COMPILER *Compiler, CONST CHAR8 *Label, TOKEN Token)
{
    UINT32 Index;

    if (!SbAppendFormat(&Compiler->Rodata, "%s:\n    .byte ", Label))
    {
        CompilerError(Compiler, Token, "out of memory");
        return FALSE;
    }

    for (Index = 0; Index < Token.ValueLen; Index++)
    {
        UINT8 Byte;

        if (Token.value[Index] == '\\' && Index + 1 < Token.ValueLen)
        {
            Index++;
            Byte = (UINT8)DecodeEscape(Token.value[Index]);
        }
        else
        {
            Byte = (UINT8)Token.value[Index];
        }

        if (!SbAppendFormat(&Compiler->Rodata, "%u, ", (UINT32)Byte))
        {
            CompilerError(Compiler, Token, "out of memory");
            return FALSE;
        }
    }

    return SbAppend(&Compiler->Rodata, "0\n");
}

STATIC UINT32 NewLabel(COMPILER *Compiler) { return Compiler->LabelCounter++; }

STATIC BOOLEAN CompileExpression(COMPILER *Compiler, AST_NODE *Node);
STATIC BOOLEAN CompileStatement(COMPILER *Compiler, AST_NODE *Node);
STATIC BOOLEAN CompileLValueAddress(COMPILER *Compiler, AST_NODE *Node);
STATIC AST_NODE *FindTypeDeclByName(COMPILER *Compiler, CONST CHAR8 *Name, UINT32 NameLen);
STATIC INT32     StructFieldIndex(AST_NODE *TypeDecl, TOKEN FieldToken);
STATIC BOOLEAN   EmitPrintStruct(COMPILER *Compiler, AST_NODE *Arg);
STATIC BOOLEAN   EmitPrintEnum(COMPILER *Compiler, AST_NODE *Arg);

STATIC UINT32 FindInterpolationEnd(CONST CHAR8 *Text, UINT32 Len, UINT32 Start)
{
    UINT32 Index;
    UINT32 ParenDepth;
    UINT32 BracketDepth;
    UINT32 BraceDepth;

    ParenDepth   = 0;
    BracketDepth = 0;
    BraceDepth   = 0;

    for (Index = Start; Index < Len; Index++)
    {
        switch (Text[Index])
        {
        case '(':
            ParenDepth++;
            break;
        case ')':
            if (ParenDepth > 0)
            {
                ParenDepth--;
            }
            break;
        case '[':
            BracketDepth++;
            break;
        case ']':
            if (BracketDepth > 0)
            {
                BracketDepth--;
            }
            break;
        case '{':
            BraceDepth++;
            break;
        case '}':
            if (BraceDepth > 0)
            {
                BraceDepth--;
            }
            break;
        case '>':
            if (ParenDepth == 0 && BracketDepth == 0 && BraceDepth == 0)
            {
                return Index;
            }
            break;
        default:
            break;
        }
    }

    return Len;
}

STATIC AST_NODE *ParseInterpolationExpression(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Text, UINT32 Len, CHAR8 **OutSource)
{
    CHAR8    *Source;
    LEXER     Lexer;
    PARSER    Parser;
    AST_NODE *Program;
    AST_NODE *Stmt;
    AST_NODE *Call;
    AST_NODE *Expression;

    Source = (CHAR8 *)malloc((size_t)Len + 9);
    if (Source == NULL)
    {
        CompilerError(Compiler, Token, "out of memory");
        return NULL;
    }

    memcpy(Source, "print(", 6);
    memcpy(Source + 6, Text, Len);
    memcpy(Source + 6 + Len, ");", 3);

    LexerInit(&Lexer, Source);
    ParserInit(&Parser, &Lexer);
    Program = ParserParseProgram(&Parser);
    if (Program == NULL || Program->ChildCount != 1 || Program->Children[0]->Type != AST_NODE_EXPR_STMT)
    {
        free(Source);
        AstFree(Program);
        CompilerError(Compiler, Token, "invalid interpolation expression");
        return NULL;
    }

    Stmt = Program->Children[0];
    Call = Stmt->Left;
    if (Call == NULL || Call->Type != AST_NODE_CALL || Call->ChildCount != 1)
    {
        free(Source);
        AstFree(Program);
        CompilerError(Compiler, Token, "invalid interpolation expression");
        return NULL;
    }

    Expression        = Call->Children[0];
    Call->Children[0] = NULL;
    AstFree(Program);
    *OutSource = Source;
    return Expression;
}

STATIC COMPILER_VALUE_KIND ExpressionKind(COMPILER *Compiler, AST_NODE *Node)
{
    COMPILER_SYMBOL *Symbol;

    if (Node == NULL)
    {
        return COMPILER_VALUE_INT;
    }

    if (Node->Type == AST_NODE_STRING)
    {
        return COMPILER_VALUE_STRING;
    }
    if (Node->Type == AST_NODE_BOOLEAN)
    {
        return COMPILER_VALUE_BOOL;
    }
    if (Node->Type == AST_NODE_CHAR)
    {
        return COMPILER_VALUE_CHAR;
    }
    if (Node->Type == AST_NODE_ARRAY)
    {
        return COMPILER_VALUE_ARRAY;
    }
    if (Node->Type == AST_NODE_INDEX)
    {
        return COMPILER_VALUE_INT;
    }
    if (Node->Type == AST_NODE_MEMBER)
    {
        if (Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER && Node->Right != NULL)
        {
            COMPILER_SYMBOL *BaseSymbol;
            AST_NODE        *TypeDecl;
            INT32            FieldIndex;

            BaseSymbol = FindSymbol(Compiler, Node->Left->Token);
            TypeDecl   = BaseSymbol == NULL ? NULL : FindTypeDeclByName(Compiler, BaseSymbol->TypeName, BaseSymbol->TypeNameLen);
            FieldIndex = StructFieldIndex(TypeDecl, Node->Right->Token);
            if (FieldIndex >= 0)
            {
                AST_NODE *Field = TypeDecl->Left->Children[FieldIndex];
                return TypeNodeKind(Compiler, Field->Left);
            }
        }
        return COMPILER_VALUE_INT;
    }
    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_BIT_AND)
    {
        return COMPILER_VALUE_POINTER;
    }
    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_STAR)
    {
        return COMPILER_VALUE_INT;
    }
    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_NOT)
    {
        return COMPILER_VALUE_BOOL;
    }
    if (Node->Type == AST_NODE_BINARY)
    {
        switch (Node->Token.type)
        {
        case TOKEN_OP_EQ:
        case TOKEN_OP_NEQ:
        case TOKEN_OP_LT:
        case TOKEN_OP_GT:
        case TOKEN_OP_LTE:
        case TOKEN_OP_GTE:
        case TOKEN_OP_AND:
        case TOKEN_OP_OR:
            return COMPILER_VALUE_BOOL;
        default:
            break;
        }
    }

    if (Node->Type == AST_NODE_IDENTIFIER)
    {
        Symbol = FindSymbol(Compiler, Node->Token);
        return Symbol == NULL ? COMPILER_VALUE_INT : Symbol->Kind;
    }

    if (Node->Type == AST_NODE_ASSIGN && Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER)
    {
        Symbol = FindSymbol(Compiler, Node->Left->Token);
        return Symbol == NULL ? COMPILER_VALUE_INT : Symbol->Kind;
    }
    if (Node->Type == AST_NODE_CALL && Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER)
    {
        if (TokenEquals(Node->Left->Token, "readfile") || TokenEquals(Node->Left->Token, "substr") || TokenEquals(Node->Left->Token, "arg"))
        {
            return COMPILER_VALUE_STRING;
        }
        if (TokenEquals(Node->Left->Token, "exists") || TokenEquals(Node->Left->Token, "writefile") || TokenEquals(Node->Left->Token, "appendfile"))
        {
            return COMPILER_VALUE_BOOL;
        }
        if (TokenEquals(Node->Left->Token, "charat"))
        {
            return COMPILER_VALUE_CHAR;
        }
        if (FindFunction(Compiler, Node->Left->Token) != NULL)
        {
            return COMPILER_VALUE_INT;
        }
    }

    return COMPILER_VALUE_INT;
}

STATIC CONST CHAR8 *CompilerArgRegister(COMPILER *Compiler, UINT32 Index)
{
    if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        switch (Index)
        {
        case 0:
            return "rcx";
        case 1:
            return "rdx";
        case 2:
            return "r8";
        case 3:
            return "r9";
        default:
            return NULL;
        }
    }

    switch (Index)
    {
    case 0:
        return "rdi";
    case 1:
        return "rsi";
    case 2:
        return "rdx";
    case 3:
        return "rcx";
    case 4:
        return "r8";
    case 5:
        return "r9";
    default:
        return NULL;
    }
}

STATIC BOOLEAN CompileCallArgs(COMPILER *Compiler, AST_NODE *Node, CONST CHAR8 *Callee)
{
    UINT32 Index;

    if (Node->ChildCount > 6)
    {
        CompilerError(Compiler, Node->Token, "too many native call arguments");
        return FALSE;
    }

    for (Index = 0; Index < Node->ChildCount; Index++)
    {
        if (!CompileExpression(Compiler, Node->Children[Index]) || !SbAppend(&Compiler->Text, "    push rax\n"))
        {
            return FALSE;
        }
    }

    for (Index = Node->ChildCount; Index > 0; Index--)
    {
        CONST CHAR8 *Register;

        Register = CompilerArgRegister(Compiler, Index - 1);
        if (Register == NULL || !SbAppendFormat(&Compiler->Text, "    pop %s\n", Register))
        {
            CompilerError(Compiler, Node->Token, "out of memory");
            return FALSE;
        }
    }

    return SbAppendFormat(&Compiler->Text, "    call %s\n", Callee);
}

STATIC BOOLEAN CompileNativeBuiltinCall(COMPILER *Compiler, AST_NODE *Node)
{
    if (Node->Left == NULL || Node->Left->Type != AST_NODE_IDENTIFIER)
    {
        return FALSE;
    }

    if (TokenEquals(Node->Left->Token, "len"))
    {
        if (Node->ChildCount != 1)
        {
            CompilerError(Compiler, Node->Token, "len expects one argument");
            return FALSE;
        }
        if (ExpressionKind(Compiler, Node->Children[0]) == COMPILER_VALUE_ARRAY)
        {
            return CompileExpression(Compiler, Node->Children[0]) && SbAppend(&Compiler->Text, "    mov rax, qword ptr [rax]\n");
        }
        return CompileCallArgs(Compiler, Node, "strlen");
    }

    if (TokenEquals(Node->Left->Token, "argc"))
    {
        if (Node->ChildCount != 0)
        {
            CompilerError(Compiler, Node->Token, "argc expects no arguments");
            return FALSE;
        }
        return SbAppend(&Compiler->Text, "    call nrt_argc\n");
    }

    if (TokenEquals(Node->Left->Token, "arg"))
    {
        if (Node->ChildCount != 1)
        {
            CompilerError(Compiler, Node->Token, "arg expects one argument");
            return FALSE;
        }
        return CompileCallArgs(Compiler, Node, "nrt_arg");
    }

    if (TokenEquals(Node->Left->Token, "readfile"))
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            CompilerError(Compiler, Node->Token, "readfile is not supported by Windows native compiler yet");
            return FALSE;
        }
        if (Node->ChildCount != 1)
        {
            CompilerError(Compiler, Node->Token, "readfile expects one argument");
            return FALSE;
        }
        return CompileCallArgs(Compiler, Node, "nrt_readfile");
    }

    if (TokenEquals(Node->Left->Token, "read"))
    {
        COMPILER_VALUE_KIND Kind;

        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            CompilerError(Compiler, Node->Token, "read is not supported by Windows native compiler yet");
            return FALSE;
        }
        if (Node->ChildCount != 1)
        {
            CompilerError(Compiler, Node->Token, "read expects one argument");
            return FALSE;
        }

        Kind = ExpressionKind(Compiler, Node->Children[0]);
        if (!CompileLValueAddress(Compiler, Node->Children[0]) || !SbAppend(&Compiler->Text, "    push rax\n"))
        {
            return FALSE;
        }
        if (!SbAppendFormat(&Compiler->Text, "    call %s\n    pop rcx\n    mov qword ptr [rcx], rax\n", Kind == COMPILER_VALUE_STRING ? "nrt_read_string" : "nrt_read_int"))
        {
            return FALSE;
        }
        return TRUE;
    }

    if (TokenEquals(Node->Left->Token, "exists"))
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            CompilerError(Compiler, Node->Token, "exists is not supported by Windows native compiler yet");
            return FALSE;
        }
        if (Node->ChildCount != 1)
        {
            CompilerError(Compiler, Node->Token, "exists expects one argument");
            return FALSE;
        }
        return CompileCallArgs(Compiler, Node, "nrt_exists");
    }

    if (TokenEquals(Node->Left->Token, "charat"))
    {
        if (Node->ChildCount != 2)
        {
            CompilerError(Compiler, Node->Token, "charat expects two arguments");
            return FALSE;
        }
        if (!CompileExpression(Compiler, Node->Children[0]) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Children[1]) || !SbAppend(&Compiler->Text, "    pop rcx\n    movsx rax, byte ptr [rcx + rax]\n"))
        {
            return FALSE;
        }
        return TRUE;
    }

    if (TokenEquals(Node->Left->Token, "substr"))
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            CompilerError(Compiler, Node->Token, "substr is not supported by Windows native compiler yet");
            return FALSE;
        }
        if (Node->ChildCount != 3)
        {
            CompilerError(Compiler, Node->Token, "substr expects three arguments");
            return FALSE;
        }
        return CompileCallArgs(Compiler, Node, "nrt_substr");
    }

    if (TokenEquals(Node->Left->Token, "writefile") || TokenEquals(Node->Left->Token, "appendfile"))
    {
        CONST CHAR8 *ModeLabel;

        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            CompilerError(Compiler, Node->Token, "file writing is not supported by Windows native compiler yet");
            return FALSE;
        }
        if (Node->ChildCount != 2)
        {
            CompilerError(Compiler, Node->Token, "file write builtin expects two arguments");
            return FALSE;
        }

        ModeLabel = TokenEquals(Node->Left->Token, "writefile") ? ".LC_mode_wb" : ".LC_mode_ab";
        if (!CompileExpression(Compiler, Node->Children[0]) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Children[1]) || !SbAppend(&Compiler->Text, "    push rax\n") || !SbAppendFormat(&Compiler->Text, "    lea rax, [rip + %s]\n    push rax\n", ModeLabel))
        {
            return FALSE;
        }
        if (!SbAppend(&Compiler->Text, "    pop rdx\n    pop rsi\n    pop rdi\n    call nrt_writefile\n"))
        {
            CompilerError(Compiler, Node->Token, "out of memory");
            return FALSE;
        }
        return TRUE;
    }

    return FALSE;
}

STATIC BOOLEAN EmitPrintf(COMPILER *Compiler, AST_NODE *Arg, COMPILER_VALUE_KIND Kind)
{
    (void)Arg;

    if (Kind == COMPILER_VALUE_STRING)
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            return SbAppend(&Compiler->Text, "    mov rdx, rax\n    lea rcx, [rip + .LC_fmt_str]\n    call printf\n");
        }
        return SbAppend(&Compiler->Text, "    mov rsi, rax\n    lea rdi, [rip + .LC_fmt_str]\n    xor eax, eax\n    call printf\n");
    }
    if (Kind == COMPILER_VALUE_BOOL)
    {
        UINT32 TrueLabel;
        UINT32 EndLabel;

        TrueLabel = NewLabel(Compiler);
        EndLabel  = NewLabel(Compiler);
        if (!SbAppendFormat(&Compiler->Text, "    cmp rax, 0\n    jne .L_bool_true_%u\n    lea rax, [rip + .LC_false]\n    jmp .L_bool_end_%u\n.L_bool_true_%u:\n    lea rax, [rip + .LC_true]\n.L_bool_end_%u:\n", TrueLabel, EndLabel, TrueLabel, EndLabel))
        {
            return FALSE;
        }

        return EmitPrintf(Compiler, Arg, COMPILER_VALUE_STRING);
    }
    if (Kind == COMPILER_VALUE_CHAR)
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            return SbAppend(&Compiler->Text, "    mov rdx, rax\n    lea rcx, [rip + .LC_fmt_char]\n    call printf\n");
        }
        return SbAppend(&Compiler->Text, "    mov rsi, rax\n    lea rdi, [rip + .LC_fmt_char]\n    xor eax, eax\n    call printf\n");
    }
    if (Kind == COMPILER_VALUE_STRUCT)
    {
        return EmitPrintStruct(Compiler, Arg);
    }
    if (Kind == COMPILER_VALUE_ENUM)
    {
        return EmitPrintEnum(Compiler, Arg);
    }
    if (Kind == COMPILER_VALUE_ARRAY)
    {
        if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
        {
            return SbAppend(&Compiler->Text, "    mov rcx, rax\n    call nrt_print_array\n");
        }
        return SbAppend(&Compiler->Text, "    mov rdi, rax\n    call nrt_print_array\n");
    }

    if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        return SbAppend(&Compiler->Text, "    mov rdx, rax\n    lea rcx, [rip + .LC_fmt_int]\n    call printf\n");
    }
    return SbAppend(&Compiler->Text, "    mov rsi, rax\n    lea rdi, [rip + .LC_fmt_int]\n    xor eax, eax\n    call printf\n");
}

STATIC BOOLEAN CompileStringSegmentPrint(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Data, UINT32 Len)
{
    CHAR8 Label[64];
    TOKEN SegmentToken;

    if (Len == 0)
    {
        return TRUE;
    }

    SegmentToken          = Token;
    SegmentToken.value    = Data;
    SegmentToken.ValueLen = Len;

    snprintf(Label, sizeof(Label), ".LC_str_%u", Compiler->StringCounter++);
    if (!EmitStringBytes(Compiler, Label, SegmentToken))
    {
        return FALSE;
    }
    if (!SbAppendFormat(&Compiler->Text, "    lea rax, [rip + %s]\n", Label))
    {
        CompilerError(Compiler, Token, "out of memory");
        return FALSE;
    }

    return EmitPrintf(Compiler, NULL, COMPILER_VALUE_STRING);
}

STATIC BOOLEAN CompileInterpolatedStringPrint(COMPILER *Compiler, TOKEN Token)
{
    UINT32 Index;
    UINT32 SegmentStart;

    Index        = 0;
    SegmentStart = 0;

    while (Index < Token.ValueLen)
    {
        if (Token.value[Index] == '<')
        {
            UINT32 End;

            End = FindInterpolationEnd(Token.value, Token.ValueLen, Index + 1);
            if (End < Token.ValueLen)
            {
                AST_NODE           *Expression;
                CHAR8              *ExpressionSource;
                COMPILER_VALUE_KIND Kind;

                if (!CompileStringSegmentPrint(Compiler, Token, Token.value + SegmentStart, Index - SegmentStart))
                {
                    return FALSE;
                }

                ExpressionSource = NULL;
                Expression       = ParseInterpolationExpression(Compiler, Token, Token.value + Index + 1, End - Index - 1, &ExpressionSource);
                if (Expression == NULL)
                {
                    return FALSE;
                }

                Kind = ExpressionKind(Compiler, Expression);
                if (!CompileExpression(Compiler, Expression) || !EmitPrintf(Compiler, Expression, Kind))
                {
                    AstFree(Expression);
                    free(ExpressionSource);
                    return FALSE;
                }

                AstFree(Expression);
                free(ExpressionSource);
                Index        = End + 1;
                SegmentStart = Index;
                continue;
            }
        }

        Index++;
    }

    return CompileStringSegmentPrint(Compiler, Token, Token.value + SegmentStart, Token.ValueLen - SegmentStart);
}

STATIC BOOLEAN EmitInlineStringPrint(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Text)
{
    TOKEN SegmentToken;

    SegmentToken          = Token;
    SegmentToken.value    = Text;
    SegmentToken.ValueLen = (UINT32)strlen(Text);
    return CompileStringSegmentPrint(Compiler, SegmentToken, SegmentToken.value, SegmentToken.ValueLen);
}

STATIC BOOLEAN EmitInlineTokenTextPrint(COMPILER *Compiler, TOKEN Token, CONST CHAR8 *Text, UINT32 Len)
{
    return CompileStringSegmentPrint(Compiler, Token, Text, Len);
}

STATIC BOOLEAN EmitPrintStruct(COMPILER *Compiler, AST_NODE *Arg)
{
    COMPILER_SYMBOL *Symbol;
    AST_NODE        *TypeDecl;
    UINT32           Index;

    if (Arg == NULL || Arg->Type != AST_NODE_IDENTIFIER)
    {
        CompilerError(Compiler, Arg != NULL ? Arg->Token : (TOKEN){0}, "native struct printing requires a named struct value");
        return FALSE;
    }

    Symbol = FindSymbol(Compiler, Arg->Token);
    TypeDecl = Symbol == NULL ? NULL : FindTypeDeclByName(Compiler, Symbol->TypeName, Symbol->TypeNameLen);
    if (TypeDecl == NULL || TypeDecl->Left == NULL || TypeDecl->Left->Type != AST_NODE_STRUCT)
    {
        CompilerError(Compiler, Arg->Token, "unknown struct type");
        return FALSE;
    }

    if (!SbAppend(&Compiler->Text, "    push rax\n") || !EmitInlineTokenTextPrint(Compiler, Arg->Token, TypeDecl->Token.value, TypeDecl->Token.ValueLen) || !EmitInlineStringPrint(Compiler, Arg->Token, "{ "))
    {
        return FALSE;
    }

    for (Index = 0; Index < TypeDecl->Left->ChildCount; Index++)
    {
        AST_NODE           *Field;
        COMPILER_VALUE_KIND Kind;

        Field = TypeDecl->Left->Children[Index];
        Kind  = TypeNodeKind(Compiler, Field->Left);

        if (Index > 0 && !EmitInlineStringPrint(Compiler, Arg->Token, ", "))
        {
            return FALSE;
        }
        if (!EmitInlineTokenTextPrint(Compiler, Field->Token, Field->Token.value, Field->Token.ValueLen) || !EmitInlineStringPrint(Compiler, Arg->Token, ": "))
        {
            return FALSE;
        }
        if (!SbAppendFormat(&Compiler->Text, "    pop rcx\n    push rcx\n    mov rax, qword ptr [rcx + %u]\n", Index * 8) || !EmitPrintf(Compiler, Field, Kind))
        {
            return FALSE;
        }
    }

    return EmitInlineStringPrint(Compiler, Arg->Token, " }") && SbAppend(&Compiler->Text, "    pop rax\n");
}

STATIC BOOLEAN EmitPrintEnum(COMPILER *Compiler, AST_NODE *Arg)
{
    COMPILER_SYMBOL *Symbol;
    AST_NODE        *TypeDecl;
    UINT32           Index;
    UINT32           EndLabel;
    INT64            NextValue;

    if (Arg == NULL || Arg->Type != AST_NODE_IDENTIFIER)
    {
        return EmitPrintf(Compiler, Arg, COMPILER_VALUE_INT);
    }

    Symbol = FindSymbol(Compiler, Arg->Token);
    TypeDecl = Symbol == NULL ? NULL : FindTypeDeclByName(Compiler, Symbol->TypeName, Symbol->TypeNameLen);
    if (TypeDecl == NULL || TypeDecl->Left == NULL || TypeDecl->Left->Type != AST_NODE_ENUM)
    {
        return EmitPrintf(Compiler, Arg, COMPILER_VALUE_INT);
    }

    EndLabel = NewLabel(Compiler);
    if (!SbAppend(&Compiler->Text, "    push rax\n"))
    {
        return FALSE;
    }

    NextValue = 0;
    for (Index = 0; Index < TypeDecl->Left->ChildCount; Index++)
    {
        AST_NODE *Member;
        INT64     Value;
        UINT32    NextLabel;

        Member = TypeDecl->Left->Children[Index];
        Value = NextValue;
        if (Member->Right != NULL && !EvalConstInteger(Member->Right, &Value))
        {
            Value = NextValue;
        }
        NextValue = Value + 1;

        NextLabel = NewLabel(Compiler);
        if (!SbAppendFormat(&Compiler->Text, "    mov rcx, qword ptr [rsp]\n    cmp rcx, %lld\n    jne .L_enum_next_%u\n", (long long)Value, NextLabel) ||
            !EmitInlineTokenTextPrint(Compiler, Arg->Token, TypeDecl->Token.value, TypeDecl->Token.ValueLen) ||
            !EmitInlineStringPrint(Compiler, Arg->Token, ".") ||
            !EmitInlineTokenTextPrint(Compiler, Member->Token, Member->Token.value, Member->Token.ValueLen) ||
            !SbAppendFormat(&Compiler->Text, "    jmp .L_enum_end_%u\n.L_enum_next_%u:\n", EndLabel, NextLabel))
        {
            return FALSE;
        }
    }

    if (!SbAppend(&Compiler->Text, "    mov rax, qword ptr [rsp]\n") || !EmitPrintf(Compiler, Arg, COMPILER_VALUE_INT))
    {
        return FALSE;
    }

    return SbAppendFormat(&Compiler->Text, ".L_enum_end_%u:\n    add rsp, 8\n", EndLabel);
}

STATIC BOOLEAN CompileCall(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 Index;
    AST_NODE *Function;
    CHAR8 Label[256];

    if (Node->Left == NULL || Node->Left->Type != AST_NODE_IDENTIFIER)
    {
        CompilerError(Compiler, Node->Token, "function calls require an identifier callee");
        return FALSE;
    }

    if (!TokenEquals(Node->Left->Token, "print"))
    {
        Function = FindFunction(Compiler, Node->Left->Token);
        if (Function == NULL)
        {
            CompilerError(Compiler, Node->Left->Token, "undefined function");
            return FALSE;
        }
        if (Node->ChildCount != Function->ChildCount)
        {
            CompilerError(Compiler, Node->Token, "function argument count mismatch");
            return FALSE;
        }
        snprintf(Label, sizeof(Label), "nfn_%.*s", (INT32)Node->Left->Token.ValueLen, Node->Left->Token.value);
        return CompileCallArgs(Compiler, Node, Label);
    }

    for (Index = 0; Index < Node->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE           *Arg;
        COMPILER_VALUE_KIND Kind;

        Arg = Node->Children[Index];
        if (Arg->Type == AST_NODE_STRING)
        {
            if (!CompileInterpolatedStringPrint(Compiler, Arg->Token))
            {
                return FALSE;
            }
            continue;
        }

        Kind = ExpressionKind(Compiler, Arg);
        if (!CompileExpression(Compiler, Arg))
        {
            return FALSE;
        }

        if (!EmitPrintf(Compiler, Arg, Kind))
        {
            CompilerError(Compiler, Arg->Token, "out of memory");
            return FALSE;
        }
    }

    return SbAppend(&Compiler->Text, "    xor rax, rax\n");
}

STATIC AST_NODE *FindTypeDeclByName(COMPILER *Compiler, CONST CHAR8 *Name, UINT32 NameLen)
{
    UINT32 Index;

    if (Compiler == NULL || Compiler->Program == NULL || Name == NULL)
    {
        return NULL;
    }

    for (Index = 0; Index < Compiler->Program->ChildCount; Index++)
    {
        AST_NODE *Node = Compiler->Program->Children[Index];
        if (Node != NULL && Node->Type == AST_NODE_TYPE_DECL && Node->Token.ValueLen == NameLen && Node->Token.value != NULL && strncmp(Node->Token.value, Name, NameLen) == 0)
        {
            return Node;
        }
    }

    return NULL;
}

STATIC INT32 StructFieldIndex(AST_NODE *TypeDecl, TOKEN FieldToken)
{
    UINT32 Index;

    if (TypeDecl == NULL || TypeDecl->Left == NULL || TypeDecl->Left->Type != AST_NODE_STRUCT)
    {
        return -1;
    }

    for (Index = 0; Index < TypeDecl->Left->ChildCount; Index++)
    {
        AST_NODE *Field = TypeDecl->Left->Children[Index];
        if (Field != NULL && Field->Token.ValueLen == FieldToken.ValueLen && Field->Token.value != NULL && strncmp(Field->Token.value, FieldToken.value, FieldToken.ValueLen) == 0)
        {
            return (INT32)Index;
        }
    }

    return -1;
}

STATIC BOOLEAN CompileLValueAddress(COMPILER *Compiler, AST_NODE *Node)
{
    COMPILER_SYMBOL *Symbol;

    if (Node == NULL)
    {
        return FALSE;
    }

    if (Node->Type == AST_NODE_IDENTIFIER)
    {
        Symbol = FindSymbol(Compiler, Node->Token);
        if (Symbol == NULL)
        {
            CompilerError(Compiler, Node->Token, "undefined variable");
            return FALSE;
        }
        if (Symbol->IsImmediate)
        {
            CompilerError(Compiler, Node->Token, "constant is not assignable");
            return FALSE;
        }
        if (Symbol->IsGlobal)
        {
            return SbAppendFormat(&Compiler->Text, "    lea rax, [rip + .LG_%.*s]\n", (INT32)Symbol->NameLen, Symbol->Name);
        }
        return SbAppendFormat(&Compiler->Text, "    lea rax, [rbp - %d]\n", Symbol->Offset);
    }

    if (Node->Type == AST_NODE_INDEX)
    {
        if (!CompileExpression(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Right))
        {
            return FALSE;
        }
        return SbAppend(&Compiler->Text, "    pop rcx\n    lea rax, [rcx + 8 + rax * 8]\n");
    }

    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_STAR)
    {
        return CompileExpression(Compiler, Node->Left);
    }

    if (Node->Type == AST_NODE_MEMBER)
    {
        TOKEN            FieldToken;
        AST_NODE        *TypeDecl;
        INT32            FieldIndex;
        CONST CHAR8     *TypeName;
        UINT32           TypeNameLen;

        if (Node->Right == NULL)
        {
            CompilerError(Compiler, Node->Token, "invalid member access");
            return FALSE;
        }

        TypeName    = NULL;
        TypeNameLen = 0;
        if (Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER)
        {
            Symbol = FindSymbol(Compiler, Node->Left->Token);
            if (Symbol != NULL)
            {
                TypeName    = Symbol->TypeName;
                TypeNameLen = Symbol->TypeNameLen;
            }
        }

        TypeDecl = FindTypeDeclByName(Compiler, TypeName, TypeNameLen);
        FieldToken = Node->Right->Token;
        FieldIndex = StructFieldIndex(TypeDecl, FieldToken);
        if (FieldIndex < 0)
        {
            CompilerError(Compiler, FieldToken, "unknown struct member");
            return FALSE;
        }

        if (!CompileExpression(Compiler, Node->Left))
        {
            return FALSE;
        }
        if (Node->Token.type == TOKEN_OP_ARROW)
        {
            if (!SbAppend(&Compiler->Text, "    mov rax, qword ptr [rax]\n"))
            {
                return FALSE;
            }
        }

        return SbAppendFormat(&Compiler->Text, "    add rax, %d\n", FieldIndex * 8);
    }

    CompilerError(Compiler, Node->Token, "expression is not assignable");
    return FALSE;
}

STATIC BOOLEAN CheckAssignable(COMPILER *Compiler, AST_NODE *Node)
{
    COMPILER_SYMBOL *Symbol;

    if (Node == NULL)
    {
        return FALSE;
    }

    if (Node->Type == AST_NODE_IDENTIFIER)
    {
        Symbol = FindSymbol(Compiler, Node->Token);
        if (Symbol == NULL)
        {
            CompilerError(Compiler, Node->Token, "undefined variable");
            return FALSE;
        }
        if (Symbol->IsImmediate || Symbol->IsConst)
        {
            CompilerError(Compiler, Node->Token, "cannot assign to const value");
            return FALSE;
        }
        return TRUE;
    }

    if (Node->Type == AST_NODE_INDEX || Node->Type == AST_NODE_MEMBER)
    {
        return CheckAssignable(Compiler, Node->Left);
    }

    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_STAR)
    {
        return TRUE;
    }

    return TRUE;
}

STATIC BOOLEAN CompileArrayLiteral(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 Index;
    CONST CHAR8 *LengthRegister;

    LengthRegister = Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64 ? "rcx" : "rdi";

    if (!SbAppendFormat(&Compiler->Text, "    mov %s, %u\n    call nrt_array_new\n    push rax\n", LengthRegister, Node->ChildCount))
    {
        return FALSE;
    }

    for (Index = 0; Index < Node->ChildCount; Index++)
    {
        if (!CompileExpression(Compiler, Node->Children[Index]) || !SbAppendFormat(&Compiler->Text, "    pop rcx\n    mov qword ptr [rcx + 8 + %u], rax\n    push rcx\n", Index * 8))
        {
            return FALSE;
        }
    }

    return SbAppend(&Compiler->Text, "    pop rax\n");
}

STATIC BOOLEAN CompileArrayNew(COMPILER *Compiler, AST_NODE *SizeNode)
{
    CONST CHAR8 *LengthRegister;

    LengthRegister = Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64 ? "rcx" : "rdi";

    if (SizeNode == NULL)
    {
        return SbAppendFormat(&Compiler->Text, "    xor %s, %s\n    call nrt_array_new\n", LengthRegister, LengthRegister);
    }

    return CompileExpression(Compiler, SizeNode) && SbAppendFormat(&Compiler->Text, "    mov %s, rax\n    call nrt_array_new\n", LengthRegister);
}

STATIC BOOLEAN CompileStructNew(COMPILER *Compiler, TOKEN Token, AST_NODE *TypeDecl)
{
    UINT32 FieldCount;

    if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        CompilerError(Compiler, Token, "structs are not supported by Windows native compiler yet");
        return FALSE;
    }
    if (TypeDecl == NULL || TypeDecl->Left == NULL || TypeDecl->Left->Type != AST_NODE_STRUCT)
    {
        CompilerError(Compiler, Token, "unknown struct type");
        return FALSE;
    }

    FieldCount = TypeDecl->Left->ChildCount;
    return SbAppendFormat(&Compiler->Text, "    mov rdi, %u\n    call nrt_struct_new\n", FieldCount);
}

STATIC BOOLEAN CompilerKindsCompatible(COMPILER_VALUE_KIND Left, COMPILER_VALUE_KIND Right)
{
    if (Left == Right)
    {
        return TRUE;
    }
    if ((Left == COMPILER_VALUE_INT || Left == COMPILER_VALUE_BOOL || Left == COMPILER_VALUE_CHAR || Left == COMPILER_VALUE_ENUM) && (Right == COMPILER_VALUE_INT || Right == COMPILER_VALUE_BOOL || Right == COMPILER_VALUE_CHAR || Right == COMPILER_VALUE_ENUM))
    {
        return TRUE;
    }
    return FALSE;
}

STATIC BOOLEAN CompileLoopStepValue(AST_NODE *Node, INT64 *OutStep)
{
    if (!EvalConstInteger(Node, OutStep))
    {
        return FALSE;
    }
    return *OutStep != 0;
}

STATIC BOOLEAN CompileExpression(COMPILER *Compiler, AST_NODE *Node)
{
    COMPILER_SYMBOL *Symbol;

    if (Node == NULL || Compiler->HadError)
    {
        return FALSE;
    }

    switch (Node->Type)
    {
    case AST_NODE_INTEGER:
        return SbAppendFormat(&Compiler->Text, "    mov rax, %lld\n", (long long)ParseIntegerToken(Node->Token));
    case AST_NODE_STRING:
    {
        CHAR8 Label[64];

        snprintf(Label, sizeof(Label), ".LC_str_%u", Compiler->StringCounter++);
        if (!EmitStringBytes(Compiler, Label, Node->Token))
        {
            return FALSE;
        }
        return SbAppendFormat(&Compiler->Text, "    lea rax, [rip + %s]\n", Label);
    }
    case AST_NODE_BOOLEAN:
        return SbAppendFormat(&Compiler->Text, "    mov rax, %d\n", TokenEquals(Node->Token, "TRUE") ? 1 : 0);
    case AST_NODE_CHAR:
        if (Node->Token.ValueLen >= 2 && Node->Token.value[0] == '\\')
        {
            return SbAppendFormat(&Compiler->Text, "    mov rax, %d\n", (INT32)DecodeEscape(Node->Token.value[1]));
        }
        return SbAppendFormat(&Compiler->Text, "    mov rax, %d\n", Node->Token.ValueLen == 0 ? 0 : (INT32)Node->Token.value[0]);
    case AST_NODE_IDENTIFIER:
        Symbol = FindSymbol(Compiler, Node->Token);
        if (Symbol == NULL)
        {
            CompilerError(Compiler, Node->Token, "undefined variable");
            return FALSE;
        }
        if (Symbol->IsImmediate)
        {
            return SbAppendFormat(&Compiler->Text, "    mov rax, %lld\n", (long long)Symbol->Immediate);
        }
        if (Symbol->IsGlobal)
        {
            return SbAppendFormat(&Compiler->Text, "    mov rax, qword ptr [rip + .LG_%.*s]\n", (INT32)Symbol->NameLen, Symbol->Name);
        }
        return SbAppendFormat(&Compiler->Text, "    mov rax, qword ptr [rbp - %d]\n", Symbol->Offset);
    case AST_NODE_UNARY:
        if (Node->Token.type == TOKEN_OP_BIT_AND)
        {
            return CompileLValueAddress(Compiler, Node->Left);
        }
        if (Node->Token.type == TOKEN_OP_STAR)
        {
            return CompileExpression(Compiler, Node->Left) && SbAppend(&Compiler->Text, "    mov rax, qword ptr [rax]\n");
        }
        if (!CompileExpression(Compiler, Node->Left))
        {
            return FALSE;
        }
        switch (Node->Token.type)
        {
        case TOKEN_OP_PLUS:
            return TRUE;
        case TOKEN_OP_MINUS:
            return SbAppend(&Compiler->Text, "    neg rax\n");
        case TOKEN_OP_NOT:
            return SbAppend(&Compiler->Text, "    cmp rax, 0\n    sete al\n    movzx rax, al\n");
        case TOKEN_OP_BIT_NOT:
            return SbAppend(&Compiler->Text, "    not rax\n");
        default:
            CompilerError(Compiler, Node->Token, "unsupported unary operator");
            return FALSE;
        }
    case AST_NODE_BINARY:
        if (Node->Token.type == TOKEN_OP_SWAP)
        {
            if (!CheckAssignable(Compiler, Node->Left) || !CheckAssignable(Compiler, Node->Right) || !CompileLValueAddress(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileLValueAddress(Compiler, Node->Right))
            {
                return FALSE;
            }
            return SbAppend(&Compiler->Text, "    pop rcx\n    mov rdx, qword ptr [rcx]\n    mov r8, qword ptr [rax]\n    mov qword ptr [rcx], r8\n    mov qword ptr [rax], rdx\n    xor rax, rax\n");
        }

        if (ExpressionKind(Compiler, Node->Left) == COMPILER_VALUE_STRING || ExpressionKind(Compiler, Node->Right) == COMPILER_VALUE_STRING)
        {
            CompilerError(Compiler, Node->Token, "operator requires numeric values");
            return FALSE;
        }

        if (Node->Token.type == TOKEN_OP_AND)
        {
            if (!CompileExpression(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    cmp rax, 0\n    setne al\n    movzx rax, al\n    push rax\n") || !CompileExpression(Compiler, Node->Right))
            {
                return FALSE;
            }
            return SbAppend(&Compiler->Text, "    cmp rax, 0\n    setne al\n    movzx rax, al\n    pop rcx\n    and rax, rcx\n");
        }
        if (Node->Token.type == TOKEN_OP_OR)
        {
            if (!CompileExpression(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    cmp rax, 0\n    setne al\n    movzx rax, al\n    push rax\n") || !CompileExpression(Compiler, Node->Right))
            {
                return FALSE;
            }
            return SbAppend(&Compiler->Text, "    cmp rax, 0\n    setne al\n    movzx rax, al\n    pop rcx\n    or rax, rcx\n    cmp rax, 0\n    setne al\n    movzx rax, al\n");
        }

        if (!CompileExpression(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Right) || !SbAppend(&Compiler->Text, "    pop rcx\n"))
        {
            return FALSE;
        }

        switch (Node->Token.type)
        {
        case TOKEN_OP_PLUS:
            return SbAppend(&Compiler->Text, "    add rax, rcx\n");
        case TOKEN_OP_MINUS:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    sub rax, r8\n");
        case TOKEN_OP_STAR:
            return SbAppend(&Compiler->Text, "    imul rax, rcx\n");
        case TOKEN_OP_SLASH:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    cqo\n    idiv r8\n");
        case TOKEN_OP_PERCENT:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    cqo\n    idiv r8\n    mov rax, rdx\n");
        case TOKEN_OP_EQ:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    sete al\n    movzx rax, al\n");
        case TOKEN_OP_NEQ:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    setne al\n    movzx rax, al\n");
        case TOKEN_OP_LT:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    setl al\n    movzx rax, al\n");
        case TOKEN_OP_GT:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    setg al\n    movzx rax, al\n");
        case TOKEN_OP_LTE:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    setle al\n    movzx rax, al\n");
        case TOKEN_OP_GTE:
            return SbAppend(&Compiler->Text, "    cmp rcx, rax\n    setge al\n    movzx rax, al\n");
        case TOKEN_OP_BIT_AND:
            return SbAppend(&Compiler->Text, "    and rax, rcx\n");
        case TOKEN_OP_BIT_OR:
            return SbAppend(&Compiler->Text, "    or rax, rcx\n");
        case TOKEN_OP_BIT_XOR:
            return SbAppend(&Compiler->Text, "    xor rax, rcx\n");
        case TOKEN_OP_NAND:
            return SbAppend(&Compiler->Text, "    and rax, rcx\n    not rax\n");
        case TOKEN_OP_NOR:
            return SbAppend(&Compiler->Text, "    or rax, rcx\n    not rax\n");
        case TOKEN_OP_LSHIFT:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    mov rcx, r8\n    shl rax, cl\n");
        case TOKEN_OP_RSHIFT:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    mov rcx, r8\n    sar rax, cl\n");
        case TOKEN_OP_RLSHIFT:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    mov rcx, r8\n    rol rax, cl\n");
        case TOKEN_OP_RRSHIFT:
            return SbAppend(&Compiler->Text, "    mov r8, rax\n    mov rax, rcx\n    mov rcx, r8\n    ror rax, cl\n");
        default:
            CompilerError(Compiler, Node->Token, "unsupported binary operator");
            return FALSE;
        }
    case AST_NODE_ASSIGN:
        if (!CheckAssignable(Compiler, Node->Left) || !CompileLValueAddress(Compiler, Node->Left) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Right))
        {
            return FALSE;
        }
        return SbAppend(&Compiler->Text, "    pop rcx\n    mov qword ptr [rcx], rax\n");
    case AST_NODE_POSTFIX:
        if (!CheckAssignable(Compiler, Node->Left) || !CompileLValueAddress(Compiler, Node->Left))
        {
            return FALSE;
        }
        return SbAppendFormat(&Compiler->Text, "    mov rcx, rax\n    mov rax, qword ptr [rcx]\n    %s qword ptr [rcx], 1\n", Node->Token.type == TOKEN_OP_INCREMENT ? "add" : "sub");
    case AST_NODE_CALL:
        if (CompileNativeBuiltinCall(Compiler, Node))
        {
            return TRUE;
        }
        if (Compiler->HadError)
        {
            return FALSE;
        }
        return CompileCall(Compiler, Node);
    case AST_NODE_ARRAY:
        return CompileArrayLiteral(Compiler, Node);
    case AST_NODE_INDEX:
    case AST_NODE_MEMBER:
        return CompileLValueAddress(Compiler, Node) && SbAppend(&Compiler->Text, "    mov rax, qword ptr [rax]\n");
    default:
        CompilerError(Compiler, Node->Token, "expression is not supported by native compiler yet");
        return FALSE;
    }
}

STATIC BOOLEAN CompileBlock(COMPILER *Compiler, AST_NODE *Block)
{
    UINT32 Index;

    if (Block == NULL)
    {
        return TRUE;
    }

    for (Index = 0; Index < Block->ChildCount && !Compiler->HadError; Index++)
    {
        if (!CompileStatement(Compiler, Block->Children[Index]))
        {
            return FALSE;
        }
    }

    return TRUE;
}

STATIC BOOLEAN CompileDeclaration(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 Index;

    for (Index = 0; Index < Node->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE        *Decl;
        COMPILER_SYMBOL *Symbol;

        Decl   = Node->Children[Index];
        Symbol = FindSymbol(Compiler, Decl->Token);
        if (Symbol == NULL)
        {
            CompilerError(Compiler, Decl->Token, "internal compiler symbol error");
            return FALSE;
        }

        if (Decl->Right != NULL)
        {
            if (!CompilerKindsCompatible(Symbol->Kind, ExpressionKind(Compiler, Decl->Right)))
            {
                CompilerError(Compiler, Decl->Right->Token, Symbol->Kind == COMPILER_VALUE_STRING ? "type mismatch: expected 'string', got 'int'" : "type mismatch: expected 'int', got 'string'");
                return FALSE;
            }
            if (!CompileExpression(Compiler, Decl->Right))
            {
                return FALSE;
            }
        }
        else if (Symbol->Kind == COMPILER_VALUE_ARRAY)
        {
            if (!CompileArrayNew(Compiler, Decl->Left != NULL && Decl->Left->Type == AST_NODE_ARRAY ? Decl->Left->Left : NULL))
            {
                return FALSE;
            }
        }
        else if (Symbol->Kind == COMPILER_VALUE_STRUCT)
        {
            if (!CompileStructNew(Compiler, Decl->Token, FindTypeDeclByName(Compiler, Symbol->TypeName, Symbol->TypeNameLen)))
            {
                return FALSE;
            }
        }
        else if (Symbol->Kind == COMPILER_VALUE_STRING)
        {
            TOKEN EmptyToken;
            CHAR8 Label[64];

            memset(&EmptyToken, 0, sizeof(EmptyToken));
            EmptyToken.location = Decl->Token.location;
            snprintf(Label, sizeof(Label), ".LC_str_%u", Compiler->StringCounter++);
            if (!EmitStringBytes(Compiler, Label, EmptyToken) || !SbAppendFormat(&Compiler->Text, "    lea rax, [rip + %s]\n", Label))
            {
                CompilerError(Compiler, Decl->Token, "out of memory");
                return FALSE;
            }
        }
        else if (!SbAppend(&Compiler->Text, "    xor rax, rax\n"))
        {
            CompilerError(Compiler, Decl->Token, "out of memory");
            return FALSE;
        }

        if (Symbol->IsGlobal)
        {
            if (!SbAppendFormat(&Compiler->Text, "    mov qword ptr [rip + .LG_%.*s], rax\n", (INT32)Symbol->NameLen, Symbol->Name))
            {
                CompilerError(Compiler, Decl->Token, "out of memory");
                return FALSE;
            }
        }
        else if (!SbAppendFormat(&Compiler->Text, "    mov qword ptr [rbp - %d], rax\n", Symbol->Offset))
        {
            CompilerError(Compiler, Decl->Token, "out of memory");
            return FALSE;
        }
    }

    return TRUE;
}

STATIC BOOLEAN CompileIf(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 ElseLabel;
    UINT32 EndLabel;

    ElseLabel = NewLabel(Compiler);
    EndLabel  = NewLabel(Compiler);

    if (!CompileExpression(Compiler, Node->Left) || !SbAppendFormat(&Compiler->Text, "    cmp rax, 0\n    je .L_else_%u\n", ElseLabel))
    {
        return FALSE;
    }

    if (Node->ChildCount > 0 && !CompileBlock(Compiler, Node->Children[0]))
    {
        return FALSE;
    }

    if (!SbAppendFormat(&Compiler->Text, "    jmp .L_end_%u\n.L_else_%u:\n", EndLabel, ElseLabel))
    {
        CompilerError(Compiler, Node->Token, "out of memory");
        return FALSE;
    }

    if (Node->ChildCount > 1)
    {
        if (Node->Children[1]->Type == AST_NODE_IF)
        {
            if (!CompileIf(Compiler, Node->Children[1]))
            {
                return FALSE;
            }
        }
        else if (!CompileBlock(Compiler, Node->Children[1]))
        {
            return FALSE;
        }
    }

    return SbAppendFormat(&Compiler->Text, ".L_end_%u:\n", EndLabel);
}

STATIC BOOLEAN CompileLoop(COMPILER *Compiler, AST_NODE *Node)
{
    UINT32 StartLabel;
    UINT32 EndLabel;
    UINT32 ContinueLabel;

    if (Node->ChildCount != 1 && Node->ChildCount != 3)
    {
        CompilerError(Compiler, Node->Token, "loop expects one or three header expressions");
        return FALSE;
    }

    StartLabel = NewLabel(Compiler);
    EndLabel   = NewLabel(Compiler);
    ContinueLabel = NewLabel(Compiler);
    if (Compiler->LoopDepth >= 64)
    {
        CompilerError(Compiler, Node->Token, "loop nesting too deep");
        return FALSE;
    }
    Compiler->LoopBreakLabels[Compiler->LoopDepth] = EndLabel;
    Compiler->LoopContinueLabels[Compiler->LoopDepth] = ContinueLabel;
    Compiler->LoopDepth++;

    if (Node->ChildCount == 1)
    {
        if (!SbAppendFormat(&Compiler->Text, ".L_loop_continue_%u:\n.L_loop_%u:\n", ContinueLabel, StartLabel) || !CompileExpression(Compiler, Node->Children[0]) || !SbAppendFormat(&Compiler->Text, "    cmp rax, 0\n    je .L_loop_end_%u\n", EndLabel))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }

        if (!CompileBlock(Compiler, Node->Right))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }

        Compiler->LoopDepth--;
        return SbAppendFormat(&Compiler->Text, "    jmp .L_loop_%u\n.L_loop_end_%u:\n", StartLabel, EndLabel);
    }

    {
        AST_NODE *CounterNode;
        AST_NODE *CounterExpr;
        INT64     Step;

        CounterNode = Node->Children[0];
        CounterExpr = CounterNode;
        if (CounterNode->Type == AST_NODE_SET)
        {
            if (CounterNode->ChildCount != 1)
            {
                CompilerError(Compiler, CounterNode->Token, "loop initializer expects one variable");
                Compiler->LoopDepth--;
                return FALSE;
            }
            if (!CompileDeclaration(Compiler, CounterNode))
            {
                Compiler->LoopDepth--;
                return FALSE;
            }
            CounterExpr = CounterNode->Children[0];
        }
        else if (CounterNode->Type != AST_NODE_IDENTIFIER)
        {
            CompilerError(Compiler, CounterNode->Token, "loop counter must be an identifier");
            Compiler->LoopDepth--;
            return FALSE;
        }

        if (!CompileLoopStepValue(Node->Children[2], &Step))
        {
            CompilerError(Compiler, Node->Children[2]->Token, "loop step must be a non-zero integer literal");
            Compiler->LoopDepth--;
            return FALSE;
        }

        if (!SbAppendFormat(&Compiler->Text, ".L_loop_%u:\n", StartLabel) || !CompileExpression(Compiler, CounterExpr) || !SbAppend(&Compiler->Text, "    push rax\n") || !CompileExpression(Compiler, Node->Children[1]) || !SbAppend(&Compiler->Text, "    pop rcx\n"))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }
        if (!SbAppendFormat(&Compiler->Text, Step > 0 ? "    cmp rcx, rax\n    jge .L_loop_end_%u\n" : "    cmp rcx, rax\n    jle .L_loop_end_%u\n", EndLabel))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }

        if (!CompileBlock(Compiler, Node->Right))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }

        if (!SbAppendFormat(&Compiler->Text, ".L_loop_continue_%u:\n", ContinueLabel) || !CompileLValueAddress(Compiler, CounterExpr) || !SbAppend(&Compiler->Text, "    mov rcx, rax\n    mov rax, qword ptr [rcx]\n") || !SbAppendFormat(&Compiler->Text, "    %s rax, %lld\n    mov qword ptr [rcx], rax\n    jmp .L_loop_%u\n.L_loop_end_%u:\n", Step > 0 ? "add" : "sub", (long long)(Step > 0 ? Step : -Step), StartLabel, EndLabel))
        {
            Compiler->LoopDepth--;
            return FALSE;
        }

        Compiler->LoopDepth--;
        return TRUE;
    }

    if (!CompileBlock(Compiler, Node->Right))
    {
        return FALSE;
    }

    return SbAppendFormat(&Compiler->Text, "    jmp .L_loop_%u\n.L_loop_end_%u:\n", StartLabel, EndLabel);
}

STATIC BOOLEAN CompileStatement(COMPILER *Compiler, AST_NODE *Node)
{
    if (Node == NULL || Compiler->HadError)
    {
        return FALSE;
    }

    switch (Node->Type)
    {
    case AST_NODE_SET:
    case AST_NODE_CONST:
        return CompileDeclaration(Compiler, Node);
    case AST_NODE_EXPR_STMT:
        return CompileExpression(Compiler, Node->Left);
    case AST_NODE_IF:
        return CompileIf(Compiler, Node);
    case AST_NODE_LOOP:
        return CompileLoop(Compiler, Node);
    case AST_NODE_QUIT:
        return SbAppendFormat(&Compiler->Text, "    xor eax, eax\n    jmp .L_return_%u\n", Compiler->ReturnLabel);
    case AST_NODE_RETURN:
        if (Node->Left != NULL)
        {
            if (!CompileExpression(Compiler, Node->Left))
            {
                return FALSE;
            }
        }
        else if (!SbAppend(&Compiler->Text, "    xor eax, eax\n"))
        {
            return FALSE;
        }
        return SbAppendFormat(&Compiler->Text, "    jmp .L_return_%u\n", Compiler->ReturnLabel);
    case AST_NODE_STOP:
        if (Compiler->LoopDepth == 0)
        {
            CompilerError(Compiler, Node->Token, "stop outside loop");
            return FALSE;
        }
        return SbAppendFormat(&Compiler->Text, "    jmp .L_loop_end_%u\n", Compiler->LoopBreakLabels[Compiler->LoopDepth - 1]);
    case AST_NODE_RESUME:
        if (Compiler->LoopDepth == 0)
        {
            CompilerError(Compiler, Node->Token, "resume outside loop");
            return FALSE;
        }
        return SbAppendFormat(&Compiler->Text, "    jmp %s%u\n", ".L_loop_continue_", Compiler->LoopContinueLabels[Compiler->LoopDepth - 1]);
    case AST_NODE_TYPE_DECL:
        return TRUE;
    case AST_NODE_FUNCTION:
        return TRUE;
    default:
        CompilerError(Compiler, Node->Token, "statement is not supported by native compiler yet");
        return FALSE;
    }
}

STATIC VOID FreeSymbolList(COMPILER_SYMBOL *Symbol)
{
    while (Symbol != NULL)
    {
        COMPILER_SYMBOL *Next = Symbol->Next;
        free(Symbol);
        Symbol = Next;
    }
}

STATIC COMPILER_SYMBOL *CloneSymbolList(COMPILER *Compiler, COMPILER_SYMBOL *Symbols)
{
    COMPILER_SYMBOL *Head;
    COMPILER_SYMBOL *Tail;

    Head = NULL;
    Tail = NULL;
    while (Symbols != NULL)
    {
        COMPILER_SYMBOL *Copy;

        if (!Symbols->IsGlobal && !Symbols->IsImmediate)
        {
            Symbols = Symbols->Next;
            continue;
        }

        Copy = (COMPILER_SYMBOL *)calloc(1, sizeof(COMPILER_SYMBOL));
        if (Copy == NULL)
        {
            CompilerError(Compiler, (TOKEN){0}, "out of memory");
            FreeSymbolList(Head);
            return NULL;
        }

        *Copy = *Symbols;
        Copy->Next = NULL;
        if (Tail == NULL)
        {
            Head = Copy;
        }
        else
        {
            Tail->Next = Copy;
        }
        Tail = Copy;
        Symbols = Symbols->Next;
    }

    return Head;
}

STATIC COMPILER_VALUE_KIND ParamKind(COMPILER *Compiler, AST_NODE *Param)
{
    if (Param == NULL)
    {
        return COMPILER_VALUE_INT;
    }
    if ((Param->Flags & AST_NODE_FLAG_POINTER_DECL) != 0)
    {
        return COMPILER_VALUE_POINTER;
    }
    if ((Param->Flags & AST_NODE_FLAG_ARRAY_PARAM) != 0)
    {
        return COMPILER_VALUE_ARRAY;
    }
    return TypeNodeKind(Compiler, Param->Left);
}

STATIC BOOLEAN CompileFunctionDefinition(COMPILER *Compiler, AST_NODE *Function)
{
    COMPILER_SYMBOL *SavedSymbols;
    UINT32           SavedLocalBytes;
    UINT32           SavedReturnLabel;
    UINT32           SavedLoopDepth;
    UINT32           StackBytes;
    UINT32           Index;

    SavedSymbols    = Compiler->Symbols;
    SavedLocalBytes = Compiler->LocalBytes;
    SavedReturnLabel = Compiler->ReturnLabel;
    SavedLoopDepth  = Compiler->LoopDepth;

    Compiler->Symbols    = CloneSymbolList(Compiler, SavedSymbols);
    Compiler->LocalBytes = 0;
    Compiler->LoopDepth  = 0;
    Compiler->ReturnLabel = NewLabel(Compiler);
    if (Compiler->HadError)
    {
        Compiler->Symbols = SavedSymbols;
        Compiler->LocalBytes = SavedLocalBytes;
        Compiler->ReturnLabel = SavedReturnLabel;
        Compiler->LoopDepth = SavedLoopDepth;
        return FALSE;
    }

    for (Index = 0; Index < Function->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE *Param = Function->Children[Index];
        AddSymbolTyped(
            Compiler,
            Param->Token,
            ParamKind(Compiler, Param),
            FALSE,
            Param->Left != NULL && Param->Left->Type == AST_NODE_IDENTIFIER ? Param->Left->Token.value : NULL,
            Param->Left != NULL && Param->Left->Type == AST_NODE_IDENTIFIER ? Param->Left->Token.ValueLen : 0
        );
    }
    CollectLocals(Compiler, Function->Right);
    if (Compiler->HadError)
    {
        FreeSymbolList(Compiler->Symbols);
        Compiler->Symbols = SavedSymbols;
        Compiler->LocalBytes = SavedLocalBytes;
        Compiler->ReturnLabel = SavedReturnLabel;
        Compiler->LoopDepth = SavedLoopDepth;
        return FALSE;
    }

    StackBytes = (Compiler->LocalBytes + 15u) & ~15u;
    if (Compiler->Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        StackBytes += 32u;
    }
    if (!SbAppendFormat(&Compiler->Text, "nfn_%.*s:\n    push rbp\n    mov rbp, rsp\n", (INT32)Function->Token.ValueLen, Function->Token.value) || (StackBytes > 0 && !SbAppendFormat(&Compiler->Text, "    sub rsp, %u\n", StackBytes)))
    {
        FreeSymbolList(Compiler->Symbols);
        Compiler->Symbols = SavedSymbols;
        Compiler->LocalBytes = SavedLocalBytes;
        Compiler->ReturnLabel = SavedReturnLabel;
        Compiler->LoopDepth = SavedLoopDepth;
        return FALSE;
    }

    for (Index = 0; Index < Function->ChildCount; Index++)
    {
        AST_NODE        *Param;
        COMPILER_SYMBOL *Symbol;
        CONST CHAR8     *Register;

        Param    = Function->Children[Index];
        Symbol   = FindSymbol(Compiler, Param->Token);
        Register = CompilerArgRegister(Compiler, Index);
        if (Symbol == NULL || Register == NULL || !SbAppendFormat(&Compiler->Text, "    mov qword ptr [rbp - %d], %s\n", Symbol->Offset, Register))
        {
            CompilerError(Compiler, Param->Token, "too many function parameters");
            FreeSymbolList(Compiler->Symbols);
            Compiler->Symbols = SavedSymbols;
            Compiler->LocalBytes = SavedLocalBytes;
            Compiler->ReturnLabel = SavedReturnLabel;
            Compiler->LoopDepth = SavedLoopDepth;
            return FALSE;
        }
    }

    if (!CompileBlock(Compiler, Function->Right) || !SbAppendFormat(&Compiler->Text, "    xor eax, eax\n.L_return_%u:\n    leave\n    ret\n", Compiler->ReturnLabel))
    {
        FreeSymbolList(Compiler->Symbols);
        Compiler->Symbols = SavedSymbols;
        Compiler->LocalBytes = SavedLocalBytes;
        Compiler->ReturnLabel = SavedReturnLabel;
        Compiler->LoopDepth = SavedLoopDepth;
        return FALSE;
    }

    FreeSymbolList(Compiler->Symbols);
    Compiler->Symbols = SavedSymbols;
    Compiler->LocalBytes = SavedLocalBytes;
    Compiler->ReturnLabel = SavedReturnLabel;
    Compiler->LoopDepth = SavedLoopDepth;
    return TRUE;
}

STATIC BOOLEAN CompileFunctions(COMPILER *Compiler)
{
    UINT32 Index;

    for (Index = 0; Index < Compiler->Program->ChildCount && !Compiler->HadError; Index++)
    {
        AST_NODE *Node = Compiler->Program->Children[Index];
        if (Node != NULL && Node->Type == AST_NODE_FUNCTION && !CompileFunctionDefinition(Compiler, Node))
        {
            return FALSE;
        }
    }

    return TRUE;
}

STATIC BOOLEAN AppendLinuxRuntimeHelpers(COMPILER *Compiler)
{
    return SbAppend(&Compiler->Text,
        "nrt_argc:\n"
        "    mov rax, qword ptr [rip + .N_argc]\n"
        "    ret\n"
        "nrt_arg:\n"
        "    cmp rdi, 0\n"
        "    jl .L_nrt_arg_empty\n"
        "    cmp rdi, qword ptr [rip + .N_argc]\n"
        "    jge .L_nrt_arg_empty\n"
        "    mov rax, qword ptr [rip + .N_argv]\n"
        "    mov rax, qword ptr [rax + rdi * 8]\n"
        "    ret\n"
        ".L_nrt_arg_empty:\n"
        "    lea rax, [rip + .LC_empty]\n"
        "    ret\n"
        "nrt_array_new:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 16\n"
        "    mov qword ptr [rbp - 8], rdi\n"
        "    add rdi, 1\n"
        "    mov rsi, 8\n"
        "    call calloc\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_array_new_done\n"
        "    mov rcx, qword ptr [rbp - 8]\n"
        "    mov qword ptr [rax], rcx\n"
        ".L_nrt_array_new_done:\n"
        "    leave\n"
        "    ret\n"
        "nrt_struct_new:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 16\n"
        "    mov rsi, 8\n"
        "    call calloc\n"
        "    leave\n"
        "    ret\n"
        "nrt_print_array:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 32\n"
        "    mov qword ptr [rbp - 8], rdi\n"
        "    xor rcx, rcx\n"
        "    mov qword ptr [rbp - 16], rcx\n"
        "    lea rsi, [rip + .LC_arr_open]\n"
        "    lea rdi, [rip + .LC_fmt_str]\n"
        "    xor eax, eax\n"
        "    call printf\n"
        ".L_nrt_print_array_loop:\n"
        "    mov rdx, qword ptr [rbp - 8]\n"
        "    mov rcx, qword ptr [rbp - 16]\n"
        "    cmp rcx, qword ptr [rdx]\n"
        "    jge .L_nrt_print_array_done\n"
        "    cmp rcx, 0\n"
        "    je .L_nrt_print_array_value\n"
        "    lea rsi, [rip + .LC_arr_comma]\n"
        "    lea rdi, [rip + .LC_fmt_str]\n"
        "    xor eax, eax\n"
        "    call printf\n"
        ".L_nrt_print_array_value:\n"
        "    mov rdx, qword ptr [rbp - 8]\n"
        "    mov rcx, qword ptr [rbp - 16]\n"
        "    mov rsi, qword ptr [rdx + 8 + rcx * 8]\n"
        "    lea rdi, [rip + .LC_fmt_int]\n"
        "    xor eax, eax\n"
        "    call printf\n"
        "    add qword ptr [rbp - 16], 1\n"
        "    jmp .L_nrt_print_array_loop\n"
        ".L_nrt_print_array_done:\n"
        "    lea rsi, [rip + .LC_arr_close]\n"
        "    lea rdi, [rip + .LC_fmt_str]\n"
        "    xor eax, eax\n"
        "    call printf\n"
        "    leave\n"
        "    ret\n"
        "nrt_read_int:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 1040\n"
        "    lea rdi, [rbp - 1024]\n"
        "    mov rsi, 1024\n"
        "    mov rdx, qword ptr [rip + stdin]\n"
        "    call fgets\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_read_int_fail\n"
        "    lea rdi, [rbp - 1024]\n"
        "    xor rsi, rsi\n"
        "    mov rdx, 10\n"
        "    call strtoll\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_read_int_fail:\n"
        "    xor rax, rax\n"
        "    leave\n"
        "    ret\n"
        "nrt_read_string:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 16\n"
        "    mov rdi, 1024\n"
        "    call malloc\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_read_string_fail\n"
        "    mov qword ptr [rbp - 8], rax\n"
        "    mov rdi, rax\n"
        "    mov rsi, 1024\n"
        "    mov rdx, qword ptr [rip + stdin]\n"
        "    call fgets\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_read_string_fail\n"
        "    mov rdi, qword ptr [rbp - 8]\n"
        "    call strlen\n"
        "    mov rcx, rax\n"
        ".L_nrt_read_string_trim:\n"
        "    cmp rcx, 0\n"
        "    je .L_nrt_read_string_done\n"
        "    mov rdx, qword ptr [rbp - 8]\n"
        "    mov al, byte ptr [rdx + rcx - 1]\n"
        "    cmp al, 10\n"
        "    je .L_nrt_read_string_cut\n"
        "    cmp al, 13\n"
        "    jne .L_nrt_read_string_done\n"
        ".L_nrt_read_string_cut:\n"
        "    dec rcx\n"
        "    mov rdx, qword ptr [rbp - 8]\n"
        "    mov byte ptr [rdx + rcx], 0\n"
        "    jmp .L_nrt_read_string_trim\n"
        ".L_nrt_read_string_done:\n"
        "    mov rax, qword ptr [rbp - 8]\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_read_string_fail:\n"
        "    lea rax, [rip + .LC_empty]\n"
        "    leave\n"
        "    ret\n"
        "nrt_readfile:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 48\n"
        "    mov qword ptr [rbp - 8], rdi\n"
        "    lea rsi, [rip + .LC_mode_rb]\n"
        "    call fopen\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_readfile_fail\n"
        "    mov qword ptr [rbp - 16], rax\n"
        "    mov rdi, rax\n"
        "    xor rsi, rsi\n"
        "    mov rdx, 2\n"
        "    call fseek\n"
        "    mov rdi, qword ptr [rbp - 16]\n"
        "    call ftell\n"
        "    mov qword ptr [rbp - 24], rax\n"
        "    mov rdi, qword ptr [rbp - 16]\n"
        "    xor rsi, rsi\n"
        "    xor rdx, rdx\n"
        "    call fseek\n"
        "    mov rdi, qword ptr [rbp - 24]\n"
        "    add rdi, 1\n"
        "    call malloc\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_readfile_close_fail\n"
        "    mov qword ptr [rbp - 32], rax\n"
        "    mov rdi, rax\n"
        "    mov rsi, 1\n"
        "    mov rdx, qword ptr [rbp - 24]\n"
        "    mov rcx, qword ptr [rbp - 16]\n"
        "    call fread\n"
        "    mov rdi, qword ptr [rbp - 16]\n"
        "    call fclose\n"
        "    mov rax, qword ptr [rbp - 32]\n"
        "    mov rcx, qword ptr [rbp - 24]\n"
        "    mov byte ptr [rax + rcx], 0\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_readfile_close_fail:\n"
        "    mov rdi, qword ptr [rbp - 16]\n"
        "    call fclose\n"
        ".L_nrt_readfile_fail:\n"
        "    lea rax, [rip + .LC_empty]\n"
        "    leave\n"
        "    ret\n"
        "nrt_writefile:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 32\n"
        "    mov qword ptr [rbp - 8], rsi\n"
        "    mov rsi, rdx\n"
        "    call fopen\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_writefile_fail\n"
        "    mov qword ptr [rbp - 16], rax\n"
        "    mov rdi, qword ptr [rbp - 8]\n"
        "    call strlen\n"
        "    mov rdi, qword ptr [rbp - 8]\n"
        "    mov rsi, 1\n"
        "    mov rdx, rax\n"
        "    mov rcx, qword ptr [rbp - 16]\n"
        "    call fwrite\n"
        "    mov rdi, qword ptr [rbp - 16]\n"
        "    call fclose\n"
        "    mov rax, 1\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_writefile_fail:\n"
        "    xor rax, rax\n"
        "    leave\n"
        "    ret\n"
        "nrt_exists:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 16\n"
        "    lea rsi, [rip + .LC_mode_rb]\n"
        "    call fopen\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_exists_false\n"
        "    mov rdi, rax\n"
        "    call fclose\n"
        "    mov rax, 1\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_exists_false:\n"
        "    xor rax, rax\n"
        "    leave\n"
        "    ret\n"
        "nrt_substr:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 48\n"
        "    mov qword ptr [rbp - 8], rdi\n"
        "    mov qword ptr [rbp - 16], rsi\n"
        "    mov qword ptr [rbp - 24], rdx\n"
        "    mov rdi, rdx\n"
        "    add rdi, 1\n"
        "    call malloc\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_substr_fail\n"
        "    mov qword ptr [rbp - 32], rax\n"
        "    mov rdi, rax\n"
        "    mov rsi, qword ptr [rbp - 8]\n"
        "    add rsi, qword ptr [rbp - 16]\n"
        "    mov rdx, qword ptr [rbp - 24]\n"
        "    call memcpy\n"
        "    mov rcx, qword ptr [rbp - 24]\n"
        "    mov byte ptr [rax + rcx], 0\n"
        "    leave\n"
        "    ret\n"
        ".L_nrt_substr_fail:\n"
        "    lea rax, [rip + .LC_empty]\n"
        "    leave\n"
        "    ret\n");
}

STATIC BOOLEAN AppendWindowsRuntimeHelpers(COMPILER *Compiler)
{
    return SbAppend(&Compiler->Text,
        "nrt_argc:\n"
        "    mov rax, qword ptr [rip + .N_argc]\n"
        "    ret\n"
        "nrt_arg:\n"
        "    cmp rcx, 0\n"
        "    jl .L_nrt_arg_empty\n"
        "    cmp rcx, qword ptr [rip + .N_argc]\n"
        "    jge .L_nrt_arg_empty\n"
        "    mov rax, qword ptr [rip + .N_argv]\n"
        "    mov rax, qword ptr [rax + rcx * 8]\n"
        "    ret\n"
        ".L_nrt_arg_empty:\n"
        "    lea rax, [rip + .LC_empty]\n"
        "    ret\n"
        "nrt_array_new:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 48\n"
        "    mov qword ptr [rbp - 8], rcx\n"
        "    add rcx, 1\n"
        "    mov rdx, 8\n"
        "    call calloc\n"
        "    cmp rax, 0\n"
        "    je .L_nrt_array_new_done\n"
        "    mov r8, qword ptr [rbp - 8]\n"
        "    mov qword ptr [rax], r8\n"
        ".L_nrt_array_new_done:\n"
        "    leave\n"
        "    ret\n"
        "nrt_print_array:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 48\n"
        "    mov qword ptr [rbp - 8], rcx\n"
        "    xor r8, r8\n"
        "    mov qword ptr [rbp - 16], r8\n"
        "    lea rcx, [rip + .LC_fmt_str]\n"
        "    lea rdx, [rip + .LC_arr_open]\n"
        "    call printf\n"
        ".L_nrt_print_array_loop:\n"
        "    mov rdx, qword ptr [rbp - 8]\n"
        "    mov r8, qword ptr [rbp - 16]\n"
        "    cmp r8, qword ptr [rdx]\n"
        "    jge .L_nrt_print_array_done\n"
        "    cmp r8, 0\n"
        "    je .L_nrt_print_array_value\n"
        "    lea rcx, [rip + .LC_fmt_str]\n"
        "    lea rdx, [rip + .LC_arr_comma]\n"
        "    call printf\n"
        ".L_nrt_print_array_value:\n"
        "    mov r9, qword ptr [rbp - 8]\n"
        "    mov r8, qword ptr [rbp - 16]\n"
        "    mov rdx, qword ptr [r9 + 8 + r8 * 8]\n"
        "    lea rcx, [rip + .LC_fmt_int]\n"
        "    call printf\n"
        "    add qword ptr [rbp - 16], 1\n"
        "    jmp .L_nrt_print_array_loop\n"
        ".L_nrt_print_array_done:\n"
        "    lea rcx, [rip + .LC_fmt_str]\n"
        "    lea rdx, [rip + .LC_arr_close]\n"
        "    call printf\n"
        "    leave\n"
        "    ret\n");
}

STATIC VOID FreeCompiler(COMPILER *Compiler)
{
    FreeSymbolList(Compiler->Symbols);

    free(Compiler->Rodata.Data);
    free(Compiler->Text.Data);
}

BOOLEAN CompilerEmitAssembly(AST_NODE *Program, CONST CHAR8 *SourceCode, CONST CHAR8 *OutputPath, COMPILER_TARGET Target)
{
    COMPILER Compiler;
    FILE    *File;
    UINT32   StackBytes;
    UINT32   TotalStackBytes;

    memset(&Compiler, 0, sizeof(Compiler));
    Compiler.SourceCode = SourceCode;
    Compiler.Target     = Target;
    Compiler.Program    = Program;
    if (Program == NULL || OutputPath == NULL)
    {
        return FALSE;
    }

    if (!SbAppend(&Compiler.Rodata, Target == COMPILER_TARGET_WINDOWS_X86_64 ? ".section .rdata,\"dr\"\n.LC_fmt_int:\n    .asciz \"%lld\"\n.LC_fmt_char:\n    .asciz \"%c\"\n.LC_fmt_str:\n    .asciz \"%s\"\n.LC_true:\n    .asciz \"TRUE\"\n.LC_false:\n    .asciz \"FALSE\"\n.LC_empty:\n    .asciz \"\"\n.LC_mode_rb:\n    .asciz \"rb\"\n.LC_mode_wb:\n    .asciz \"wb\"\n.LC_mode_ab:\n    .asciz \"ab\"\n.LC_arr_open:\n    .asciz \"[\"\n.LC_arr_comma:\n    .asciz \", \"\n.LC_arr_close:\n    .asciz \"]\"\n.section .data\n.N_argc:\n    .quad 0\n.N_argv:\n    .quad 0\n" : ".section .rodata\n.LC_fmt_int:\n    .asciz \"%lld\"\n.LC_fmt_char:\n    .asciz \"%c\"\n.LC_fmt_str:\n    .asciz \"%s\"\n.LC_true:\n    .asciz \"TRUE\"\n.LC_false:\n    .asciz \"FALSE\"\n.LC_empty:\n    .asciz \"\"\n.LC_mode_rb:\n    .asciz \"rb\"\n.LC_mode_wb:\n    .asciz \"wb\"\n.LC_mode_ab:\n    .asciz \"ab\"\n.LC_arr_open:\n    .asciz \"[\"\n.LC_arr_comma:\n    .asciz \", \"\n.LC_arr_close:\n    .asciz \"]\"\n.section .data\n.N_argc:\n    .quad 0\n.N_argv:\n    .quad 0\n"))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    CollectEnumConstants(&Compiler, Program);
    CollectGlobals(&Compiler, Program);
    CollectMainLocals(&Compiler, Program);
    if (Compiler.HadError)
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    Compiler.ReturnLabel = NewLabel(&Compiler);
    StackBytes      = (Compiler.LocalBytes + 15u) & ~15u;
    TotalStackBytes = Target == COMPILER_TARGET_WINDOWS_X86_64 ? StackBytes + 32u : StackBytes;
    if (!SbAppend(&Compiler.Text, ".intel_syntax noprefix\n.extern printf\n.extern strlen\n.extern fopen\n.extern fseek\n.extern ftell\n.extern fread\n.extern fwrite\n.extern fclose\n.extern malloc\n.extern calloc\n.extern memcpy\n.extern fgets\n.extern strtoll\n.extern stdin\n.global main\n.section .text\nmain:\n    push rbp\n    mov rbp, rsp\n") ||
        !SbAppend(&Compiler.Text, Target == COMPILER_TARGET_WINDOWS_X86_64 ? "    sub rcx, 1\n    add rdx, 8\n    mov qword ptr [rip + .N_argc], rcx\n    mov qword ptr [rip + .N_argv], rdx\n" : "    sub rdi, 1\n    add rsi, 8\n    mov qword ptr [rip + .N_argc], rdi\n    mov qword ptr [rip + .N_argv], rsi\n") ||
        (TotalStackBytes > 0 && !SbAppendFormat(&Compiler.Text, "    sub rsp, %u\n", TotalStackBytes)))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    if (!CompileBlock(&Compiler, Program))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    if (!SbAppendFormat(&Compiler.Text, "    xor eax, eax\n.L_return_%u:\n    leave\n    ret\n", Compiler.ReturnLabel))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    if (!CompileFunctions(&Compiler))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    if (Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        if (!AppendWindowsRuntimeHelpers(&Compiler))
        {
            FreeCompiler(&Compiler);
            return FALSE;
        }
    }
    else if (!AppendLinuxRuntimeHelpers(&Compiler))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    if (Target != COMPILER_TARGET_WINDOWS_X86_64 && !SbAppend(&Compiler.Text, ".section .note.GNU-stack,\"\",@progbits\n"))
    {
        FreeCompiler(&Compiler);
        return FALSE;
    }

    File = fopen(OutputPath, "wb");
    if (File == NULL)
    {
        fprintf(stderr, "nlang: failed to open output file: %s\n", OutputPath);
        FreeCompiler(&Compiler);
        return FALSE;
    }

    fwrite(Compiler.Rodata.Data, 1, Compiler.Rodata.Len, File);
    fwrite("\n", 1, 1, File);
    fwrite(Compiler.Text.Data, 1, Compiler.Text.Len, File);
    fclose(File);

    FreeCompiler(&Compiler);
    return TRUE;
}

STATIC BOOLEAN PathExists(CONST CHAR8 *Path)
{
    FILE *File;

    File = fopen(Path, "rb");
    if (File == NULL)
    {
        return FALSE;
    }

    fclose(File);
    return TRUE;
}

STATIC CONST CHAR8 *FindExistingPath(CONST CHAR8 **Paths)
{
    UINT32 Index;

    for (Index = 0; Paths[Index] != NULL; Index++)
    {
        if (PathExists(Paths[Index]))
        {
            return Paths[Index];
        }
    }

    return NULL;
}

STATIC BOOLEAN LinkLinuxElf(CONST CHAR8 *AsmPath, CONST CHAR8 *ObjPath, CONST CHAR8 *OutputPath)
{
    STATIC CONST CHAR8 *Crt1Paths[] = {
        "/usr/lib/x86_64-linux-gnu/crt1.o",
        "/lib/x86_64-linux-gnu/crt1.o",
        "/usr/lib64/crt1.o",
        NULL
    };
    STATIC CONST CHAR8 *CrtiPaths[] = {
        "/usr/lib/x86_64-linux-gnu/crti.o",
        "/lib/x86_64-linux-gnu/crti.o",
        "/usr/lib64/crti.o",
        NULL
    };
    STATIC CONST CHAR8 *CrtnPaths[] = {
        "/usr/lib/x86_64-linux-gnu/crtn.o",
        "/lib/x86_64-linux-gnu/crtn.o",
        "/usr/lib64/crtn.o",
        NULL
    };
    STATIC CONST CHAR8 *LdSoPaths[] = {
        "/lib64/ld-linux-x86-64.so.2",
        "/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2",
        NULL
    };

    CONST CHAR8 *Crt1;
    CONST CHAR8 *Crti;
    CONST CHAR8 *Crtn;
    CONST CHAR8 *LdSo;
    CHAR8        Command[8192];
    INT32        Status;

    Crt1 = FindExistingPath(Crt1Paths);
    Crti = FindExistingPath(CrtiPaths);
    Crtn = FindExistingPath(CrtnPaths);
    LdSo = FindExistingPath(LdSoPaths);
    if (Crt1 == NULL || Crti == NULL || Crtn == NULL || LdSo == NULL)
    {
        fprintf(stderr, "nlang: native ELF link needs glibc startup objects and dynamic loader\n");
        return FALSE;
    }

    snprintf(Command, sizeof(Command), "as --64 -o \"%s\" \"%s\"", ObjPath, AsmPath);
    Status = system(Command);
    if (Status != 0)
    {
        fprintf(stderr, "nlang: native assemble failed\n");
        return FALSE;
    }

    snprintf(
        Command,
        sizeof(Command),
        "ld -o \"%s\" "
        "\"%s\" "
        "\"%s\" "
        "\"%s\" "
        "-lc "
        "\"%s\" "
        "-dynamic-linker \"%s\" "
        "-L/lib/x86_64-linux-gnu "
        "-L/usr/lib/x86_64-linux-gnu "
        "-L/lib64 "
        "-L/usr/lib64",
        OutputPath,
        Crt1,
        Crti,
        ObjPath,
        Crtn,
        LdSo
    );

    return system(Command) == 0;
}

STATIC BOOLEAN LinkWindowsPe(CONST CHAR8 *AsmPath, CONST CHAR8 *ObjPath, CONST CHAR8 *OutputPath)
{
    STATIC CONST CHAR8 *Crt2Paths[] = {
        "/usr/x86_64-w64-mingw32/lib/crt2.o",
        NULL
    };
    STATIC CONST CHAR8 *CrtBeginPaths[] = {
        "/usr/x86_64-w64-mingw32/lib/crtbegin.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/13-posix/crtbegin.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/13-win32/crtbegin.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/12-posix/crtbegin.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/12-win32/crtbegin.o",
        NULL
    };
    STATIC CONST CHAR8 *CrtEndPaths[] = {
        "/usr/x86_64-w64-mingw32/lib/crtend.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/13-posix/crtend.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/13-win32/crtend.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/12-posix/crtend.o",
        "/usr/lib/gcc/x86_64-w64-mingw32/12-win32/crtend.o",
        NULL
    };

    CONST CHAR8 *Crt2;
    CONST CHAR8 *CrtBegin;
    CONST CHAR8 *CrtEnd;
    CHAR8        Command[8192];
    INT32        Status;

    Crt2     = FindExistingPath(Crt2Paths);
    CrtBegin = FindExistingPath(CrtBeginPaths);
    CrtEnd   = FindExistingPath(CrtEndPaths);
    if (Crt2 == NULL || CrtBegin == NULL || CrtEnd == NULL)
    {
        fprintf(stderr, "nlang: native PE link needs MinGW-w64 startup objects\n");
        return FALSE;
    }

    snprintf(Command, sizeof(Command), "x86_64-w64-mingw32-as -o \"%s\" \"%s\"", ObjPath, AsmPath);
    Status = system(Command);
    if (Status != 0)
    {
        fprintf(stderr, "nlang: native PE assemble failed\n");
        return FALSE;
    }

    snprintf(
        Command,
        sizeof(Command),
        "x86_64-w64-mingw32-ld -o \"%s\" "
        "\"%s\" "
        "\"%s\" "
        "\"%s\" "
        "-L/usr/x86_64-w64-mingw32/lib "
        "-L/usr/lib/gcc/x86_64-w64-mingw32/13-posix "
        "-L/usr/lib/gcc/x86_64-w64-mingw32/13-win32 "
        "-L/usr/lib/gcc/x86_64-w64-mingw32/12-posix "
        "-L/usr/lib/gcc/x86_64-w64-mingw32/12-win32 "
        "-lmingw32 -lgcc -lgcc_eh -lmoldname -lmingwex -lmsvcrt -lkernel32 "
        "\"%s\"",
        OutputPath,
        Crt2,
        CrtBegin,
        ObjPath,
        CrtEnd
    );

    return system(Command) == 0;
}

BOOLEAN CompilerCompileExecutable(AST_NODE *Program, CONST CHAR8 *SourceCode, CONST CHAR8 *OutputPath, COMPILER_TARGET Target)
{
    CHAR8 AsmPath[4096];
    CHAR8 ObjPath[4096];
    INT32 Status;

    if (OutputPath == NULL)
    {
        return FALSE;
    }

    snprintf(AsmPath, sizeof(AsmPath), "%s.s", OutputPath);
    if (!CompilerEmitAssembly(Program, SourceCode, AsmPath, Target))
    {
        return FALSE;
    }
    snprintf(ObjPath, sizeof(ObjPath), "%s.o", OutputPath);

    if (Target == COMPILER_TARGET_WINDOWS_X86_64)
    {
        Status = LinkWindowsPe(AsmPath, ObjPath, OutputPath) ? 0 : 1;
        remove(ObjPath);
    }
    else
    {
        Status = LinkLinuxElf(AsmPath, ObjPath, OutputPath) ? 0 : 1;
        remove(ObjPath);
    }

    if (Status != 0)
    {
        fprintf(stderr, "nlang: native link failed\n");
        return FALSE;
    }

    remove(AsmPath);
    return TRUE;
}
