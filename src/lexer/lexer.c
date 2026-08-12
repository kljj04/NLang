// lexer.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <ctype.h>
#include <string.h>

#include <lexer.h>

VOID LexerReadChar(LEXER *Lexer)
{
    if (Lexer->ReadPos >= Lexer->SourceLen)
    {
        Lexer->ch = 0;
    }
    else
    {
        Lexer->ch = Lexer->source[Lexer->ReadPos];
    }

    Lexer->position = Lexer->ReadPos;
    Lexer->ReadPos++;

    if (Lexer->ch == '\n')
    {
        Lexer->line++;
        Lexer->column = 0;
    }
    else
    {
        Lexer->column++;
    }
}

CHAR8 LexerPeekChar(CONST LEXER *Lexer)
{
    if (Lexer->ReadPos >= Lexer->SourceLen)
    {
        return 0;
    }
    return Lexer->source[Lexer->ReadPos];
}

VOID LexerInit(LEXER *Lexer, CONST CHAR8 *Source)
{
    Lexer->source    = Source;
    Lexer->SourceLen = (UINT32)strlen(Source);
    Lexer->position  = 0;
    Lexer->ReadPos   = 0;
    Lexer->line      = 1;
    Lexer->column    = 0;

    LexerReadChar(Lexer);
}

VOID LexerSkipWhitespace(LEXER *Lexer)
{
    while (Lexer->ch == ' ' || Lexer->ch == '\t' || Lexer->ch == '\n' || Lexer->ch == '\r')
    {
        LexerReadChar(Lexer);
    }
}

STATIC VOID LexerSkipIgnored(LEXER *Lexer)
{
    BOOLEAN DidSkip;

    do
    {
        DidSkip = FALSE;

        if (Lexer->ch == ' ' || Lexer->ch == '\t' || Lexer->ch == '\n' || Lexer->ch == '\r')
        {
            LexerSkipWhitespace(Lexer);
            DidSkip = TRUE;
        }

        if (Lexer->ch == '/' && LexerPeekChar(Lexer) == '/')
        {
            while (Lexer->ch != '\n' && Lexer->ch != 0)
            {
                LexerReadChar(Lexer);
            }
            DidSkip = TRUE;
        }
        else if (Lexer->ch == '/' && LexerPeekChar(Lexer) == '*')
        {
            LexerReadChar(Lexer);
            LexerReadChar(Lexer);

            while (Lexer->ch != 0)
            {
                if (Lexer->ch == '*' && LexerPeekChar(Lexer) == '/')
                {
                    LexerReadChar(Lexer);
                    LexerReadChar(Lexer);
                    break;
                }
                LexerReadChar(Lexer);
            }

            DidSkip = TRUE;
        }
    } while (DidSkip);
}

STATIC TOKEN_TYPES LexerLookupKeyword(CONST CHAR8 *Str, UINT32 Len)
{
    if (Len == 3 && strncmp(Str, "set", 3) == 0)
        return TOKEN_KW_SET;
    if (Len == 5 && strncmp(Str, "const", 5) == 0)
        return TOKEN_KW_CONST;
    if (Len == 2 && strncmp(Str, "if", 2) == 0)
        return TOKEN_KW_IF;
    if (Len == 4 && strncmp(Str, "else", 4) == 0)
        return TOKEN_KW_ELSE;
    if (Len == 4 && strncmp(Str, "loop", 4) == 0)
        return TOKEN_KW_LOOP;
    if (Len == 6 && strncmp(Str, "return", 6) == 0)
        return TOKEN_KW_RETURN;
    if (Len == 4 && strncmp(Str, "stop", 4) == 0)
        return TOKEN_KW_STOP;
    if (Len == 6 && strncmp(Str, "resume", 6) == 0)
        return TOKEN_KW_RESUME;
    if (Len == 4 && strncmp(Str, "TRUE", 4) == 0)
        return TOKEN_KW_TRUE;
    if (Len == 5 && strncmp(Str, "FALSE", 5) == 0)
        return TOKEN_KW_FALSE;
    if (Len == 4 && strncmp(Str, "quit", 4) == 0)
        return TOKEN_KW_QUIT;
    if (Len == 4 && strncmp(Str, "type", 4) == 0)
        return TOKEN_KW_TYPE;
    if (Len == 4 && strncmp(Str, "enum", 4) == 0)
        return TOKEN_KW_ENUM;
    if (Len == 6 && strncmp(Str, "struct", 6) == 0)
        return TOKEN_KW_STRUCT;

    return TOKEN_IDENTIFIER;
}

STATIC TOKEN LexerMakeToken(CONST LEXER *Lexer, TOKEN_TYPES Type, LOCATION Location, UINT32 StartPos, UINT32 Len)
{
    TOKEN Token;

    Token.type     = Type;
    Token.value    = Len == 0 ? NULL : &Lexer->source[StartPos];
    Token.ValueLen = Len;
    Token.location = Location;

    return Token;
}

TOKEN LexerNextToken(LEXER *Lexer)
{
    TOKEN_TYPES Type;
    UINT32      StartPos;
    UINT32      Len;
    LOCATION    Location;

    LexerSkipIgnored(Lexer);

    StartPos        = Lexer->position;
    Location.line   = Lexer->line;
    Location.column = Lexer->column;

    switch (Lexer->ch)
    {
    case '=':
        if (LexerPeekChar(Lexer) == '=')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_EQ;
        }
        else
        {
            Type = TOKEN_OP_ASSIGN;
        }
        break;

    case '!':
        if (LexerPeekChar(Lexer) == '=')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_NEQ;
        }
        else
        {
            Type = TOKEN_OP_NOT;
        }
        break;

    case '<':
        if (LexerPeekChar(Lexer) == '=')
        {
            LexerReadChar(Lexer);
            if (LexerPeekChar(Lexer) == '>')
            {
                LexerReadChar(Lexer);
                Type = TOKEN_OP_SWAP;
            }
            else
            {
                Type = TOKEN_OP_LTE;
            }
        }
        else if (LexerPeekChar(Lexer) == '<')
        {
            LexerReadChar(Lexer);
            if (LexerPeekChar(Lexer) == '<')
            {
                LexerReadChar(Lexer);
                Type = TOKEN_OP_RLSHIFT;
            }
            else
            {
                Type = TOKEN_OP_LSHIFT;
            }
        }
        else
        {
            Type = TOKEN_OP_LT;
        }
        break;

    case '>':
        if (LexerPeekChar(Lexer) == '=')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_GTE;
        }
        else if (LexerPeekChar(Lexer) == '>')
        {
            LexerReadChar(Lexer);
            if (LexerPeekChar(Lexer) == '>')
            {
                LexerReadChar(Lexer);
                Type = TOKEN_OP_RRSHIFT;
            }
            else
            {
                Type = TOKEN_OP_RSHIFT;
            }
        }
        else
        {
            Type = TOKEN_OP_GT;
        }
        break;

    case '&':
        if (LexerPeekChar(Lexer) == '&')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_AND;
        }
        else
        {
            Type = TOKEN_OP_BIT_AND;
        }
        break;

    case '|':
        if (LexerPeekChar(Lexer) == '|')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_OR;
        }
        else
        {
            Type = TOKEN_OP_BIT_OR;
        }
        break;

    case '~':
        if (LexerPeekChar(Lexer) == '&')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_NAND;
        }
        else if (LexerPeekChar(Lexer) == '|')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_NOR;
        }
        else
        {
            Type = TOKEN_OP_BIT_NOT;
        }
        break;

    case '+':
        if (LexerPeekChar(Lexer) == '+')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_INCREMENT;
        }
        else
        {
            Type = TOKEN_OP_PLUS;
        }
        break;

    case '-':
        if (LexerPeekChar(Lexer) == '-')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_DECREMENT;
        }
        else if (LexerPeekChar(Lexer) == '>')
        {
            LexerReadChar(Lexer);
            Type = TOKEN_OP_ARROW;
        }
        else
        {
            Type = TOKEN_OP_MINUS;
        }
        break;

    case '^':
        Type = TOKEN_OP_BIT_XOR;
        break;
    case '*':
        Type = TOKEN_OP_STAR;
        break;
    case '/':
        Type = TOKEN_OP_SLASH;
        break;
    case '%':
        Type = TOKEN_OP_PERCENT;
        break;
    case '.':
        Type = TOKEN_OP_DOT;
        break;
    case '(':
        Type = TOKEN_DELIM_LPAREN;
        break;
    case ')':
        Type = TOKEN_DELIM_RPAREN;
        break;
    case '{':
        Type = TOKEN_DELIM_LBRACE;
        break;
    case '}':
        Type = TOKEN_DELIM_RBRACE;
        break;
    case '[':
        Type = TOKEN_DELIM_LBRACKET;
        break;
    case ']':
        Type = TOKEN_DELIM_RBRACKET;
        break;
    case ',':
        Type = TOKEN_DELIM_COMMA;
        break;
    case ':':
        Type = TOKEN_DELIM_COLON;
        break;
    case ';':
        Type = TOKEN_DELIM_SEMICOLON;
        break;

    case '"':
        LexerReadChar(Lexer);
        StartPos = Lexer->position;
        while (Lexer->ch != '"' && Lexer->ch != 0)
        {
            if (Lexer->ch == '\\')
            {
                LexerReadChar(Lexer);
            }
            LexerReadChar(Lexer);
        }

        Len  = Lexer->position - StartPos;
        Type = Lexer->ch == '"' ? TOKEN_TYPE_STRING : TOKEN_UNKNOWN;

        if (Lexer->ch == '"')
        {
            LexerReadChar(Lexer);
        }

        return LexerMakeToken(Lexer, Type, Location, StartPos, Len);

    case '\'':
        LexerReadChar(Lexer);
        StartPos = Lexer->position;

        if (Lexer->ch == '\\')
        {
            LexerReadChar(Lexer);
        }
        LexerReadChar(Lexer);

        Len  = Lexer->position - StartPos;
        Type = Lexer->ch == '\'' ? TOKEN_TYPE_CHAR : TOKEN_UNKNOWN;

        if (Lexer->ch == '\'')
        {
            LexerReadChar(Lexer);
        }

        return LexerMakeToken(Lexer, Type, Location, StartPos, Len);

    case 0:
        return LexerMakeToken(Lexer, TOKEN_EOF, Location, StartPos, 0);

    default:
        if (isalpha((unsigned char)Lexer->ch) || Lexer->ch == '_')
        {
            while (isalnum((unsigned char)Lexer->ch) || Lexer->ch == '_')
            {
                LexerReadChar(Lexer);
            }
            Len = Lexer->position - StartPos;
            return LexerMakeToken(Lexer, LexerLookupKeyword(&Lexer->source[StartPos], Len), Location, StartPos, Len);
        }

        if (isdigit((unsigned char)Lexer->ch))
        {
            BOOLEAN IsFloat = FALSE;

            while (isdigit((unsigned char)Lexer->ch) || Lexer->ch == '.')
            {
                if (Lexer->ch == '.')
                {
                    if (IsFloat)
                    {
                        break;
                    }
                    IsFloat = TRUE;
                }
                LexerReadChar(Lexer);
            }

            Len = Lexer->position - StartPos;
            return LexerMakeToken(Lexer, IsFloat ? TOKEN_TYPE_FLOAT : TOKEN_TYPE_INTEGER, Location, StartPos, Len);
        }

        Type = TOKEN_UNKNOWN;
        break;
    }

    LexerReadChar(Lexer);
    Len = Lexer->position - StartPos;
    return LexerMakeToken(Lexer, Type, Location, StartPos, Len);
}
