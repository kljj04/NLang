STATIC BOOLEAN TokenEquals(CONST TOKEN *Token, CONST CHAR8 *Text);
STATIC VALUE   DefaultValueForDeclaredType(INTERPRETER *Interpreter, ENV *Env, TOKEN TypeToken);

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

STATIC VALUE ValuePointer(VALUE *Slot, BOOLEAN IsConst, BOOLEAN IsPointerDecl, CONST CHAR8 *TypeName, UINT32 TypeNameLen)
{
    VALUE Value;

    Value = ValueVoid();
    Value.Type = VALUE_POINTER;
    Value.As.Pointer.Slot = Slot;
    Value.As.Pointer.IsConst = IsConst;
    Value.As.Pointer.IsPointerDecl = IsPointerDecl;
    Value.As.Pointer.TypeName = TypeName;
    Value.As.Pointer.TypeNameLen = TypeNameLen;
    return Value;
}

STATIC VALUE ValueTypeInfo(TOKEN Name, AST_NODE *Definition)
{
    VALUE Value;

    Value = ValueVoid();
    Value.Type = VALUE_TYPE_INFO;
    Value.As.TypeInfo.Name = Name.value;
    Value.As.TypeInfo.NameLen = Name.ValueLen;
    Value.As.TypeInfo.Definition = Definition;
    return Value;
}

STATIC VALUE ValueEnum(TOKEN TypeName, TOKEN Name, INT64 EnumValue)
{
    VALUE Value;

    Value = ValueVoid();
    Value.Type = VALUE_ENUM;
    Value.As.Enum.Value = EnumValue;
    Value.As.Enum.TypeName = TypeName.value;
    Value.As.Enum.TypeNameLen = TypeName.ValueLen;
    Value.As.Enum.Name = Name.value;
    Value.As.Enum.NameLen = Name.ValueLen;
    return Value;
}

STATIC VALUE ValueStruct(INTERPRETER *Interpreter, ENV *Env, TOKEN TypeName, AST_NODE *Definition)
{
    VALUE  Value;
    UINT32 Index;

    Value = ValueVoid();
    Value.Type = VALUE_STRUCT;
    Value.As.Struct.TypeName = TypeName.value;
    Value.As.Struct.TypeNameLen = TypeName.ValueLen;

    if (Definition == NULL || Definition->Type != AST_NODE_STRUCT)
    {
        InterpreterErrorAt(Interpreter, TypeName, "invalid struct definition");
        return ValueVoid();
    }

    Value.As.Struct.FieldCount = Definition->ChildCount;
    if (Definition->ChildCount == 0)
    {
        return Value;
    }

    Value.As.Struct.FieldNames = (CONST CHAR8 **)calloc(Definition->ChildCount, sizeof(CONST CHAR8 *));
    Value.As.Struct.FieldNameLens = (UINT32 *)calloc(Definition->ChildCount, sizeof(UINT32));
    Value.As.Struct.FieldTypeNames = (CONST CHAR8 **)calloc(Definition->ChildCount, sizeof(CONST CHAR8 *));
    Value.As.Struct.FieldTypeNameLens = (UINT32 *)calloc(Definition->ChildCount, sizeof(UINT32));
    Value.As.Struct.FieldIsPointerDecl = (BOOLEAN *)calloc(Definition->ChildCount, sizeof(BOOLEAN));
    Value.As.Struct.Fields = (VALUE *)calloc(Definition->ChildCount, sizeof(VALUE));
    if (Value.As.Struct.FieldNames == NULL || Value.As.Struct.FieldNameLens == NULL || Value.As.Struct.FieldTypeNames == NULL || Value.As.Struct.FieldTypeNameLens == NULL || Value.As.Struct.FieldIsPointerDecl == NULL || Value.As.Struct.Fields == NULL)
    {
        InterpreterErrorAt(Interpreter, TypeName, "out of memory");
        return ValueVoid();
    }

    for (Index = 0; Index < Definition->ChildCount; Index++)
    {
        AST_NODE *Field;

        Field = Definition->Children[Index];
        Value.As.Struct.FieldNames[Index] = Field->Token.value;
        Value.As.Struct.FieldNameLens[Index] = Field->Token.ValueLen;
        if (Field->Left != NULL && Field->Left->Type == AST_NODE_IDENTIFIER && !TokenEquals(&Field->Left->Token, "set"))
        {
            Value.As.Struct.FieldTypeNames[Index] = Field->Left->Token.value;
            Value.As.Struct.FieldTypeNameLens[Index] = Field->Left->Token.ValueLen;
            Value.As.Struct.FieldIsPointerDecl[Index] = (Field->Flags & AST_NODE_FLAG_POINTER_DECL) != 0;
            if (Value.As.Struct.FieldIsPointerDecl[Index])
            {
                Value.As.Struct.Fields[Index] = ValuePointer(NULL, FALSE, TRUE, Field->Left->Token.value, Field->Left->Token.ValueLen);
            }
            else
            {
                Value.As.Struct.Fields[Index] = DefaultValueForDeclaredType(Interpreter, Env, Field->Left->Token);
            }
        }
        else
        {
            Value.As.Struct.Fields[Index] = ValueInt(0);
        }
    }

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

STATIC SYMBOL *EnvDefineTyped(INTERPRETER *Interpreter, ENV *Env, TOKEN Name, VALUE Value, BOOLEAN IsConst, BOOLEAN IsPointerDecl, CONST CHAR8 *TypeName, UINT32 TypeNameLen)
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
    Symbol->TypeName = TypeName;
    Symbol->TypeNameLen = TypeNameLen;
    Symbol->Value   = Value;
    Symbol->Next    = Env->Symbols;
    Env->Symbols    = Symbol;

    return Symbol;
}

STATIC SYMBOL *EnvDefine(INTERPRETER *Interpreter, ENV *Env, TOKEN Name, VALUE Value, BOOLEAN IsConst, BOOLEAN IsPointerDecl)
{
    return EnvDefineTyped(Interpreter, Env, Name, Value, IsConst, IsPointerDecl, NULL, 0);
}

STATIC BOOLEAN TypeNameEquals(CONST CHAR8 *Name, UINT32 NameLen, CONST CHAR8 *Text)
{
    UINT32 Len;

    Len = (UINT32)strlen(Text);
    return NameLen == Len && Name != NULL && strncmp(Name, Text, Len) == 0;
}

STATIC BOOLEAN TypeNameIsInteger(CONST CHAR8 *Name, UINT32 NameLen)
{
    return TypeNameEquals(Name, NameLen, "int") || TypeNameEquals(Name, NameLen, "integer");
}

STATIC BOOLEAN TypeNameIsFloat(CONST CHAR8 *Name, UINT32 NameLen)
{
    return TypeNameEquals(Name, NameLen, "float") || TypeNameEquals(Name, NameLen, "double");
}

STATIC BOOLEAN TypeNameIsBool(CONST CHAR8 *Name, UINT32 NameLen)
{
    return TypeNameEquals(Name, NameLen, "bool") || TypeNameEquals(Name, NameLen, "boolean");
}

STATIC CONST CHAR8 *ValueTypeName(VALUE Value)
{
    switch (Value.Type)
    {
    case VALUE_INT:
        return "int";
    case VALUE_FLOAT:
        return "float";
    case VALUE_BOOL:
        return "bool";
    case VALUE_CHAR:
        return "char";
    case VALUE_STRING:
        return "string";
    case VALUE_ARRAY:
        return "array";
    case VALUE_POINTER:
        return "pointer";
    case VALUE_FUNCTION:
        return "function";
    case VALUE_TYPE_INFO:
        return "type";
    case VALUE_ENUM:
        return "enum";
    case VALUE_STRUCT:
        return "struct";
    case VALUE_VOID:
    default:
        return "void";
    }
}

STATIC VOID TypeMismatchError(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *TypeName, UINT32 TypeNameLen, VALUE Value)
{
    if (Value.Type == VALUE_ENUM)
    {
        fprintf(stderr, "nlang: \033[31merror\033[0m at line %u, col %u: type mismatch: expected '%.*s', got '%.*s'\n", Token.location.line, Token.location.column, (INT32)TypeNameLen, TypeName, (INT32)Value.As.Enum.TypeNameLen, Value.As.Enum.TypeName);
        DiagnosticPrintSourceLine(Interpreter, Token, "\033[31m");
        Interpreter->HadError = TRUE;
        return;
    }

    fprintf(stderr, "nlang: \033[31merror\033[0m at line %u, col %u: type mismatch: expected '%.*s', got '%s'\n", Token.location.line, Token.location.column, (INT32)TypeNameLen, TypeName, ValueTypeName(Value));
    DiagnosticPrintSourceLine(Interpreter, Token, "\033[31m");
    Interpreter->HadError = TRUE;
}

STATIC VOID ResolveTypeAlias(ENV *Env, CONST CHAR8 **TypeName, UINT32 *TypeNameLen)
{
    UINT32 Guard;

    for (Guard = 0; Guard < 32 && TypeName != NULL && TypeNameLen != NULL && *TypeName != NULL && *TypeNameLen > 0; Guard++)
    {
        SYMBOL *Symbol;

        Symbol = EnvFind(Env, *TypeName, *TypeNameLen);
        if (Symbol == NULL || Symbol->Value.Type != VALUE_TYPE_INFO || Symbol->Value.As.TypeInfo.Definition == NULL || Symbol->Value.As.TypeInfo.Definition->Type != AST_NODE_IDENTIFIER)
        {
            return;
        }

        *TypeName    = Symbol->Value.As.TypeInfo.Definition->Token.value;
        *TypeNameLen = Symbol->Value.As.TypeInfo.Definition->Token.ValueLen;
    }
}

STATIC BOOLEAN CoerceValueToDeclaredType(INTERPRETER *Interpreter, ENV *Env, TOKEN Token, CONST CHAR8 *TypeName, UINT32 TypeNameLen, VALUE *Value)
{
    CONST CHAR8 *EffectiveTypeName;
    UINT32       EffectiveTypeNameLen;

    if (TypeName == NULL || TypeNameLen == 0 || Value == NULL)
    {
        return TRUE;
    }

    EffectiveTypeName    = TypeName;
    EffectiveTypeNameLen = TypeNameLen;
    ResolveTypeAlias(Env, &EffectiveTypeName, &EffectiveTypeNameLen);

    if (TypeNameIsInteger(EffectiveTypeName, EffectiveTypeNameLen))
    {
        if (Value->Type == VALUE_INT)
        {
            return TRUE;
        }
        TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
        return FALSE;
    }

    if (TypeNameIsFloat(EffectiveTypeName, EffectiveTypeNameLen))
    {
        if (Value->Type == VALUE_FLOAT)
        {
            return TRUE;
        }
        if (Value->Type == VALUE_INT)
        {
            *Value = ValueFloat((FLOAT64)Value->As.Int);
            return TRUE;
        }
        TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
        return FALSE;
    }

    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "char"))
    {
        if (Value->Type == VALUE_CHAR)
        {
            return TRUE;
        }
        TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
        return FALSE;
    }

    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "string"))
    {
        if (Value->Type == VALUE_STRING)
        {
            return TRUE;
        }
        TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
        return FALSE;
    }

    if (TypeNameIsBool(EffectiveTypeName, EffectiveTypeNameLen))
    {
        if (Value->Type == VALUE_BOOL)
        {
            return TRUE;
        }
        TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
        return FALSE;
    }

    if (Value->Type == VALUE_ENUM && Value->As.Enum.TypeNameLen == EffectiveTypeNameLen && EffectiveTypeName != NULL && strncmp(Value->As.Enum.TypeName, EffectiveTypeName, EffectiveTypeNameLen) == 0)
    {
        return TRUE;
    }

    if (Value->Type == VALUE_STRUCT && Value->As.Struct.TypeNameLen == EffectiveTypeNameLen && EffectiveTypeName != NULL && strncmp(Value->As.Struct.TypeName, EffectiveTypeName, EffectiveTypeNameLen) == 0)
    {
        return TRUE;
    }

    TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
    return FALSE;
}

STATIC BOOLEAN TypeNameMatchesValue(ENV *Env, CONST CHAR8 *TypeName, UINT32 TypeNameLen, VALUE Value)
{
    CONST CHAR8 *EffectiveTypeName;
    UINT32       EffectiveTypeNameLen;

    if (TypeName == NULL || TypeNameLen == 0)
    {
        return TRUE;
    }

    EffectiveTypeName    = TypeName;
    EffectiveTypeNameLen = TypeNameLen;
    ResolveTypeAlias(Env, &EffectiveTypeName, &EffectiveTypeNameLen);

    if (Value.Type == VALUE_STRUCT)
    {
        return Value.As.Struct.TypeNameLen == EffectiveTypeNameLen && strncmp(Value.As.Struct.TypeName, EffectiveTypeName, EffectiveTypeNameLen) == 0;
    }

    if (Value.Type == VALUE_ENUM)
    {
        return Value.As.Enum.TypeNameLen == EffectiveTypeNameLen && strncmp(Value.As.Enum.TypeName, EffectiveTypeName, EffectiveTypeNameLen) == 0;
    }

    if (TypeNameIsInteger(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return Value.Type == VALUE_INT;
    }
    if (TypeNameIsFloat(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return Value.Type == VALUE_FLOAT;
    }
    if (TypeNameIsBool(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return Value.Type == VALUE_BOOL;
    }
    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "char"))
    {
        return Value.Type == VALUE_CHAR;
    }
    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "string"))
    {
        return Value.Type == VALUE_STRING;
    }

    return FALSE;
}

STATIC BOOLEAN CoerceStorageValue(INTERPRETER *Interpreter, ENV *Env, TOKEN Token, CONST CHAR8 *TypeName, UINT32 TypeNameLen, BOOLEAN IsPointerDecl, VALUE *Value)
{
    if (!IsPointerDecl)
    {
        return CoerceValueToDeclaredType(Interpreter, Env, Token, TypeName, TypeNameLen, Value);
    }

    if (Value == NULL || Value->Type != VALUE_POINTER)
    {
        InterpreterErrorAt(Interpreter, Token, "type mismatch: expected pointer value");
        return FALSE;
    }

    if (Value->As.Pointer.Slot == NULL)
    {
        return TRUE;
    }

    if (Value->As.Pointer.TypeName != NULL && Value->As.Pointer.TypeNameLen > 0)
    {
        CONST CHAR8 *EffectiveTypeName;
        UINT32       EffectiveTypeNameLen;
        CONST CHAR8 *PointerTypeName;
        UINT32       PointerTypeNameLen;

        EffectiveTypeName    = TypeName;
        EffectiveTypeNameLen = TypeNameLen;
        PointerTypeName      = Value->As.Pointer.TypeName;
        PointerTypeNameLen   = Value->As.Pointer.TypeNameLen;
        ResolveTypeAlias(Env, &EffectiveTypeName, &EffectiveTypeNameLen);
        ResolveTypeAlias(Env, &PointerTypeName, &PointerTypeNameLen);

        if (EffectiveTypeName == NULL || EffectiveTypeNameLen == 0 || (PointerTypeNameLen == EffectiveTypeNameLen && strncmp(PointerTypeName, EffectiveTypeName, EffectiveTypeNameLen) == 0))
        {
            return TRUE;
        }
    }
    else if (TypeNameMatchesValue(Env, TypeName, TypeNameLen, *Value->As.Pointer.Slot))
    {
        return TRUE;
    }

    TypeMismatchError(Interpreter, Token, TypeName, TypeNameLen, *Value);
    return FALSE;
}

STATIC VALUE DefaultValueForDeclaredType(INTERPRETER *Interpreter, ENV *Env, TOKEN TypeToken)
{
    SYMBOL *TypeSymbol;
    CONST CHAR8 *EffectiveTypeName;
    UINT32       EffectiveTypeNameLen;

    EffectiveTypeName    = TypeToken.value;
    EffectiveTypeNameLen = TypeToken.ValueLen;
    ResolveTypeAlias(Env, &EffectiveTypeName, &EffectiveTypeNameLen);

    if (TypeNameIsInteger(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return ValueInt(0);
    }
    if (TypeNameIsFloat(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return ValueFloat(0.0);
    }
    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "char"))
    {
        return ValueChar(0);
    }
    if (TypeNameEquals(EffectiveTypeName, EffectiveTypeNameLen, "string"))
    {
        return ValueString("", 0);
    }
    if (TypeNameIsBool(EffectiveTypeName, EffectiveTypeNameLen))
    {
        return ValueBool(FALSE);
    }

    TypeSymbol = EnvFind(Env, EffectiveTypeName, EffectiveTypeNameLen);
    if (TypeSymbol != NULL && TypeSymbol->Value.Type == VALUE_TYPE_INFO && TypeSymbol->Value.As.TypeInfo.Definition != NULL && TypeSymbol->Value.As.TypeInfo.Definition->Type == AST_NODE_ENUM && TypeSymbol->Value.As.TypeInfo.Definition->ChildCount > 0)
    {
        AST_NODE *Member;
        TOKEN     EnumTypeToken;

        Member                  = TypeSymbol->Value.As.TypeInfo.Definition->Children[0];
        EnumTypeToken           = TypeToken;
        EnumTypeToken.value     = TypeSymbol->Value.As.TypeInfo.Name;
        EnumTypeToken.ValueLen  = TypeSymbol->Value.As.TypeInfo.NameLen;
        return ValueEnum(EnumTypeToken, Member->Token, 0);
    }

    if (TypeSymbol != NULL && TypeSymbol->Value.Type == VALUE_TYPE_INFO && TypeSymbol->Value.As.TypeInfo.Definition != NULL && TypeSymbol->Value.As.TypeInfo.Definition->Type == AST_NODE_STRUCT)
    {
        TOKEN StructTypeToken;

        StructTypeToken           = TypeToken;
        StructTypeToken.value     = TypeSymbol->Value.As.TypeInfo.Name;
        StructTypeToken.ValueLen  = TypeSymbol->Value.As.TypeInfo.NameLen;
        return ValueStruct(Interpreter, Env, StructTypeToken, TypeSymbol->Value.As.TypeInfo.Definition);
    }

    return ValueVoid();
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
    case VALUE_TYPE_INFO:
        return TRUE;
    case VALUE_ENUM:
        return Value.As.Enum.Value != 0;
    case VALUE_STRUCT:
        return TRUE;
    case VALUE_VOID:
    default:
        return FALSE;
    }
}

STATIC BOOLEAN ValueIsNumeric(VALUE Value) { return Value.Type == VALUE_INT || Value.Type == VALUE_FLOAT || Value.Type == VALUE_BOOL || Value.Type == VALUE_CHAR || Value.Type == VALUE_ENUM; }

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
    case VALUE_ENUM:
        return (FLOAT64)Value.As.Enum.Value;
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
    case VALUE_ENUM:
        return Value.As.Enum.Value;
    case VALUE_INT:
    default:
        return Value.As.Int;
    }
}
