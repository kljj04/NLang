// NLang.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ast.h>
#include <compiler.h>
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
    case TOKEN_KW_TYPE:
        return "TOKEN_KW_TYPE";
    case TOKEN_KW_ENUM:
        return "TOKEN_KW_ENUM";
    case TOKEN_KW_STRUCT:
        return "TOKEN_KW_STRUCT";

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
    case TOKEN_OP_DOT:
        return "TOKEN_OP_DOT";
    case TOKEN_OP_ARROW:
        return "TOKEN_OP_ARROW";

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

STATIC VOID PrintUsage(CONST CHAR8 *ProgramName)
{
    fprintf(stderr, "Usage: %s <file> [--ast|--tokens]\n", ProgramName);
    fprintf(stderr, "       %s <file> -o <output> [--target linux|windows]\n", ProgramName);
    fprintf(stderr, "       %s <file> --emit-asm -o <output.s> [--target linux|windows]\n", ProgramName);
}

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

STATIC BOOLEAN IsSpaceChar(CHAR8 Ch)
{
    return Ch == ' ' || Ch == '\t' || Ch == '\r' || Ch == '\n';
}

STATIC CONST CHAR8 *BaseNameStart(CONST CHAR8 *Path)
{
    CONST CHAR8 *Slash;
    CONST CHAR8 *BackSlash;

    Slash     = strrchr(Path, '/');
    BackSlash = strrchr(Path, '\\');
    if (Slash == NULL || (BackSlash != NULL && BackSlash > Slash))
    {
        Slash = BackSlash;
    }

    return Slash == NULL ? Path : Slash + 1;
}

STATIC CHAR8 *DupString(CONST CHAR8 *Text)
{
    UINT32 Len;
    CHAR8 *Copy;

    Len  = (UINT32)strlen(Text);
    Copy = (CHAR8 *)malloc((size_t)Len + 1);
    if (Copy == NULL)
    {
        return NULL;
    }

    memcpy(Copy, Text, Len + 1);
    return Copy;
}

STATIC CHAR8 *DupDirName(CONST CHAR8 *Path)
{
    CONST CHAR8 *Base;
    UINT32       Len;
    CHAR8       *Dir;

    Base = BaseNameStart(Path);
    Len  = (UINT32)(Base - Path);
    if (Len == 0)
    {
        return DupString(".");
    }

    Dir = (CHAR8 *)malloc((size_t)Len + 1);
    if (Dir == NULL)
    {
        return NULL;
    }

    memcpy(Dir, Path, Len);
    Dir[Len] = 0;
    return Dir;
}

STATIC CHAR8 *JoinPath(CONST CHAR8 *Dir, CONST CHAR8 *Name)
{
    UINT32 DirLen;
    UINT32 NameLen;
    UINT32 NeedsSlash;
    CHAR8 *Path;

    if (Name[0] == '/' || (Name[0] != 0 && Name[1] == ':'))
    {
        return DupString(Name);
    }

    DirLen     = (UINT32)strlen(Dir);
    NameLen    = (UINT32)strlen(Name);
    NeedsSlash = DirLen > 0 && Dir[DirLen - 1] != '/' && Dir[DirLen - 1] != '\\';
    Path       = (CHAR8 *)malloc((size_t)DirLen + NeedsSlash + NameLen + 1);
    if (Path == NULL)
    {
        return NULL;
    }

    memcpy(Path, Dir, DirLen);
    if (NeedsSlash)
    {
        Path[DirLen] = '/';
    }
    memcpy(Path + DirLen + NeedsSlash, Name, NameLen);
    Path[DirLen + NeedsSlash + NameLen] = 0;
    return Path;
}

STATIC BOOLEAN AppendBytes(CHAR8 **Buffer, UINT32 *Len, UINT32 *Capacity, CONST CHAR8 *Text, UINT32 TextLen)
{
    CHAR8 *NewBuffer;
    UINT32 NewCapacity;

    if (*Len + TextLen + 1 <= *Capacity)
    {
        memcpy(*Buffer + *Len, Text, TextLen);
        *Len += TextLen;
        (*Buffer)[*Len] = 0;
        return TRUE;
    }

    NewCapacity = *Capacity == 0 ? 4096 : *Capacity;
    while (NewCapacity < *Len + TextLen + 1)
    {
        NewCapacity *= 2;
    }

    NewBuffer = (CHAR8 *)realloc(*Buffer, NewCapacity);
    if (NewBuffer == NULL)
    {
        return FALSE;
    }

    *Buffer   = NewBuffer;
    *Capacity = NewCapacity;
    memcpy(*Buffer + *Len, Text, TextLen);
    *Len += TextLen;
    (*Buffer)[*Len] = 0;
    return TRUE;
}

STATIC BOOLEAN ParseIncludeLine(CONST CHAR8 *Line, UINT32 LineLen, CHAR8 **OutPath)
{
    UINT32 Index;
    UINT32 Start;
    UINT32 PathLen;
    CHAR8 *Path;

    Index = 0;
    while (Index < LineLen && (Line[Index] == ' ' || Line[Index] == '\t'))
    {
        Index++;
    }

    if (Index + 7 > LineLen || strncmp(Line + Index, "include", 7) != 0 || (Index + 7 < LineLen && !IsSpaceChar(Line[Index + 7])))
    {
        return FALSE;
    }

    Index += 7;
    while (Index < LineLen && (Line[Index] == ' ' || Line[Index] == '\t'))
    {
        Index++;
    }
    if (Index >= LineLen || Line[Index] != '"')
    {
        return FALSE;
    }

    Index++;
    Start = Index;
    while (Index < LineLen && Line[Index] != '"')
    {
        Index++;
    }
    if (Index >= LineLen)
    {
        return FALSE;
    }

    PathLen = Index - Start;
    Path    = (CHAR8 *)malloc((size_t)PathLen + 1);
    if (Path == NULL)
    {
        return FALSE;
    }

    memcpy(Path, Line + Start, PathLen);
    Path[PathLen] = 0;
    *OutPath = Path;
    return TRUE;
}

STATIC CHAR8 *ExpandIncludes(CONST CHAR8 *Path, CONST CHAR8 *Source, UINT32 Depth)
{
    CHAR8       *Output;
    CHAR8       *Dir;
    UINT32       OutputLen;
    UINT32       OutputCapacity;
    CONST CHAR8 *LineStart;

    if (Depth > 32)
    {
        fprintf(stderr, "nlang: include nesting too deep: %s\n", Path);
        return NULL;
    }

    Output         = NULL;
    OutputLen      = 0;
    OutputCapacity = 0;
    Dir            = DupDirName(Path);
    if (Dir == NULL)
    {
        fprintf(stderr, "nlang: out of memory while expanding includes\n");
        return NULL;
    }

    LineStart = Source;
    while (*LineStart != 0)
    {
        CONST CHAR8 *LineEnd;
        UINT32       LineLen;
        CHAR8       *IncludeName;

        LineEnd = LineStart;
        while (*LineEnd != 0 && *LineEnd != '\n')
        {
            LineEnd++;
        }

        LineLen     = (UINT32)(LineEnd - LineStart);
        IncludeName = NULL;
        if (ParseIncludeLine(LineStart, LineLen, &IncludeName))
        {
            CHAR8 *IncludePath;
            CHAR8 *IncludeSource;
            CHAR8 *Expanded;

            IncludePath = JoinPath(Dir, IncludeName);
            free(IncludeName);
            if (IncludePath == NULL)
            {
                free(Dir);
                free(Output);
                fprintf(stderr, "nlang: out of memory while expanding includes\n");
                return NULL;
            }

            IncludeSource = ReadFile(IncludePath);
            if (IncludeSource == NULL)
            {
                free(IncludePath);
                free(Dir);
                free(Output);
                return NULL;
            }

            Expanded = ExpandIncludes(IncludePath, IncludeSource, Depth + 1);
            free(IncludeSource);
            free(IncludePath);
            if (Expanded == NULL)
            {
                free(Dir);
                free(Output);
                return NULL;
            }

            if (!AppendBytes(&Output, &OutputLen, &OutputCapacity, Expanded, (UINT32)strlen(Expanded)) || !AppendBytes(&Output, &OutputLen, &OutputCapacity, "\n", 1))
            {
                free(Expanded);
                free(Dir);
                free(Output);
                fprintf(stderr, "nlang: out of memory while expanding includes\n");
                return NULL;
            }
            free(Expanded);
        }
        else
        {
            if (!AppendBytes(&Output, &OutputLen, &OutputCapacity, LineStart, LineLen) || (*LineEnd == '\n' && !AppendBytes(&Output, &OutputLen, &OutputCapacity, "\n", 1)))
            {
                free(Dir);
                free(Output);
                fprintf(stderr, "nlang: out of memory while expanding includes\n");
                return NULL;
            }
        }

        LineStart = *LineEnd == '\n' ? LineEnd + 1 : LineEnd;
    }

    if (Output == NULL && !AppendBytes(&Output, &OutputLen, &OutputCapacity, "", 0))
    {
        fprintf(stderr, "nlang: out of memory while expanding includes\n");
    }

    free(Dir);
    return Output;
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

STATIC BOOLEAN ExecuteSource(CONST CHAR8 *SourceCode, INT32 ProgramArgc, CHAR8 **ProgramArgv)
{
    AST_NODE *Program;
    BOOLEAN   Succeeded;

    Program = ParseSource(SourceCode);
    if (Program == NULL)
    {
        return FALSE;
    }

    Succeeded = InterpreterExecuteWithArgs(Program, SourceCode, ProgramArgc, ProgramArgv);
    AstFree(Program);
    return Succeeded;
}

STATIC BOOLEAN OutputLooksWindows(CONST CHAR8 *OutputPath)
{
    UINT32 Len;

    if (OutputPath == NULL)
    {
        return FALSE;
    }

    Len = (UINT32)strlen(OutputPath);
    if (Len < 4)
    {
        return FALSE;
    }

    return OutputPath[Len - 4] == '.' && (OutputPath[Len - 3] == 'e' || OutputPath[Len - 3] == 'E') && (OutputPath[Len - 2] == 'x' || OutputPath[Len - 2] == 'X') && (OutputPath[Len - 1] == 'e' || OutputPath[Len - 1] == 'E');
}

STATIC BOOLEAN CompileSource(CONST CHAR8 *SourceCode, CONST CHAR8 *OutputPath, BOOLEAN EmitAssembly, COMPILER_TARGET Target)
{
    AST_NODE *Program;
    BOOLEAN   Succeeded;

    Program = ParseSource(SourceCode);
    if (Program == NULL)
    {
        return FALSE;
    }

    Succeeded = EmitAssembly ? CompilerEmitAssembly(Program, SourceCode, OutputPath, Target) : CompilerCompileExecutable(Program, SourceCode, OutputPath, Target);
    AstFree(Program);
    return Succeeded;
}

INT32 main(INT32 Argc, CHAR8 **Argv)
{
    CHAR8          *SourceCode;
    CHAR8          *ExpandedSourceCode;
    CONST CHAR8    *OutputPath;
    BOOLEAN         EmitAssembly;
    BOOLEAN         DumpTokenMode;
    BOOLEAN         DumpAstMode;
    BOOLEAN         TargetWasSet;
    COMPILER_TARGET Target;
    INT32           ExitCode;
    INT32           Index;
    INT32           ProgramArgStart;

    if (Argc < 2)
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    OutputPath    = NULL;
    EmitAssembly  = FALSE;
    DumpTokenMode = FALSE;
    DumpAstMode   = FALSE;
    TargetWasSet  = FALSE;
    Target        = COMPILER_TARGET_LINUX_X86_64;
    ProgramArgStart = Argc;

    for (Index = 2; Index < Argc; Index++)
    {
        if (strcmp(Argv[Index], "--tokens") == 0)
        {
            DumpTokenMode = TRUE;
        }
        else if (strcmp(Argv[Index], "--ast") == 0)
        {
            DumpAstMode = TRUE;
        }
        else if (strcmp(Argv[Index], "--emit-asm") == 0)
        {
            EmitAssembly = TRUE;
        }
        else if (strcmp(Argv[Index], "-o") == 0)
        {
            if (Index + 1 >= Argc)
            {
                PrintUsage(Argv[0]);
                return EXIT_FAILURE;
            }
            OutputPath = Argv[++Index];
        }
        else if (strcmp(Argv[Index], "--target") == 0)
        {
            if (Index + 1 >= Argc)
            {
                PrintUsage(Argv[0]);
                return EXIT_FAILURE;
            }

            Index++;
            if (strcmp(Argv[Index], "linux") == 0 || strcmp(Argv[Index], "elf") == 0)
            {
                Target       = COMPILER_TARGET_LINUX_X86_64;
                TargetWasSet = TRUE;
            }
            else if (strcmp(Argv[Index], "windows") == 0 || strcmp(Argv[Index], "win") == 0 || strcmp(Argv[Index], "pe") == 0)
            {
                Target       = COMPILER_TARGET_WINDOWS_X86_64;
                TargetWasSet = TRUE;
            }
            else
            {
                PrintUsage(Argv[0]);
                return EXIT_FAILURE;
            }
        }
        else
        {
            if (Argv[Index][0] == '-')
            {
                PrintUsage(Argv[0]);
                return EXIT_FAILURE;
            }

            ProgramArgStart = Index;
            break;
        }
    }

    if (ProgramArgStart < Argc && (DumpTokenMode || DumpAstMode || OutputPath != NULL || EmitAssembly))
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    if ((DumpTokenMode || DumpAstMode) && (OutputPath != NULL || EmitAssembly || (DumpTokenMode && DumpAstMode)))
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    if (EmitAssembly && OutputPath == NULL)
    {
        PrintUsage(Argv[0]);
        return EXIT_FAILURE;
    }

    if (!EmitAssembly && OutputPath != NULL && TargetWasSet && Target == COMPILER_TARGET_WINDOWS_X86_64 && !OutputLooksWindows(OutputPath))
    {
        fprintf(stderr, "nlang: windows target output should end with .exe\n");
        return EXIT_FAILURE;
    }

    SourceCode = ReadFile(Argv[1]);
    if (SourceCode == NULL)
    {
        return EXIT_FAILURE;
    }
    ExpandedSourceCode = ExpandIncludes(Argv[1], SourceCode, 0);
    free(SourceCode);
    SourceCode = ExpandedSourceCode;
    if (SourceCode == NULL)
    {
        return EXIT_FAILURE;
    }

    if (DumpTokenMode)
    {
        DumpTokens(SourceCode);
        ExitCode = EXIT_SUCCESS;
    }
    else if (DumpAstMode)
    {
        ExitCode = DumpAst(SourceCode) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    else if (OutputPath != NULL)
    {
        if (!TargetWasSet && OutputLooksWindows(OutputPath))
        {
            Target = COMPILER_TARGET_WINDOWS_X86_64;
        }
        ExitCode = CompileSource(SourceCode, OutputPath, EmitAssembly, Target) ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    else
    {
        ExitCode = ExecuteSource(SourceCode, Argc - ProgramArgStart, Argv + ProgramArgStart) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    free(SourceCode);
    return ExitCode;
}
