// NLang.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ast.h>
#include <interpreter.h>
#include <lexer.h>
#include <parser.h>
#include <tokens.h>
#include <types.h>

STATIC CONST CHAR8 *GetTokenTypeName(TOKEN_TYPES Type)
{
    switch (Type)
    {
    case TOKEN_EOF:
        return "TOKEN_EOF";
    case TOKEN_UNKNOWN:
        return "TOKEN_UNKNOWN";
    case TOKEN_TYPE_INTEGER:
        return "TOKEN_TYPE_INTEGER";
    case TOKEN_TYPE_FLOAT:
        return "TOKEN_TYPE_FLOAT";
    case TOKEN_TYPE_STRING:
        return "TOKEN_TYPE_STRING";
    case TOKEN_TYPE_CHAR:
        return "TOKEN_TYPE_CHAR";
    case TOKEN_IDENTIFIER:
        return "TOKEN_IDENTIFIER";

    case TOKEN_KW_SET:
        return "TOKEN_KW_SET";
    case TOKEN_KW_CONST:
        return "TOKEN_KW_CONST";
    case TOKEN_KW_IF:
        return "TOKEN_KW_IF";
    case TOKEN_KW_ELSE:
        return "TOKEN_KW_ELSE";
    case TOKEN_KW_LOOP:
        return "TOKEN_KW_LOOP";
    case TOKEN_KW_RETURN:
        return "TOKEN_KW_RETURN";
    case TOKEN_KW_STOP:
        return "TOKEN_KW_STOP";
    case TOKEN_KW_RESUME:
        return "TOKEN_KW_RESUME";
    case TOKEN_KW_TRUE:
        return "TOKEN_KW_TRUE";
    case TOKEN_KW_FALSE:
        return "TOKEN_KW_FALSE";
    case TOKEN_KW_QUIT:
        return "TOKEN_KW_QUIT";

    case TOKEN_OP_PLUS:
        return "TOKEN_OP_PLUS";
    case TOKEN_OP_INCREMENT:
        return "TOKEN_OP_INCREMENT";
    case TOKEN_OP_MINUS:
        return "TOKEN_OP_MINUS";
    case TOKEN_OP_DECREMENT:
        return "TOKEN_OP_DECREMENT";
    case TOKEN_OP_STAR:
        return "TOKEN_OP_STAR";
    case TOKEN_OP_SLASH:
        return "TOKEN_OP_SLASH";
    case TOKEN_OP_PERCENT:
        return "TOKEN_OP_PERCENT";
    case TOKEN_OP_ASSIGN:
        return "TOKEN_OP_ASSIGN";
    case TOKEN_OP_EQ:
        return "TOKEN_OP_EQ";
    case TOKEN_OP_NEQ:
        return "TOKEN_OP_NEQ";
    case TOKEN_OP_LT:
        return "TOKEN_OP_LT";
    case TOKEN_OP_GT:
        return "TOKEN_OP_GT";
    case TOKEN_OP_LTE:
        return "TOKEN_OP_LTE";
    case TOKEN_OP_GTE:
        return "TOKEN_OP_GTE";
    case TOKEN_OP_AND:
        return "TOKEN_OP_AND";
    case TOKEN_OP_OR:
        return "TOKEN_OP_OR";
    case TOKEN_OP_NOT:
        return "TOKEN_OP_NOT";
    case TOKEN_OP_BIT_AND:
        return "TOKEN_OP_BIT_AND";
    case TOKEN_OP_BIT_OR:
        return "TOKEN_OP_BIT_OR";
    case TOKEN_OP_BIT_XOR:
        return "TOKEN_OP_BIT_XOR";
    case TOKEN_OP_BIT_NOT:
        return "TOKEN_OP_BIT_NOT";
    case TOKEN_OP_LSHIFT:
        return "TOKEN_OP_LSHIFT";
    case TOKEN_OP_RSHIFT:
        return "TOKEN_OP_RSHIFT";
    case TOKEN_OP_NAND:
        return "TOKEN_OP_NAND";
    case TOKEN_OP_NOR:
        return "TOKEN_OP_NOR";
    case TOKEN_OP_SWAP:
        return "TOKEN_OP_SWAP";
    case TOKEN_OP_RLSHIFT:
        return "TOKEN_OP_RLSHIFT";
    case TOKEN_OP_RRSHIFT:
        return "TOKEN_OP_RRSHIFT";

    case TOKEN_DELIM_LPAREN:
        return "TOKEN_DELIM_LPAREN";
    case TOKEN_DELIM_RPAREN:
        return "TOKEN_DELIM_RPAREN";
    case TOKEN_DELIM_LBRACE:
        return "TOKEN_DELIM_LBRACE";
    case TOKEN_DELIM_RBRACE:
        return "TOKEN_DELIM_RBRACE";
    case TOKEN_DELIM_LBRACKET:
        return "TOKEN_DELIM_LBRACKET";
    case TOKEN_DELIM_RBRACKET:
        return "TOKEN_DELIM_RBRACKET";
    case TOKEN_DELIM_COMMA:
        return "TOKEN_DELIM_COMMA";
    case TOKEN_DELIM_COLON:
        return "TOKEN_DELIM_COLON";
    case TOKEN_DELIM_SEMICOLON:
        return "TOKEN_DELIM_SEMICOLON";

    case TOKEN_INTERP_START:
        return "TOKEN_INTERP_START";
    case TOKEN_INTERP_END:
        return "TOKEN_INTERP_END";
    case TOKEN_STRING_PART:
        return "TOKEN_STRING_PART";
    default:
        return "TOKEN_OTHER";
    }
}

STATIC VOID PrintUsage(CONST CHAR8 *ProgramName) { fprintf(stderr, "Usage: %s <file> [--ast|--tokens]\n", ProgramName); }

STATIC CHAR8 *ReadFile(CONST CHAR8 *Path)
{
    FILE  *File;
    long   FileSize;
    CHAR8 *Buffer;
    size_t ReadSize;

    File = fopen(Path, "rb");
    if (File == NULL)
    {
        fprintf(stderr, "nlang: failed to open file: %s\n", Path);
        return NULL;
    }

    if (fseek(File, 0, SEEK_END) != 0)
    {
        fprintf(stderr, "nlang: failed to seek file: %s\n", Path);
        fclose(File);
        return NULL;
    }

    FileSize = ftell(File);
    if (FileSize < 0)
    {
        fprintf(stderr, "nlang: failed to get file size: %s\n", Path);
        fclose(File);
        return NULL;
    }

    if (fseek(File, 0, SEEK_SET) != 0)
    {
        fprintf(stderr, "nlang: failed to rewind file: %s\n", Path);
        fclose(File);
        return NULL;
    }

    Buffer = (CHAR8 *)malloc((size_t)FileSize + 1);
    if (Buffer == NULL)
    {
        fprintf(stderr, "nlang: out of memory while reading file: %s\n", Path);
        fclose(File);
        return NULL;
    }

    ReadSize = fread(Buffer, 1, (size_t)FileSize, File);
    if (ReadSize != (size_t)FileSize)
    {
        fprintf(stderr, "nlang: failed to read file: %s\n", Path);
        free(Buffer);
        fclose(File);
        return NULL;
    }

    Buffer[FileSize] = 0;
    fclose(File);

    return Buffer;
}

STATIC VOID DumpTokens(CONST CHAR8 *SourceCode)
{
    LEXER Lexer;
    LexerInit(&Lexer, SourceCode);

    TOKEN Token;
    do
    {
        Token = LexerNextToken(&Lexer);
        printf("[Line %2u, Col %2u] Type: %-24s Value: %.*s\n", Token.location.line, Token.location.column, GetTokenTypeName(Token.type), (INT32)Token.ValueLen, Token.value == NULL ? "" : Token.value);
    } while (Token.type != TOKEN_EOF);
}

STATIC AST_NODE *ParseSource(CONST CHAR8 *SourceCode)
{
    AST_NODE *Program;
    LEXER     Lexer;
    PARSER    Parser;

    LexerInit(&Lexer, SourceCode);
    ParserInit(&Parser, &Lexer);

    Program = ParserParseProgram(&Parser);
    if (Program == NULL)
    {
        return NULL;
    }

    return Program;
}

STATIC BOOLEAN DumpAst(CONST CHAR8 *SourceCode)
{
    AST_NODE *Program;

    Program = ParseSource(SourceCode);
    if (Program == NULL)
    {
        return FALSE;
    }

    AstPrint(Program, 0);
    AstFree(Program);
    return TRUE;
}

STATIC BOOLEAN ExecuteSource(CONST CHAR8 *SourceCode)
{
    AST_NODE *Program;
    BOOLEAN   Succeeded;

    Program = ParseSource(SourceCode);
    if (Program == NULL)
    {
        return FALSE;
    }

    Succeeded = InterpreterExecute(Program, SourceCode);
    AstFree(Program);
    return Succeeded;
}

INT32 main(INT32 Argc, CHAR8 **Argv)
{
    CHAR8 *SourceCode;
    INT32  ExitCode;

    if (Argc != 2 && Argc != 3)
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    if (Argc == 3 && strcmp(Argv[2], "--tokens") != 0 && strcmp(Argv[2], "--ast") != 0)
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    SourceCode = ReadFile(Argv[1]);
    if (SourceCode == NULL)
    {
        return EXIT_FAILURE;
    }

    if (Argc == 3 && strcmp(Argv[2], "--tokens") == 0)
    {
        DumpTokens(SourceCode);
        ExitCode = EXIT_SUCCESS;
    }
    else if (Argc == 3 && strcmp(Argv[2], "--ast") == 0)
    {
        ExitCode = DumpAst(SourceCode) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    else
    {
        ExitCode = ExecuteSource(SourceCode) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    free(SourceCode);
    return ExitCode;
}
