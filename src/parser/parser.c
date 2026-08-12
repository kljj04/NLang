// parser.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <parser.h>

typedef struct PARSER_TYPE_NAME
{
    CONST CHAR8             *Name;
    UINT32                   NameLen;
    struct PARSER_TYPE_NAME *Next;
} PARSER_TYPE_NAME;

STATIC VOID ParserNextToken(PARSER *Parser)
{
    Parser->CurrentToken = Parser->PeekToken;
    Parser->PeekToken    = LexerNextToken(Parser->Lexer);
}

STATIC BOOLEAN ParserCurrentIs(CONST PARSER *Parser, TOKEN_TYPES Type) { return Parser->CurrentToken.type == Type; }

STATIC BOOLEAN ParserPeekIs(CONST PARSER *Parser, TOKEN_TYPES Type) { return Parser->PeekToken.type == Type; }

STATIC BOOLEAN ParserTokenEquals(TOKEN Token, CONST CHAR8 *Text)
{
    UINT32 Len;

    Len = (UINT32)strlen(Text);
    return Token.ValueLen == Len && Token.value != NULL && strncmp(Token.value, Text, Len) == 0;
}

STATIC BOOLEAN ParserTokenIsBuiltinTypeName(TOKEN Token) { return ParserTokenEquals(Token, "int") || ParserTokenEquals(Token, "integer") || ParserTokenEquals(Token, "float") || ParserTokenEquals(Token, "double") || ParserTokenEquals(Token, "char") || ParserTokenEquals(Token, "string") || ParserTokenEquals(Token, "bool") || ParserTokenEquals(Token, "boolean"); }

STATIC BOOLEAN ParserIsKnownTypeName(CONST PARSER *Parser, TOKEN Token)
{
    PARSER_TYPE_NAME *TypeName;

    if (Token.type != TOKEN_IDENTIFIER)
    {
        return FALSE;
    }

    if (ParserTokenIsBuiltinTypeName(Token))
    {
        return TRUE;
    }

    TypeName = (PARSER_TYPE_NAME *)Parser->TypeNames;
    while (TypeName != NULL)
    {
        if (TypeName->NameLen == Token.ValueLen && Token.value != NULL && strncmp(TypeName->Name, Token.value, Token.ValueLen) == 0)
        {
            return TRUE;
        }
        TypeName = TypeName->Next;
    }

    return FALSE;
}

STATIC VOID ParserRegisterTypeName(PARSER *Parser, TOKEN Token)
{
    PARSER_TYPE_NAME *TypeName;

    if (ParserIsKnownTypeName(Parser, Token))
    {
        return;
    }

    TypeName = (PARSER_TYPE_NAME *)calloc(1, sizeof(PARSER_TYPE_NAME));
    if (TypeName == NULL)
    {
        Parser->HadError = TRUE;
        return;
    }

    TypeName->Name    = Token.value;
    TypeName->NameLen = Token.ValueLen;
    TypeName->Next    = (PARSER_TYPE_NAME *)Parser->TypeNames;
    Parser->TypeNames = (struct PARSER_TYPE_NAME *)TypeName;
}

STATIC VOID ParserFreeTypeNames(PARSER *Parser)
{
    PARSER_TYPE_NAME *TypeName;
    PARSER_TYPE_NAME *Next;

    TypeName = (PARSER_TYPE_NAME *)Parser->TypeNames;
    while (TypeName != NULL)
    {
        Next = TypeName->Next;
        free(TypeName);
        TypeName = Next;
    }

    Parser->TypeNames = NULL;
}

STATIC VOID ParserPrintSourceLine(CONST PARSER *Parser, TOKEN Token)
{
    CONST CHAR8 *Source;
    CONST CHAR8 *LineStart;
    CONST CHAR8 *LineEnd;
    UINT32       CurrentLine;
    UINT32       CaretLen;
    UINT32       Index;

    Source = Parser == NULL || Parser->Lexer == NULL ? NULL : Parser->Lexer->source;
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
    fprintf(stderr, "\033[31m^");
    for (Index = 1; Index < CaretLen; Index++)
    {
        fputc('~', stderr);
    }
    fprintf(stderr, "\033[0m\n");
}

STATIC VOID ParserErrorAt(CONST PARSER *Parser, TOKEN Token, CONST CHAR8 *Message)
{
    PARSER *MutableParser;

    MutableParser = (PARSER *)Parser;
    if (MutableParser->PanicMode)
    {
        return;
    }

    fprintf(stderr, "nlang: \033[31merror\033[0m at line %u, col %u: parse error: %s", Token.location.line, Token.location.column, Message);
    fprintf(stderr, "\n");
    ParserPrintSourceLine(Parser, Token);
    MutableParser->HadError  = TRUE;
    MutableParser->PanicMode = TRUE;
}

STATIC BOOLEAN ParserExpectPeek(PARSER *Parser, TOKEN_TYPES Type, CONST CHAR8 *Message)
{
    TOKEN ErrorToken;

    if (ParserPeekIs(Parser, Type))
    {
        ParserNextToken(Parser);
        return TRUE;
    }

    ErrorToken = Parser->PeekToken;
    if (ErrorToken.type == TOKEN_EOF && Parser->CurrentToken.type != TOKEN_EOF)
    {
        ErrorToken = Parser->CurrentToken;
    }

    ParserErrorAt(Parser, ErrorToken, Message);
    return FALSE;
}

STATIC VOID ParserSynchronize(PARSER *Parser)
{
    if (!Parser->PanicMode)
    {
        return;
    }

    while (!ParserCurrentIs(Parser, TOKEN_EOF) && !ParserCurrentIs(Parser, TOKEN_DELIM_RBRACE))
    {
        if (ParserCurrentIs(Parser, TOKEN_DELIM_SEMICOLON))
        {
            Parser->PanicMode = FALSE;
            return;
        }

        ParserNextToken(Parser);
    }

    Parser->PanicMode = FALSE;
}

STATIC PRECEDENCE ParserTokenPrecedence(TOKEN_TYPES Type)
{
    switch (Type)
    {
    case TOKEN_OP_ASSIGN:
        return PREC_ASSIGNMENT;
    case TOKEN_OP_SWAP:
        return PREC_SWAP;
    case TOKEN_OP_OR:
        return PREC_LOGICAL_OR;
    case TOKEN_OP_AND:
        return PREC_LOGICAL_AND;
    case TOKEN_OP_EQ:
    case TOKEN_OP_NEQ:
        return PREC_EQUALITY;
    case TOKEN_OP_LT:
    case TOKEN_OP_GT:
    case TOKEN_OP_LTE:
    case TOKEN_OP_GTE:
        return PREC_RELATIONAL;
    case TOKEN_OP_BIT_OR:
        return PREC_BIT_OR;
    case TOKEN_OP_BIT_XOR:
        return PREC_BIT_XOR;
    case TOKEN_OP_BIT_AND:
        return PREC_BIT_AND;
    case TOKEN_OP_NAND:
    case TOKEN_OP_NOR:
        return PREC_BIT_NAND_NOR;
    case TOKEN_OP_LSHIFT:
    case TOKEN_OP_RSHIFT:
    case TOKEN_OP_RLSHIFT:
    case TOKEN_OP_RRSHIFT:
        return PREC_SHIFT;
    case TOKEN_OP_PLUS:
    case TOKEN_OP_MINUS:
        return PREC_TERM;
    case TOKEN_OP_STAR:
    case TOKEN_OP_SLASH:
    case TOKEN_OP_PERCENT:
        return PREC_FACTOR;
    case TOKEN_DELIM_LPAREN:
    case TOKEN_DELIM_LBRACKET:
    case TOKEN_OP_DOT:
    case TOKEN_OP_ARROW:
    case TOKEN_OP_INCREMENT:
    case TOKEN_OP_DECREMENT:
        return PREC_CALL;
    default:
        return PREC_NONE;
    }
}

STATIC AST_NODE *ParserParseStatement(PARSER *Parser);
STATIC AST_NODE *ParserParseBlock(PARSER *Parser);
STATIC AST_NODE *ParserParseExpression(PARSER *Parser, PRECEDENCE Precedence);
STATIC AST_NODE *ParserParseLoopInitializer(PARSER *Parser);
STATIC AST_NODE *ParserParseTypeExpression(PARSER *Parser);
STATIC AST_NODE *ParserParseTypedVarDecl(PARSER *Parser, AST_NODE_TYPE Type, TOKEN RootToken);

STATIC BOOLEAN ParserConsumeDeclaratorStars(PARSER *Parser)
{
    BOOLEAN SawStar;

    SawStar = FALSE;
    while (ParserPeekIs(Parser, TOKEN_OP_STAR))
    {
        ParserNextToken(Parser);
        SawStar = TRUE;
    }

    return SawStar;
}

STATIC AST_NODE *ParserCreateLeaf(PARSER *Parser, AST_NODE_TYPE Type)
{
    AST_NODE *Node;

    Node = AstCreateNode(Type, Parser->CurrentToken);
    if (Node == NULL)
    {
        ParserErrorAt(Parser, Parser->CurrentToken, "out of memory");
    }

    return Node;
}

STATIC AST_NODE *ParserParseIdentifierLikeType(PARSER *Parser)
{
    if (ParserCurrentIs(Parser, TOKEN_IDENTIFIER) || ParserCurrentIs(Parser, TOKEN_KW_SET) || ParserCurrentIs(Parser, TOKEN_KW_CONST))
    {
        return ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    }

    ParserErrorAt(Parser, Parser->CurrentToken, "expected type name");
    return NULL;
}

STATIC AST_NODE *ParserParseArrayLiteral(PARSER *Parser)
{
    AST_NODE *Node;

    Node = AstCreateNode(AST_NODE_ARRAY, Parser->CurrentToken);

    if (ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
    {
        ParserNextToken(Parser);
        return Node;
    }

    do
    {
        ParserNextToken(Parser);
        if (!AstAddChild(Node, ParserParseExpression(Parser, PREC_NONE)))
        {
            ParserErrorAt(Parser, Parser->CurrentToken, "failed to add array item");
            return Node;
        }
    } while (ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && (ParserNextToken(Parser), TRUE));

    ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after array literal");
    return Node;
}

STATIC AST_NODE *ParserParsePrefix(PARSER *Parser)
{
    AST_NODE *Node;

    switch (Parser->CurrentToken.type)
    {
    case TOKEN_IDENTIFIER:
        return ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    case TOKEN_TYPE_INTEGER:
        return ParserCreateLeaf(Parser, AST_NODE_INTEGER);
    case TOKEN_TYPE_FLOAT:
        return ParserCreateLeaf(Parser, AST_NODE_FLOAT);
    case TOKEN_TYPE_STRING:
        return ParserCreateLeaf(Parser, AST_NODE_STRING);
    case TOKEN_TYPE_CHAR:
        return ParserCreateLeaf(Parser, AST_NODE_CHAR);
    case TOKEN_KW_TRUE:
    case TOKEN_KW_FALSE:
        return ParserCreateLeaf(Parser, AST_NODE_BOOLEAN);
    case TOKEN_OP_NOT:
    case TOKEN_OP_BIT_NOT:
    case TOKEN_OP_PLUS:
    case TOKEN_OP_MINUS:
    case TOKEN_OP_STAR:
    case TOKEN_OP_BIT_AND:
        Node = ParserCreateLeaf(Parser, AST_NODE_UNARY);
        ParserNextToken(Parser);
        Node->Left = ParserParseExpression(Parser, PREC_UNARY);
        return Node;
    case TOKEN_DELIM_LPAREN:
        ParserNextToken(Parser);
        Node = ParserParseExpression(Parser, PREC_NONE);
        if (!ParserExpectPeek(Parser, TOKEN_DELIM_RPAREN, "expected ')' after expression"))
        {
            return Node;
        }
        return Node;
    case TOKEN_DELIM_LBRACKET:
        return ParserParseArrayLiteral(Parser);
    default:
        ParserErrorAt(Parser, Parser->CurrentToken, "expected expression");
        return NULL;
    }
}

STATIC AST_NODE *ParserParseCall(PARSER *Parser, AST_NODE *Callee)
{
    AST_NODE *Node;

    Node       = AstCreateNode(AST_NODE_CALL, Parser->CurrentToken);
    Node->Left = Callee;

    if (ParserPeekIs(Parser, TOKEN_DELIM_RPAREN))
    {
        ParserNextToken(Parser);
        return Node;
    }

    do
    {
        ParserNextToken(Parser);
        if (!AstAddChild(Node, ParserParseExpression(Parser, PREC_NONE)))
        {
            ParserErrorAt(Parser, Parser->CurrentToken, "failed to add call argument");
            return Node;
        }
    } while (ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && (ParserNextToken(Parser), TRUE));

    ParserExpectPeek(Parser, TOKEN_DELIM_RPAREN, "expected ',' or ')' after call argument");
    return Node;
}

STATIC AST_NODE *ParserParseIndex(PARSER *Parser, AST_NODE *Left)
{
    AST_NODE *Node;

    Node       = AstCreateNode(AST_NODE_INDEX, Parser->CurrentToken);
    Node->Left = Left;

    ParserNextToken(Parser);
    Node->Right = ParserParseExpression(Parser, PREC_NONE);
    ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after index expression");

    return Node;
}

STATIC AST_NODE *ParserParseMember(PARSER *Parser, AST_NODE *Left)
{
    AST_NODE *Node;

    Node       = AstCreateNode(AST_NODE_MEMBER, Parser->CurrentToken);
    Node->Left = Left;

    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected member name"))
    {
        return Node;
    }

    Node->Right = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    return Node;
}

STATIC AST_NODE *ParserParseInfix(PARSER *Parser, AST_NODE *Left)
{
    AST_NODE  *Node;
    TOKEN      Operator;
    PRECEDENCE Precedence;

    if (ParserCurrentIs(Parser, TOKEN_DELIM_LPAREN))
    {
        return ParserParseCall(Parser, Left);
    }

    if (ParserCurrentIs(Parser, TOKEN_DELIM_LBRACKET))
    {
        return ParserParseIndex(Parser, Left);
    }

    if (ParserCurrentIs(Parser, TOKEN_OP_DOT) || ParserCurrentIs(Parser, TOKEN_OP_ARROW))
    {
        return ParserParseMember(Parser, Left);
    }

    if (ParserCurrentIs(Parser, TOKEN_OP_INCREMENT) || ParserCurrentIs(Parser, TOKEN_OP_DECREMENT))
    {
        Node       = AstCreateNode(AST_NODE_POSTFIX, Parser->CurrentToken);
        Node->Left = Left;
        return Node;
    }

    Operator   = Parser->CurrentToken;
    Precedence = ParserTokenPrecedence(Operator.type);

    Node       = AstCreateNode(Operator.type == TOKEN_OP_ASSIGN ? AST_NODE_ASSIGN : AST_NODE_BINARY, Operator);
    Node->Left = Left;

    ParserNextToken(Parser);
    Node->Right = ParserParseExpression(Parser, Precedence);

    return Node;
}

STATIC AST_NODE *ParserParseExpression(PARSER *Parser, PRECEDENCE Precedence)
{
    AST_NODE *Left;

    Left = ParserParsePrefix(Parser);
    if (Left == NULL)
    {
        return NULL;
    }

    while (!ParserPeekIs(Parser, TOKEN_DELIM_SEMICOLON) && !ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && !ParserPeekIs(Parser, TOKEN_DELIM_RPAREN) && !ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET) && !ParserPeekIs(Parser, TOKEN_DELIM_RBRACE) && Precedence < ParserTokenPrecedence(Parser->PeekToken.type))
    {
        ParserNextToken(Parser);
        Left = ParserParseInfix(Parser, Left);
        if (Left == NULL)
        {
            return NULL;
        }
    }

    return Left;
}

STATIC AST_NODE *ParserParseVarDecl(PARSER *Parser, AST_NODE_TYPE Type)
{
    AST_NODE *Root;
    AST_NODE *Decl;
    AST_NODE *ArraySpec;

    Root = AstCreateNode(Type, Parser->CurrentToken);

    do
    {
        BOOLEAN IsPointerDecl;

        IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
        if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected variable name"))
        {
            return Root;
        }

        Decl = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
        if (IsPointerDecl)
        {
            Decl->Flags |= AST_NODE_FLAG_POINTER_DECL;
        }
        if (ParserPeekIs(Parser, TOKEN_DELIM_LBRACKET))
        {
            ParserNextToken(Parser);
            ArraySpec = AstCreateNode(AST_NODE_ARRAY, Parser->CurrentToken);

            if (!ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
            {
                ParserNextToken(Parser);
                ArraySpec->Left = ParserParseExpression(Parser, PREC_NONE);
            }

            ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after array declaration");
            Decl->Left = ArraySpec;
        }

        if (ParserPeekIs(Parser, TOKEN_OP_ASSIGN))
        {
            ParserNextToken(Parser);
            ParserNextToken(Parser);
            Decl->Right = ParserParseExpression(Parser, PREC_NONE);
        }

        AstAddChild(Root, Decl);
    } while (ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && (ParserNextToken(Parser), TRUE));

    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after declaration");
    return Root;
}

STATIC AST_NODE *ParserParseVarDeclFromCurrentName(PARSER *Parser, TOKEN SetToken, BOOLEAN IsFirstPointerDecl)
{
    AST_NODE *Root;
    AST_NODE *Decl;
    AST_NODE *ArraySpec;
    BOOLEAN   IsPointerDecl;

    Root          = AstCreateNode(AST_NODE_SET, SetToken);
    IsPointerDecl = IsFirstPointerDecl;

    while (!Parser->PanicMode)
    {
        if (!ParserCurrentIs(Parser, TOKEN_IDENTIFIER))
        {
            ParserErrorAt(Parser, Parser->CurrentToken, "expected variable name");
            return Root;
        }

        Decl = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
        if (IsPointerDecl)
        {
            Decl->Flags |= AST_NODE_FLAG_POINTER_DECL;
        }

        if (ParserPeekIs(Parser, TOKEN_DELIM_LBRACKET))
        {
            ParserNextToken(Parser);
            ArraySpec = AstCreateNode(AST_NODE_ARRAY, Parser->CurrentToken);

            if (!ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
            {
                ParserNextToken(Parser);
                ArraySpec->Left = ParserParseExpression(Parser, PREC_NONE);
            }

            ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after array declaration");
            Decl->Left = ArraySpec;
        }

        if (ParserPeekIs(Parser, TOKEN_OP_ASSIGN))
        {
            ParserNextToken(Parser);
            ParserNextToken(Parser);
            Decl->Right = ParserParseExpression(Parser, PREC_NONE);
        }

        AstAddChild(Root, Decl);
        if (!ParserPeekIs(Parser, TOKEN_DELIM_COMMA))
        {
            break;
        }

        ParserNextToken(Parser);
        IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
        if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected variable name"))
        {
            return Root;
        }
    }

    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after declaration");
    return Root;
}

STATIC AST_NODE *ParserParseTypedVarDecl(PARSER *Parser, AST_NODE_TYPE Type, TOKEN RootToken)
{
    AST_NODE *Root;
    AST_NODE *TypeNode;
    AST_NODE *Decl;
    AST_NODE *ArraySpec;
    BOOLEAN   IsPointerDecl;

    Root       = AstCreateNode(Type, RootToken);
    TypeNode   = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    Root->Left = TypeNode;

    do
    {
        IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
        if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected variable name after type"))
        {
            return Root;
        }

        Decl = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
        if (IsPointerDecl)
        {
            Decl->Flags |= AST_NODE_FLAG_POINTER_DECL;
        }

        if (ParserPeekIs(Parser, TOKEN_DELIM_LBRACKET))
        {
            ParserNextToken(Parser);
            ArraySpec = AstCreateNode(AST_NODE_ARRAY, Parser->CurrentToken);

            if (!ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
            {
                ParserNextToken(Parser);
                ArraySpec->Left = ParserParseExpression(Parser, PREC_NONE);
            }

            ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after array declaration");
            Decl->Left = ArraySpec;
        }

        if (ParserPeekIs(Parser, TOKEN_OP_ASSIGN))
        {
            ParserNextToken(Parser);
            ParserNextToken(Parser);
            Decl->Right = ParserParseExpression(Parser, PREC_NONE);
        }

        AstAddChild(Root, Decl);
        if (!ParserPeekIs(Parser, TOKEN_DELIM_COMMA))
        {
            break;
        }

        ParserNextToken(Parser);
    } while (!Parser->PanicMode);

    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after declaration");
    return Root;
}

STATIC AST_NODE *ParserParseParam(PARSER *Parser)
{
    AST_NODE *Param;
    BOOLEAN   IsPointerDecl;

    Param         = AstCreateNode(AST_NODE_PARAM, Parser->CurrentToken);
    Param->Left   = ParserParseIdentifierLikeType(Parser);

    IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected parameter name"))
    {
        return Param;
    }

    Param->Token = Parser->CurrentToken;
    if (IsPointerDecl)
    {
        Param->Flags |= AST_NODE_FLAG_POINTER_DECL;
    }

    if (ParserPeekIs(Parser, TOKEN_DELIM_LBRACKET))
    {
        ParserNextToken(Parser);
        if (ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
        {
            Param->Flags |= AST_NODE_FLAG_ARRAY_PARAM;
            ParserNextToken(Parser);
        }
        else
        {
            ParserErrorAt(Parser, Parser->PeekToken, "expected ']' after parameter array marker");
        }
    }

    return Param;
}

STATIC AST_NODE *ParserParseEnumBody(PARSER *Parser, TOKEN EnumToken)
{
    AST_NODE *Node;
    AST_NODE *Member;

    Node = AstCreateNode(AST_NODE_ENUM, EnumToken);
    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected '{' after enum"))
    {
        return Node;
    }

    if (ParserPeekIs(Parser, TOKEN_DELIM_RBRACE))
    {
        ParserNextToken(Parser);
        return Node;
    }

    while (!Parser->PanicMode)
    {
        ParserNextToken(Parser);
        if (!ParserCurrentIs(Parser, TOKEN_IDENTIFIER))
        {
            ParserErrorAt(Parser, Parser->CurrentToken, "expected enum member name");
            return Node;
        }

        Member = AstCreateNode(AST_NODE_ENUM_MEMBER, Parser->CurrentToken);
        if (ParserPeekIs(Parser, TOKEN_OP_ASSIGN))
        {
            ParserNextToken(Parser);
            ParserNextToken(Parser);
            Member->Right = ParserParseExpression(Parser, PREC_NONE);
        }

        AstAddChild(Node, Member);
        if (!ParserPeekIs(Parser, TOKEN_DELIM_COMMA))
        {
            break;
        }

        ParserNextToken(Parser);
        if (ParserPeekIs(Parser, TOKEN_DELIM_RBRACE))
        {
            break;
        }
    }

    ParserExpectPeek(Parser, TOKEN_DELIM_RBRACE, "expected '}' after enum members");
    return Node;
}

STATIC AST_NODE *ParserParseEnumType(PARSER *Parser) { return ParserParseEnumBody(Parser, Parser->CurrentToken); }

STATIC AST_NODE *ParserParseStructField(PARSER *Parser)
{
    AST_NODE *Field;
    AST_NODE *TypeNode;
    BOOLEAN   IsPointerDecl;

    Field         = AstCreateNode(AST_NODE_FIELD, Parser->CurrentToken);
    TypeNode      = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    Field->Left   = TypeNode;

    IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected field name"))
    {
        return Field;
    }

    Field->Token = Parser->CurrentToken;
    if (IsPointerDecl)
    {
        Field->Flags |= AST_NODE_FLAG_POINTER_DECL;
    }

    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after struct field");
    return Field;
}

STATIC AST_NODE *ParserParseStructBody(PARSER *Parser, TOKEN StructToken)
{
    AST_NODE *Node;

    Node = AstCreateNode(AST_NODE_STRUCT, StructToken);
    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected '{' after struct"))
    {
        return Node;
    }

    while (!ParserPeekIs(Parser, TOKEN_DELIM_RBRACE) && !ParserPeekIs(Parser, TOKEN_EOF) && !Parser->PanicMode)
    {
        ParserNextToken(Parser);
        if (!ParserCurrentIs(Parser, TOKEN_IDENTIFIER) && !ParserCurrentIs(Parser, TOKEN_KW_SET))
        {
            ParserErrorAt(Parser, Parser->CurrentToken, "expected struct field type");
            return Node;
        }

        AstAddChild(Node, ParserParseStructField(Parser));
    }

    ParserExpectPeek(Parser, TOKEN_DELIM_RBRACE, "expected '}' after struct fields");
    return Node;
}

STATIC AST_NODE *ParserParseStructType(PARSER *Parser) { return ParserParseStructBody(Parser, Parser->CurrentToken); }

STATIC AST_NODE *ParserParseTypeExpression(PARSER *Parser)
{
    switch (Parser->CurrentToken.type)
    {
    case TOKEN_KW_ENUM:
        return ParserParseEnumType(Parser);
    case TOKEN_KW_STRUCT:
        return ParserParseStructType(Parser);
    case TOKEN_IDENTIFIER:
    case TOKEN_KW_SET:
    case TOKEN_KW_CONST:
    case TOKEN_KW_TYPE:
        return ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    default:
        ParserErrorAt(Parser, Parser->CurrentToken, "expected type expression");
        return NULL;
    }
}

STATIC AST_NODE *ParserParseStructDecl(PARSER *Parser)
{
    AST_NODE *Node;
    AST_NODE *StructNode;
    TOKEN     StructToken;
    TOKEN     NameToken;

    StructToken = Parser->CurrentToken;
    Node        = AstCreateNode(AST_NODE_TYPE_DECL, StructToken);

    if (ParserPeekIs(Parser, TOKEN_IDENTIFIER))
    {
        ParserNextToken(Parser);
        NameToken   = Parser->CurrentToken;
        Node->Token = NameToken;
        Node->Left  = ParserParseStructBody(Parser, StructToken);
        ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after struct declaration");
        return Node;
    }

    StructNode = ParserParseStructBody(Parser, StructToken);
    Node->Left = StructNode;
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected struct name after struct body"))
    {
        return Node;
    }

    Node->Token = Parser->CurrentToken;
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after struct declaration");
    return Node;
}

STATIC AST_NODE *ParserParseTypeDecl(PARSER *Parser)
{
    AST_NODE *Node;
    TOKEN     TypeToken;

    TypeToken = Parser->CurrentToken;
    Node      = AstCreateNode(AST_NODE_TYPE_DECL, TypeToken);

    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected type name"))
    {
        return Node;
    }
    Node->Token = Parser->CurrentToken;
    Node->Flags |= AST_NODE_FLAG_TYPE_REGISTERED;
    ParserRegisterTypeName(Parser, Node->Token);

    if (!ParserExpectPeek(Parser, TOKEN_OP_ASSIGN, "expected '=' after type name"))
    {
        return Node;
    }

    ParserNextToken(Parser);
    Node->Left = ParserParseTypeExpression(Parser);
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after type declaration");
    return Node;
}

STATIC AST_NODE *ParserParseEnumDecl(PARSER *Parser)
{
    AST_NODE *Node;
    AST_NODE *EnumNode;
    TOKEN     EnumToken;
    TOKEN     NameToken;

    EnumToken = Parser->CurrentToken;
    Node      = AstCreateNode(AST_NODE_TYPE_DECL, EnumToken);

    if (ParserPeekIs(Parser, TOKEN_IDENTIFIER))
    {
        ParserNextToken(Parser);
        NameToken   = Parser->CurrentToken;
        Node->Token = NameToken;
        Node->Left  = ParserParseEnumBody(Parser, EnumToken);
        ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after enum declaration");
        return Node;
    }

    EnumNode   = ParserParseEnumBody(Parser, EnumToken);
    Node->Left = EnumNode;
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected enum name after enum body"))
    {
        return Node;
    }

    Node->Token = Parser->CurrentToken;
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after enum declaration");
    return Node;
}

STATIC AST_NODE *ParserParseFunction(PARSER *Parser, TOKEN SetToken)
{
    AST_NODE *Function;

    Function        = AstCreateNode(AST_NODE_FUNCTION, SetToken);
    Function->Token = Parser->CurrentToken;

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LPAREN, "expected '(' before parameters"))
    {
        return Function;
    }

    if (!ParserPeekIs(Parser, TOKEN_DELIM_RPAREN))
    {
        do
        {
            ParserNextToken(Parser);
            AstAddChild(Function, ParserParseParam(Parser));
        } while (ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && (ParserNextToken(Parser), TRUE));
    }

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_RPAREN, "expected ')' after parameters"))
    {
        return Function;
    }

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected function body"))
    {
        return Function;
    }

    Function->Right = ParserParseBlock(Parser);
    return Function;
}

STATIC AST_NODE *ParserParseSetOrFunction(PARSER *Parser)
{
    TOKEN   SetToken;
    BOOLEAN IsPointerDecl;

    SetToken      = Parser->CurrentToken;
    IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected name after set"))
    {
        return AstCreateNode(AST_NODE_SET, SetToken);
    }

    if (ParserPeekIs(Parser, TOKEN_DELIM_LPAREN))
    {
        return ParserParseFunction(Parser, SetToken);
    }

    return ParserParseVarDeclFromCurrentName(Parser, SetToken, IsPointerDecl);
}

STATIC AST_NODE *ParserParseControlKeyword(PARSER *Parser, AST_NODE_TYPE Type)
{
    AST_NODE *Node;

    Node = AstCreateNode(Type, Parser->CurrentToken);
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after control statement");
    return Node;
}

STATIC AST_NODE *ParserParseReturn(PARSER *Parser)
{
    AST_NODE *Node;

    Node = AstCreateNode(AST_NODE_RETURN, Parser->CurrentToken);
    if (ParserPeekIs(Parser, TOKEN_DELIM_SEMICOLON))
    {
        ParserNextToken(Parser);
        return Node;
    }

    ParserNextToken(Parser);
    Node->Left = ParserParseExpression(Parser, PREC_NONE);
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after return expression");
    return Node;
}

STATIC AST_NODE *ParserParseIf(PARSER *Parser)
{
    AST_NODE *Node;

    Node = AstCreateNode(AST_NODE_IF, Parser->CurrentToken);

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LPAREN, "expected '(' after if"))
    {
        return Node;
    }

    ParserNextToken(Parser);
    Node->Left = ParserParseExpression(Parser, PREC_NONE);

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_RPAREN, "expected ')' after if condition"))
    {
        return Node;
    }

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected if block"))
    {
        return Node;
    }

    AstAddChild(Node, ParserParseBlock(Parser));

    if (ParserPeekIs(Parser, TOKEN_KW_ELSE))
    {
        ParserNextToken(Parser);
        if (ParserPeekIs(Parser, TOKEN_KW_IF))
        {
            ParserNextToken(Parser);
            AstAddChild(Node, ParserParseIf(Parser));
            return Node;
        }

        if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected else block"))
        {
            return Node;
        }
        AstAddChild(Node, ParserParseBlock(Parser));
    }

    return Node;
}

STATIC AST_NODE *ParserParseLoop(PARSER *Parser)
{
    AST_NODE *Node;

    Node = AstCreateNode(AST_NODE_LOOP, Parser->CurrentToken);

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LPAREN, "expected '(' after loop"))
    {
        return Node;
    }

    if (!ParserPeekIs(Parser, TOKEN_DELIM_RPAREN))
    {
        do
        {
            ParserNextToken(Parser);
            AstAddChild(Node, Node->ChildCount == 0 ? ParserParseLoopInitializer(Parser) : ParserParseExpression(Parser, PREC_NONE));
        } while (ParserPeekIs(Parser, TOKEN_DELIM_COMMA) && (ParserNextToken(Parser), TRUE));
    }

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_RPAREN, "expected ')' after loop header"))
    {
        return Node;
    }

    if (!ParserExpectPeek(Parser, TOKEN_DELIM_LBRACE, "expected loop block"))
    {
        return Node;
    }

    Node->Right = ParserParseBlock(Parser);
    return Node;
}

STATIC AST_NODE *ParserParseExpressionStatement(PARSER *Parser)
{
    AST_NODE *Node;

    Node       = AstCreateNode(AST_NODE_EXPR_STMT, Parser->CurrentToken);
    Node->Left = ParserParseExpression(Parser, PREC_NONE);
    ParserExpectPeek(Parser, TOKEN_DELIM_SEMICOLON, "expected ';' after expression");

    return Node;
}

STATIC AST_NODE *ParserParseLoopInitializer(PARSER *Parser)
{
    AST_NODE *Root;
    AST_NODE *Decl;
    AST_NODE *ArraySpec;
    BOOLEAN   IsPointerDecl;

    if (!ParserCurrentIs(Parser, TOKEN_KW_SET) && !ParserIsKnownTypeName(Parser, Parser->CurrentToken))
    {
        return ParserParseExpression(Parser, PREC_NONE);
    }

    Root = AstCreateNode(AST_NODE_SET, Parser->CurrentToken);
    if (!ParserCurrentIs(Parser, TOKEN_KW_SET))
    {
        Root->Left = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    }

    IsPointerDecl = ParserConsumeDeclaratorStars(Parser);
    if (!ParserExpectPeek(Parser, TOKEN_IDENTIFIER, "expected loop variable name"))
    {
        return Root;
    }

    Decl = ParserCreateLeaf(Parser, AST_NODE_IDENTIFIER);
    if (IsPointerDecl)
    {
        Decl->Flags |= AST_NODE_FLAG_POINTER_DECL;
    }
    if (ParserPeekIs(Parser, TOKEN_DELIM_LBRACKET))
    {
        ParserNextToken(Parser);
        ArraySpec = AstCreateNode(AST_NODE_ARRAY, Parser->CurrentToken);

        if (!ParserPeekIs(Parser, TOKEN_DELIM_RBRACKET))
        {
            ParserNextToken(Parser);
            ArraySpec->Left = ParserParseExpression(Parser, PREC_NONE);
        }

        ParserExpectPeek(Parser, TOKEN_DELIM_RBRACKET, "expected ']' after array declaration");
        Decl->Left = ArraySpec;
    }

    if (ParserPeekIs(Parser, TOKEN_OP_ASSIGN))
    {
        ParserNextToken(Parser);
        ParserNextToken(Parser);
        Decl->Right = ParserParseExpression(Parser, PREC_NONE);
    }

    AstAddChild(Root, Decl);
    return Root;
}

STATIC AST_NODE *ParserParseStatement(PARSER *Parser)
{
    switch (Parser->CurrentToken.type)
    {
    case TOKEN_KW_SET:
        return ParserParseSetOrFunction(Parser);
    case TOKEN_KW_CONST:
        if (ParserIsKnownTypeName(Parser, Parser->PeekToken))
        {
            TOKEN ConstToken;

            ConstToken = Parser->CurrentToken;
            ParserNextToken(Parser);
            return ParserParseTypedVarDecl(Parser, AST_NODE_CONST, ConstToken);
        }
        return ParserParseVarDecl(Parser, AST_NODE_CONST);
    case TOKEN_KW_TYPE:
        return ParserParseTypeDecl(Parser);
    case TOKEN_KW_ENUM:
        return ParserParseEnumDecl(Parser);
    case TOKEN_KW_STRUCT:
        return ParserParseStructDecl(Parser);
    case TOKEN_KW_IF:
        return ParserParseIf(Parser);
    case TOKEN_KW_LOOP:
        return ParserParseLoop(Parser);
    case TOKEN_KW_RETURN:
        return ParserParseReturn(Parser);
    case TOKEN_KW_STOP:
        return ParserParseControlKeyword(Parser, AST_NODE_STOP);
    case TOKEN_KW_RESUME:
        return ParserParseControlKeyword(Parser, AST_NODE_RESUME);
    case TOKEN_KW_QUIT:
        return ParserParseControlKeyword(Parser, AST_NODE_QUIT);
    default:
        if (ParserIsKnownTypeName(Parser, Parser->CurrentToken))
        {
            return ParserParseTypedVarDecl(Parser, AST_NODE_SET, Parser->CurrentToken);
        }
        return ParserParseExpressionStatement(Parser);
    }
}

STATIC AST_NODE *ParserParseBlock(PARSER *Parser)
{
    AST_NODE *Block;
    BOOLEAN   Recovered;

    Block = AstCreateNode(AST_NODE_BLOCK, Parser->CurrentToken);
    ParserNextToken(Parser);

    while (!ParserCurrentIs(Parser, TOKEN_DELIM_RBRACE) && !ParserCurrentIs(Parser, TOKEN_EOF))
    {
        AstAddChild(Block, ParserParseStatement(Parser));
        Recovered = Parser->PanicMode;
        ParserSynchronize(Parser);
        if (Recovered && (ParserCurrentIs(Parser, TOKEN_DELIM_RBRACE) || ParserCurrentIs(Parser, TOKEN_EOF)))
        {
            break;
        }
        ParserNextToken(Parser);
    }

    if (!ParserCurrentIs(Parser, TOKEN_DELIM_RBRACE))
    {
        ParserErrorAt(Parser, Parser->CurrentToken, "expected '}'");
    }

    return Block;
}

VOID ParserInit(PARSER *Parser, LEXER *Lexer)
{
    Parser->Lexer             = Lexer;
    Parser->HadError          = FALSE;
    Parser->PanicMode         = FALSE;
    Parser->TypeNames         = NULL;

    Parser->CurrentToken.type = TOKEN_UNKNOWN;
    Parser->PeekToken.type    = TOKEN_UNKNOWN;

    ParserNextToken(Parser);
    ParserNextToken(Parser);
}

AST_NODE *ParserParseProgram(PARSER *Parser)
{
    AST_NODE *Program;
    TOKEN     Token;
    BOOLEAN   Recovered;

    Token.type     = TOKEN_EOF;
    Token.value    = NULL;
    Token.ValueLen = 0;
    Token.location = Parser->CurrentToken.location;
    Program        = AstCreateNode(AST_NODE_PROGRAM, Token);

    while (!ParserCurrentIs(Parser, TOKEN_EOF))
    {
        AstAddChild(Program, ParserParseStatement(Parser));
        Recovered = Parser->PanicMode;
        ParserSynchronize(Parser);
        if (Recovered && ParserCurrentIs(Parser, TOKEN_EOF))
        {
            break;
        }
        ParserNextToken(Parser);
    }

    if (Parser->HadError)
    {
        AstFree(Program);
        ParserFreeTypeNames(Parser);
        return NULL;
    }

    ParserFreeTypeNames(Parser);
    return Program;
}
