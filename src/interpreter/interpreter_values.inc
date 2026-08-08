STATIC VALUE ValueVoid(VOID)
{
    VALUE Value;

    memset(&Value, 0, sizeof(Value));
    Value.Type = VALUE_VOID;
    return Value;
}

STATIC VALUE ValueInt(INT64 Int)
{
    VALUE Value  = ValueVoid();

    Value.Type   = VALUE_INT;
    Value.As.Int = Int;
    return Value;
}

STATIC VALUE ValueFloat(FLOAT64 Float)
{
    VALUE Value    = ValueVoid();

    Value.Type     = VALUE_FLOAT;
    Value.As.Float = Float;
    return Value;
}

STATIC VALUE ValueBool(BOOLEAN Bool)
{
    VALUE Value   = ValueVoid();

    Value.Type    = VALUE_BOOL;
    Value.As.Bool = Bool ? TRUE : FALSE;
    return Value;
}

STATIC VALUE ValueChar(CHAR8 Char)
{
    VALUE Value   = ValueVoid();

    Value.Type    = VALUE_CHAR;
    Value.As.Char = Char;
    return Value;
}

STATIC VALUE ValueString(CONST CHAR8 *Data, UINT32 Len)
{
    VALUE Value          = ValueVoid();

    Value.Type           = VALUE_STRING;
    Value.As.String.Data = Data;
    Value.As.String.Len  = Len;
    return Value;
}

STATIC VALUE ValueFunction(AST_NODE *Function)
{
    VALUE Value       = ValueVoid();

    Value.Type        = VALUE_FUNCTION;
    Value.As.Function = Function;
    return Value;
}

STATIC VALUE ValueArray(INTERPRETER *Interpreter, TOKEN Token, UINT32 Len)
{
    VALUE  Value;
    UINT32 Index;

    Value = ValueVoid();
    Value.Type = VALUE_ARRAY;
    Value.As.Array.Len = Len;

    if (Len == 0)
    {
        return Value;
    }

    Value.As.Array.Items = (VALUE *)calloc(Len, sizeof(VALUE));
    if (Value.As.Array.Items == NULL)
    {
        InterpreterErrorAt(Interpreter, Token, "out of memory");
        return ValueVoid();
    }

    for (Index = 0; Index < Len; Index++)
    {
        Value.As.Array.Items[Index] = ValueInt(0);
    }

    return Value;
}

STATIC VALUE ValuePointer(VALUE *Slot, BOOLEAN IsConst, BOOLEAN IsPointerDecl)
{
    VALUE Value;

    Value = ValueVoid();
    Value.Type = VALUE_POINTER;
    Value.As.Pointer.Slot = Slot;
    Value.As.Pointer.IsConst = IsConst;
    Value.As.Pointer.IsPointerDecl = IsPointerDecl;
    return Value;
}

STATIC BOOLEAN TokenEquals(CONST TOKEN *Token, CONST CHAR8 *Text)
{
    UINT32 Len;

    Len = (UINT32)strlen(Text);
    return Token->ValueLen == Len && Token->value != NULL && strncmp(Token->value, Text, Len) == 0;
}

STATIC VOID DiagnosticPrintSourceLine(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Color)
{
    CONST CHAR8 *Source;
    CONST CHAR8 *LineStart;
    CONST CHAR8 *LineEnd;
    UINT32       CurrentLine;
    UINT32       CaretLen;
    UINT32       Index;

    Source = Interpreter == NULL ? NULL : Interpreter->SourceCode;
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

STATIC VOID InterpreterErrorAt(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Message)
{
    fprintf(stderr, "nlang: \033[31merror\033[0m at line %u, col %u: %s", Token.location.line, Token.location.column, Message);
    fprintf(stderr, "\n");
    DiagnosticPrintSourceLine(Interpreter, Token, "\033[31m");
    Interpreter->HadError = TRUE;
}

STATIC VOID InterpreterWarningAt(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Message)
{
    fprintf(stderr, "nlang: \033[33mwarning\033[0m at line %u, col %u: %s", Token.location.line, Token.location.column, Message);
    fprintf(stderr, "\n");
    DiagnosticPrintSourceLine(Interpreter, Token, "\033[33m");
}

STATIC VOID InterpreterPointerDeclarationNote(INTERPRETER *Interpreter, TOKEN Token)
{
    (void)Interpreter;

    if (Token.ValueLen > 0 && Token.value != NULL)
    {
        fprintf(stderr, "nlang: \033[36mnote\033[0m: declare it as 'set *%.*s = ...;' if it is intended to hold an address\n", (INT32)Token.ValueLen, Token.value);
    }
    else
    {
        fprintf(stderr, "nlang: \033[36mnote\033[0m: declare pointer variables with '*'\n");
    }
}

STATIC SYMBOL *EnvFind(ENV *Env, CONST CHAR8 *Name, UINT32 NameLen)
{
    SYMBOL *Symbol;

    while (Env != NULL)
    {
        Symbol = Env->Symbols;
        while (Symbol != NULL)
        {
            if (Symbol->NameLen == NameLen && strncmp(Symbol->Name, Name, NameLen) == 0)
            {
                return Symbol;
            }
            Symbol = Symbol->Next;
        }
        Env = Env->Parent;
    }

    return NULL;
}

STATIC SYMBOL *EnvFindLocal(ENV *Env, CONST CHAR8 *Name, UINT32 NameLen)
{
    SYMBOL *Symbol;

    if (Env == NULL)
    {
        return NULL;
    }

    Symbol = Env->Symbols;
    while (Symbol != NULL)
    {
        if (Symbol->NameLen == NameLen && strncmp(Symbol->Name, Name, NameLen) == 0)
        {
            return Symbol;
        }
        Symbol = Symbol->Next;
    }

    return NULL;
}

STATIC SYMBOL *EnvDefine(INTERPRETER *Interpreter, ENV *Env, TOKEN Name, VALUE Value, BOOLEAN IsConst, BOOLEAN IsPointerDecl)
{
    SYMBOL *Symbol;

    if (EnvFindLocal(Env, Name.value, Name.ValueLen) != NULL)
    {
        InterpreterErrorAt(Interpreter, Name, "symbol already defined");
        return NULL;
    }

    Symbol = (SYMBOL *)calloc(1, sizeof(SYMBOL));
    if (Symbol == NULL)
    {
        InterpreterErrorAt(Interpreter, Name, "out of memory");
        return NULL;
    }

    Symbol->Name    = Name.value;
    Symbol->NameLen = Name.ValueLen;
    Symbol->IsConst = IsConst;
    Symbol->IsPointerDecl = IsPointerDecl;
    Symbol->Value   = Value;
    Symbol->Next    = Env->Symbols;
    Env->Symbols    = Symbol;

    return Symbol;
}

STATIC VOID EnvFree(ENV *Env)
{
    SYMBOL *Symbol;
    SYMBOL *Next;

    Symbol = Env->Symbols;
    while (Symbol != NULL)
    {
        Next = Symbol->Next;
        free(Symbol);
        Symbol = Next;
    }

    Env->Symbols = NULL;
}

STATIC BOOLEAN ValueTruthy(VALUE Value)
{
    switch (Value.Type)
    {
    case VALUE_INT:
        return Value.As.Int != 0;
    case VALUE_FLOAT:
        return Value.As.Float != 0.0;
    case VALUE_BOOL:
        return Value.As.Bool;
    case VALUE_CHAR:
        return Value.As.Char != 0;
    case VALUE_STRING:
        return Value.As.String.Len > 0;
    case VALUE_FUNCTION:
        return TRUE;
    case VALUE_ARRAY:
        return Value.As.Array.Len > 0;
    case VALUE_POINTER:
        return Value.As.Pointer.Slot != NULL;
    case VALUE_VOID:
    default:
        return FALSE;
    }
}

STATIC BOOLEAN ValueIsNumeric(VALUE Value) { return Value.Type == VALUE_INT || Value.Type == VALUE_FLOAT || Value.Type == VALUE_BOOL || Value.Type == VALUE_CHAR; }

STATIC FLOAT64 ValueAsFloat(VALUE Value)
{
    switch (Value.Type)
    {
    case VALUE_FLOAT:
        return Value.As.Float;
    case VALUE_BOOL:
        return Value.As.Bool ? 1.0 : 0.0;
    case VALUE_CHAR:
        return (FLOAT64)Value.As.Char;
    case VALUE_INT:
    default:
        return (FLOAT64)Value.As.Int;
    }
}

STATIC INT64 ValueAsInt(VALUE Value)
{
    switch (Value.Type)
    {
    case VALUE_BOOL:
        return Value.As.Bool ? 1 : 0;
    case VALUE_CHAR:
        return (INT64)Value.As.Char;
    case VALUE_FLOAT:
        return (INT64)Value.As.Float;
    case VALUE_INT:
    default:
        return Value.As.Int;
    }
}
