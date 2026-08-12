STATIC LVALUE MakeInvalidLValue(VOID)
{
    LVALUE LValue;

    memset(&LValue, 0, sizeof(LValue));
    return LValue;
}

STATIC LVALUE MakeLValue(VALUE *Slot, BOOLEAN IsConst, BOOLEAN IsPointerDecl, CONST CHAR8 *TypeName, UINT32 TypeNameLen, TOKEN Token)
{
    LVALUE LValue;

    LValue.Slot    = Slot;
    LValue.IsConst = IsConst;
    LValue.IsPointerDecl = IsPointerDecl;
    LValue.TypeName = TypeName;
    LValue.TypeNameLen = TypeNameLen;
    LValue.Token   = Token;
    return LValue;
}

STATIC VOID WarnPointerToNonPointer(INTERPRETER *Interpreter, TOKEN Token, LVALUE Target, VALUE Value)
{
    if (Value.Type == VALUE_POINTER && !Target.IsPointerDecl)
    {
        InterpreterWarningAt(Interpreter, Token, "assigning pointer value to non-pointer variable");
        InterpreterPointerDeclarationNote(Interpreter, Target.Token);
    }
}

STATIC LVALUE StructMemberLValue(INTERPRETER *Interpreter, VALUE *StructSlot, BOOLEAN IsConst, TOKEN MemberToken)
{
    UINT32 Index;

    if (StructSlot == NULL || StructSlot->Type != VALUE_STRUCT)
    {
        InterpreterErrorAt(Interpreter, MemberToken, "member access target is not a struct");
        return MakeInvalidLValue();
    }

    for (Index = 0; Index < StructSlot->As.Struct.FieldCount; Index++)
    {
        if (StructSlot->As.Struct.FieldNameLens[Index] == MemberToken.ValueLen && strncmp(StructSlot->As.Struct.FieldNames[Index], MemberToken.value, MemberToken.ValueLen) == 0)
        {
            return MakeLValue(
                &StructSlot->As.Struct.Fields[Index],
                IsConst,
                StructSlot->As.Struct.FieldIsPointerDecl[Index],
                StructSlot->As.Struct.FieldTypeNames[Index],
                StructSlot->As.Struct.FieldTypeNameLens[Index],
                MemberToken
            );
        }
    }

    InterpreterErrorAt(Interpreter, MemberToken, "unknown struct member");
    return MakeInvalidLValue();
}

STATIC LVALUE EvalLValue(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    if (Node == NULL)
    {
        return MakeInvalidLValue();
    }

    if (Node->Type == AST_NODE_IDENTIFIER)
    {
        SYMBOL *Symbol = EnvFind(Env, Node->Token.value, Node->Token.ValueLen);
        if (Symbol == NULL)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "undefined symbol");
            return MakeInvalidLValue();
        }
        return MakeLValue(&Symbol->Value, Symbol->IsConst, Symbol->IsPointerDecl, Symbol->TypeName, Symbol->TypeNameLen, Node->Token);
    }

    if (Node->Type == AST_NODE_INDEX)
    {
        LVALUE Base;
        VALUE  IndexValue;
        INT64  Index;

        Base = EvalLValue(Interpreter, Env, Node->Left);
        if (Base.Slot == NULL)
        {
            return MakeInvalidLValue();
        }

        if (Base.Slot->Type != VALUE_ARRAY)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "index target is not an array");
            return MakeInvalidLValue();
        }

        IndexValue = EvalExpression(Interpreter, Env, Node->Right);
        if (Interpreter->HadError)
        {
            return MakeInvalidLValue();
        }

        if (!ValueIsNumeric(IndexValue))
        {
            InterpreterErrorAt(Interpreter, Node->Token, "array index must be numeric");
            return MakeInvalidLValue();
        }

        Index = ValueAsInt(IndexValue);
        if (Index < 0 || (UINT64)Index >= Base.Slot->As.Array.Len)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "array index out of bounds");
            return MakeInvalidLValue();
        }

        return MakeLValue(&Base.Slot->As.Array.Items[Index], Base.IsConst, Base.IsPointerDecl, NULL, 0, Node->Token);
    }

    if (Node->Type == AST_NODE_UNARY && Node->Token.type == TOKEN_OP_STAR)
    {
        VALUE Pointer;

        Pointer = EvalExpression(Interpreter, Env, Node->Left);
        if (Interpreter->HadError)
        {
            return MakeInvalidLValue();
        }

        if (Pointer.Type != VALUE_POINTER || Pointer.As.Pointer.Slot == NULL)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "cannot dereference non-pointer value");
            return MakeInvalidLValue();
        }

        return MakeLValue(Pointer.As.Pointer.Slot, Pointer.As.Pointer.IsConst, Pointer.As.Pointer.IsPointerDecl, Pointer.As.Pointer.TypeName, Pointer.As.Pointer.TypeNameLen, Node->Token);
    }

    if (Node->Type == AST_NODE_MEMBER)
    {
        TOKEN MemberToken;

        MemberToken = Node->Right != NULL ? Node->Right->Token : Node->Token;
        if (Node->Token.type == TOKEN_OP_ARROW)
        {
            VALUE Pointer;

            Pointer = EvalExpression(Interpreter, Env, Node->Left);
            if (Interpreter->HadError)
            {
                return MakeInvalidLValue();
            }
            if (Pointer.Type != VALUE_POINTER || Pointer.As.Pointer.Slot == NULL)
            {
                InterpreterErrorAt(Interpreter, Node->Token, "arrow target is not a pointer");
                return MakeInvalidLValue();
            }
            if (Pointer.As.Pointer.Slot->Type != VALUE_STRUCT)
            {
                InterpreterErrorAt(Interpreter, Node->Token, "arrow target is not a pointer to struct");
                return MakeInvalidLValue();
            }
            return StructMemberLValue(Interpreter, Pointer.As.Pointer.Slot, Pointer.As.Pointer.IsConst, MemberToken);
        }
        else
        {
            LVALUE Base;

            Base = EvalLValue(Interpreter, Env, Node->Left);
            if (Base.Slot == NULL)
            {
                return MakeInvalidLValue();
            }
            return StructMemberLValue(Interpreter, Base.Slot, Base.IsConst, MemberToken);
        }
    }

    InterpreterErrorAt(Interpreter, Node->Token, "expression is not assignable");
    return MakeInvalidLValue();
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

STATIC VOID InterpreterWriteChar(INTERPRETER *Interpreter, CHAR8 Ch)
{
    putchar((unsigned char)Ch);
    Interpreter->HasStdoutOutput = TRUE;
    Interpreter->LastStdoutChar  = Ch;
}

STATIC VOID InterpreterWriteBytes(INTERPRETER *Interpreter, CONST CHAR8 *Data, UINT32 Len)
{
    UINT32 Index;

    for (Index = 0; Index < Len; Index++)
    {
        InterpreterWriteChar(Interpreter, Data[Index]);
    }
}

STATIC VOID InterpreterWriteString(INTERPRETER *Interpreter, CONST CHAR8 *Data)
{
    InterpreterWriteBytes(Interpreter, Data, (UINT32)strlen(Data));
}

STATIC VOID PrintEscapedString(INTERPRETER *Interpreter, CONST CHAR8 *Data, UINT32 Len)
{
    UINT32 Index;

    for (Index = 0; Index < Len; Index++)
    {
        if (Data[Index] == '\\' && Index + 1 < Len)
        {
            InterpreterWriteChar(Interpreter, DecodeEscape(Data[Index + 1]));
            Index++;
            continue;
        }

        InterpreterWriteChar(Interpreter, Data[Index]);
    }
}

STATIC VOID PrintRawValue(INTERPRETER *Interpreter, VALUE Value)
{
    CHAR8 Buffer[128];

    switch (Value.Type)
    {
    case VALUE_INT:
        snprintf(Buffer, sizeof(Buffer), "%lld", (long long)Value.As.Int);
        InterpreterWriteString(Interpreter, Buffer);
        break;
    case VALUE_FLOAT:
        snprintf(Buffer, sizeof(Buffer), "%g", Value.As.Float);
        InterpreterWriteString(Interpreter, Buffer);
        break;
    case VALUE_BOOL:
        InterpreterWriteString(Interpreter, Value.As.Bool ? "TRUE" : "FALSE");
        break;
    case VALUE_CHAR:
        InterpreterWriteChar(Interpreter, Value.As.Char);
        break;
    case VALUE_STRING:
        PrintEscapedString(Interpreter, Value.As.String.Data, Value.As.String.Len);
        break;
    case VALUE_FUNCTION:
        if (Value.As.Function != NULL && Value.As.Function->Token.value != NULL)
        {
            InterpreterWriteString(Interpreter, "<function ");
            InterpreterWriteBytes(Interpreter, Value.As.Function->Token.value, Value.As.Function->Token.ValueLen);
            InterpreterWriteChar(Interpreter, '>');
        }
        else
        {
            InterpreterWriteString(Interpreter, "<function>");
        }
        break;
    case VALUE_ARRAY:
    {
        UINT32 Index;

        InterpreterWriteChar(Interpreter, '[');
        for (Index = 0; Index < Value.As.Array.Len; Index++)
        {
            if (Index > 0)
            {
                InterpreterWriteString(Interpreter, ", ");
            }
            PrintRawValue(Interpreter, Value.As.Array.Items[Index]);
        }
        InterpreterWriteChar(Interpreter, ']');
        break;
    }
    case VALUE_POINTER:
        snprintf(Buffer, sizeof(Buffer), "<ptr %p>", (void *)Value.As.Pointer.Slot);
        InterpreterWriteString(Interpreter, Buffer);
        break;
    case VALUE_TYPE_INFO:
        InterpreterWriteString(Interpreter, "<type ");
        InterpreterWriteBytes(Interpreter, Value.As.TypeInfo.Name, Value.As.TypeInfo.NameLen);
        InterpreterWriteChar(Interpreter, '>');
        break;
    case VALUE_ENUM:
        InterpreterWriteBytes(Interpreter, Value.As.Enum.TypeName, Value.As.Enum.TypeNameLen);
        InterpreterWriteChar(Interpreter, '.');
        InterpreterWriteBytes(Interpreter, Value.As.Enum.Name, Value.As.Enum.NameLen);
        break;
    case VALUE_STRUCT:
    {
        UINT32 Index;

        InterpreterWriteBytes(Interpreter, Value.As.Struct.TypeName, Value.As.Struct.TypeNameLen);
        InterpreterWriteString(Interpreter, "{ ");
        for (Index = 0; Index < Value.As.Struct.FieldCount; Index++)
        {
            if (Index > 0)
            {
                InterpreterWriteString(Interpreter, ", ");
            }
            InterpreterWriteBytes(Interpreter, Value.As.Struct.FieldNames[Index], Value.As.Struct.FieldNameLens[Index]);
            InterpreterWriteString(Interpreter, ": ");
            PrintRawValue(Interpreter, Value.As.Struct.Fields[Index]);
        }
        InterpreterWriteString(Interpreter, " }");
        break;
    }
    case VALUE_VOID:
    default:
        InterpreterWriteString(Interpreter, "void");
        break;
    }
}

STATIC BOOLEAN ValueEnumTypeEquals(VALUE Left, VALUE Right)
{
    return Left.As.Enum.TypeNameLen == Right.As.Enum.TypeNameLen && strncmp(Left.As.Enum.TypeName, Right.As.Enum.TypeName, Left.As.Enum.TypeNameLen) == 0;
}

STATIC BOOLEAN ValueEquals(VALUE Left, VALUE Right)
{
    if (Left.Type == VALUE_ENUM && Right.Type == VALUE_ENUM)
    {
        return ValueEnumTypeEquals(Left, Right) && Left.As.Enum.Value == Right.As.Enum.Value;
    }

    if (ValueIsNumeric(Left) && ValueIsNumeric(Right))
    {
        return ValueAsFloat(Left) == ValueAsFloat(Right);
    }

    return FALSE;
}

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

STATIC AST_NODE *ParseInterpolationExpression(INTERPRETER *Interpreter, TOKEN Token, CONST CHAR8 *Text, UINT32 Len, CHAR8 **OutSource)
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
        InterpreterErrorAt(Interpreter, Token, "out of memory");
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
        InterpreterErrorAt(Interpreter, Token, "invalid interpolation expression");
        return NULL;
    }

    Stmt = Program->Children[0];
    Call = Stmt->Left;
    if (Call == NULL || Call->Type != AST_NODE_CALL || Call->ChildCount != 1)
    {
        free(Source);
        AstFree(Program);
        InterpreterErrorAt(Interpreter, Token, "invalid interpolation expression");
        return NULL;
    }

    Expression        = Call->Children[0];
    Call->Children[0] = NULL;
    AstFree(Program);
    *OutSource = Source;
    return Expression;
}

STATIC VOID PrintInterpolatedString(INTERPRETER *Interpreter, ENV *Env, TOKEN Token, VALUE Value)
{
    UINT32 Index;
    UINT32 SegmentStart;

    Index        = 0;
    SegmentStart = 0;

    while (Index < Value.As.String.Len)
    {
        if (Value.As.String.Data[Index] == '<')
        {
            UINT32 End;

            End = Index + 1;
            End = FindInterpolationEnd(Value.As.String.Data, Value.As.String.Len, Index + 1);

            if (End < Value.As.String.Len)
            {
                AST_NODE *Expression;
                CHAR8    *ExpressionSource;
                VALUE     InterpolatedValue;

                PrintEscapedString(Interpreter, Value.As.String.Data + SegmentStart, Index - SegmentStart);

                ExpressionSource = NULL;
                Expression = ParseInterpolationExpression(Interpreter, Token, Value.As.String.Data + Index + 1, End - Index - 1, &ExpressionSource);
                if (Expression == NULL)
                {
                    return;
                }

                InterpolatedValue = EvalExpression(Interpreter, Env, Expression);
                if (!Interpreter->HadError)
                {
                    PrintRawValue(Interpreter, InterpolatedValue);
                }

                AstFree(Expression);
                free(ExpressionSource);
                if (Interpreter->HadError)
                {
                    return;
                }

                Index        = End + 1;
                SegmentStart = Index;
                continue;
            }
        }

        Index++;
    }

    PrintEscapedString(Interpreter, Value.As.String.Data + SegmentStart, Value.As.String.Len - SegmentStart);
}

STATIC VOID PrintValue(INTERPRETER *Interpreter, ENV *Env, TOKEN Token, VALUE Value)
{
    if (Value.Type == VALUE_STRING)
    {
        PrintInterpolatedString(Interpreter, Env, Token, Value);
        return;
    }

    PrintRawValue(Interpreter, Value);
}

STATIC VALUE ParseReadValue(INTERPRETER *Interpreter, TOKEN Token, CHAR8 *Buffer)
{
    CHAR8  *End;
    CHAR8  *Copy;
    FLOAT64 FloatValue;
    INT64   IntValue;
    UINT32  Len;

    Len = (UINT32)strlen(Buffer);
    while (Len > 0 && (Buffer[Len - 1] == '\n' || Buffer[Len - 1] == '\r'))
    {
        Buffer[--Len] = 0;
    }

    if (strcmp(Buffer, "TRUE") == 0)
    {
        return ValueBool(TRUE);
    }
    if (strcmp(Buffer, "FALSE") == 0)
    {
        return ValueBool(FALSE);
    }

    IntValue = strtoll(Buffer, &End, 10);
    if (End != Buffer && *End == 0)
    {
        return ValueInt(IntValue);
    }

    FloatValue = strtod(Buffer, &End);
    if (End != Buffer && *End == 0)
    {
        return ValueFloat(FloatValue);
    }

    Copy = (CHAR8 *)malloc((size_t)Len + 1);
    if (Copy == NULL)
    {
        InterpreterErrorAt(Interpreter, Token, "out of memory");
        return ValueVoid();
    }

    memcpy(Copy, Buffer, Len + 1);
    return ValueString(Copy, Len);
}

STATIC VALUE EvalBuiltinPrint(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    UINT32 Index;

    for (Index = 0; Index < Node->ChildCount && !Interpreter->HadError; Index++)
    {
        VALUE Value;

        if (Index > 0)
        {
            InterpreterWriteChar(Interpreter, ' ');
        }

        Value = EvalExpression(Interpreter, Env, Node->Children[Index]);
        if (Interpreter->HadError)
        {
            break;
        }

        PrintValue(Interpreter, Env, Node->Children[Index]->Token, Value);
    }

    fflush(stdout);

    return ValueVoid();
}

STATIC VALUE EvalBuiltinRead(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    CHAR8   Buffer[1024];
    LVALUE  Target;
    VALUE   Value;

    if (Node->ChildCount != 1)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "read expects one argument");
        return ValueVoid();
    }

    Target = EvalLValue(Interpreter, Env, Node->Children[0]);
    if (Target.Slot == NULL)
    {
        return ValueVoid();
    }

    if (Target.IsConst)
    {
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "cannot read into const value");
        return ValueVoid();
    }

    if (fgets(Buffer, sizeof(Buffer), stdin) == NULL)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "failed to read input");
        return ValueVoid();
    }

    Value = ParseReadValue(Interpreter, Node->Token, Buffer);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    if (!CoerceStorageValue(Interpreter, Env, Node->Children[0]->Token, Target.TypeName, Target.TypeNameLen, Target.IsPointerDecl, &Value))
    {
        return ValueVoid();
    }

    *Target.Slot = Value;
    return Value;
}

STATIC VALUE EvalBuiltinArgc(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    (VOID)Env;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 0, "argc"))
    {
        return ValueVoid();
    }

    return ValueInt(Interpreter->Argc);
}

STATIC VALUE EvalBuiltinArg(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE IndexValue;
    INT64 Index;

    (VOID)Env;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 1, "arg"))
    {
        return ValueVoid();
    }

    IndexValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ValueIsNumeric(IndexValue))
    {
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "arg index must be numeric");
        return ValueVoid();
    }

    Index = ValueAsInt(IndexValue);
    if (Index < 0 || Index >= Interpreter->Argc)
    {
        return ValueString("", 0);
    }

    return ValueString(Interpreter->Argv[Index], (UINT32)strlen(Interpreter->Argv[Index]));
}

STATIC BOOLEAN ExpectBuiltinArgCount(INTERPRETER *Interpreter, AST_NODE *Node, UINT32 Count, CONST CHAR8 *Name)
{
    CHAR8 Message[128];

    if (Node->ChildCount == Count)
    {
        return TRUE;
    }

    snprintf(Message, sizeof(Message), "%s expects %u argument%s", Name, Count, Count == 1 ? "" : "s");
    InterpreterErrorAt(Interpreter, Node->Token, Message);
    return FALSE;
}

STATIC BOOLEAN ExpectStringValue(INTERPRETER *Interpreter, TOKEN Token, VALUE Value, CONST CHAR8 *Name)
{
    CHAR8 Message[128];

    if (Value.Type == VALUE_STRING)
    {
        return TRUE;
    }

    snprintf(Message, sizeof(Message), "%s expects string argument", Name);
    InterpreterErrorAt(Interpreter, Token, Message);
    return FALSE;
}

STATIC CHAR8 *CopyStringValue(INTERPRETER *Interpreter, TOKEN Token, VALUE Value)
{
    CHAR8 *Copy;

    Copy = (CHAR8 *)malloc((size_t)Value.As.String.Len + 1);
    if (Copy == NULL)
    {
        InterpreterErrorAt(Interpreter, Token, "out of memory");
        return NULL;
    }

    memcpy(Copy, Value.As.String.Data, Value.As.String.Len);
    Copy[Value.As.String.Len] = 0;
    return Copy;
}

STATIC VALUE EvalBuiltinReadFile(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE  PathValue;
    CHAR8 *Path;
    FILE  *File;
    long   FileSize;
    CHAR8 *Buffer;
    size_t ReadSize;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 1, "readfile"))
    {
        return ValueVoid();
    }

    PathValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[0]->Token, PathValue, "readfile"))
    {
        return ValueVoid();
    }

    Path = CopyStringValue(Interpreter, Node->Children[0]->Token, PathValue);
    if (Path == NULL)
    {
        return ValueVoid();
    }

    File = fopen(Path, "rb");
    if (File == NULL)
    {
        free(Path);
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "failed to open file");
        return ValueVoid();
    }

    if (fseek(File, 0, SEEK_END) != 0)
    {
        fclose(File);
        free(Path);
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "failed to seek file");
        return ValueVoid();
    }

    FileSize = ftell(File);
    if (FileSize < 0)
    {
        fclose(File);
        free(Path);
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "failed to get file size");
        return ValueVoid();
    }

    if (fseek(File, 0, SEEK_SET) != 0)
    {
        fclose(File);
        free(Path);
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "failed to rewind file");
        return ValueVoid();
    }

    Buffer = (CHAR8 *)malloc((size_t)FileSize + 1);
    if (Buffer == NULL)
    {
        fclose(File);
        free(Path);
        InterpreterErrorAt(Interpreter, Node->Token, "out of memory");
        return ValueVoid();
    }

    ReadSize = fread(Buffer, 1, (size_t)FileSize, File);
    fclose(File);
    free(Path);
    if (ReadSize != (size_t)FileSize)
    {
        free(Buffer);
        InterpreterErrorAt(Interpreter, Node->Token, "failed to read file");
        return ValueVoid();
    }

    Buffer[FileSize] = 0;
    return ValueString(Buffer, (UINT32)FileSize);
}

STATIC VALUE EvalBuiltinWriteLikeFile(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node, CONST CHAR8 *Name, CONST CHAR8 *Mode)
{
    VALUE  PathValue;
    VALUE  DataValue;
    CHAR8 *Path;
    FILE  *File;
    size_t Written;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 2, Name))
    {
        return ValueVoid();
    }

    PathValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[0]->Token, PathValue, Name))
    {
        return ValueVoid();
    }

    DataValue = EvalExpression(Interpreter, Env, Node->Children[1]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[1]->Token, DataValue, Name))
    {
        return ValueVoid();
    }

    Path = CopyStringValue(Interpreter, Node->Children[0]->Token, PathValue);
    if (Path == NULL)
    {
        return ValueVoid();
    }

    File = fopen(Path, Mode);
    free(Path);
    if (File == NULL)
    {
        InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "failed to open file");
        return ValueBool(FALSE);
    }

    Written = fwrite(DataValue.As.String.Data, 1, DataValue.As.String.Len, File);
    fclose(File);
    if (Written != DataValue.As.String.Len)
    {
        InterpreterErrorAt(Interpreter, Node->Children[1]->Token, "failed to write file");
        return ValueBool(FALSE);
    }

    return ValueBool(TRUE);
}

STATIC VALUE EvalBuiltinExists(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE  PathValue;
    CHAR8 *Path;
    FILE  *File;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 1, "exists"))
    {
        return ValueVoid();
    }

    PathValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[0]->Token, PathValue, "exists"))
    {
        return ValueVoid();
    }

    Path = CopyStringValue(Interpreter, Node->Children[0]->Token, PathValue);
    if (Path == NULL)
    {
        return ValueVoid();
    }

    File = fopen(Path, "rb");
    free(Path);
    if (File == NULL)
    {
        return ValueBool(FALSE);
    }

    fclose(File);
    return ValueBool(TRUE);
}

STATIC VALUE EvalBuiltinLen(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE Value;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 1, "len"))
    {
        return ValueVoid();
    }

    Value = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    if (Value.Type == VALUE_STRING)
    {
        return ValueInt(Value.As.String.Len);
    }
    if (Value.Type == VALUE_ARRAY)
    {
        return ValueInt(Value.As.Array.Len);
    }

    InterpreterErrorAt(Interpreter, Node->Children[0]->Token, "len expects string or array argument");
    return ValueVoid();
}

STATIC VALUE EvalBuiltinCharAt(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE StringValue;
    VALUE IndexValue;
    INT64 Index;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 2, "charat"))
    {
        return ValueVoid();
    }

    StringValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[0]->Token, StringValue, "charat"))
    {
        return ValueVoid();
    }

    IndexValue = EvalExpression(Interpreter, Env, Node->Children[1]);
    if (Interpreter->HadError || !ValueIsNumeric(IndexValue))
    {
        InterpreterErrorAt(Interpreter, Node->Children[1]->Token, "charat index must be numeric");
        return ValueVoid();
    }

    Index = ValueAsInt(IndexValue);
    if (Index < 0 || (UINT64)Index >= StringValue.As.String.Len)
    {
        InterpreterErrorAt(Interpreter, Node->Children[1]->Token, "charat index out of bounds");
        return ValueVoid();
    }

    return ValueChar(StringValue.As.String.Data[Index]);
}

STATIC VALUE EvalBuiltinSubstr(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE  StringValue;
    VALUE  StartValue;
    VALUE  CountValue;
    INT64  Start;
    INT64  Count;
    CHAR8 *Copy;

    if (!ExpectBuiltinArgCount(Interpreter, Node, 3, "substr"))
    {
        return ValueVoid();
    }

    StringValue = EvalExpression(Interpreter, Env, Node->Children[0]);
    if (Interpreter->HadError || !ExpectStringValue(Interpreter, Node->Children[0]->Token, StringValue, "substr"))
    {
        return ValueVoid();
    }

    StartValue = EvalExpression(Interpreter, Env, Node->Children[1]);
    CountValue = EvalExpression(Interpreter, Env, Node->Children[2]);
    if (Interpreter->HadError || !ValueIsNumeric(StartValue) || !ValueIsNumeric(CountValue))
    {
        InterpreterErrorAt(Interpreter, Node->Token, "substr start and count must be numeric");
        return ValueVoid();
    }

    Start = ValueAsInt(StartValue);
    Count = ValueAsInt(CountValue);
    if (Start < 0 || Count < 0 || (UINT64)Start > StringValue.As.String.Len || (UINT64)(Start + Count) > StringValue.As.String.Len)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "substr range out of bounds");
        return ValueVoid();
    }

    Copy = (CHAR8 *)malloc((size_t)Count + 1);
    if (Copy == NULL)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "out of memory");
        return ValueVoid();
    }

    memcpy(Copy, StringValue.As.String.Data + Start, (size_t)Count);
    Copy[Count] = 0;
    return ValueString(Copy, (UINT32)Count);
}

STATIC VALUE EvalUserFunction(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Call, VALUE FunctionValue)
{
    AST_NODE *Function;
    ENV       CallEnv;
    VALUE     Result;
    VALUE     SavedReturnValue;
    UINT32    Index;

    Function = FunctionValue.As.Function;
    if (Function == NULL)
    {
        InterpreterErrorAt(Interpreter, Call->Token, "invalid function value");
        return ValueVoid();
    }

    if (Call->ChildCount != Function->ChildCount)
    {
        InterpreterErrorAt(Interpreter, Call->Token, "function argument count mismatch");
        return ValueVoid();
    }

    memset(&CallEnv, 0, sizeof(CallEnv));
    CallEnv.Parent = Env;

    for (Index = 0; Index < Call->ChildCount && !Interpreter->HadError; Index++)
    {
        AST_NODE *Param;
        VALUE Argument;
        BOOLEAN HasDeclaredType;
        TOKEN DeclaredType;

        Param = Function->Children[Index];
        Argument = EvalExpression(Interpreter, Env, Call->Children[Index]);
        if (Interpreter->HadError)
        {
            break;
        }

        if (Argument.Type == VALUE_POINTER && (Param->Flags & AST_NODE_FLAG_POINTER_DECL) == 0)
        {
            InterpreterWarningAt(Interpreter, Param->Token, "passing pointer value to non-pointer parameter");
            InterpreterPointerDeclarationNote(Interpreter, Param->Token);
        }

        memset(&DeclaredType, 0, sizeof(DeclaredType));
        HasDeclaredType = Param->Left != NULL && Param->Left->Type == AST_NODE_IDENTIFIER && !TokenEquals(&Param->Left->Token, "set");
        if (HasDeclaredType)
        {
            DeclaredType = Param->Left->Token;
            if (!CoerceStorageValue(Interpreter, Env, Call->Children[Index]->Token, DeclaredType.value, DeclaredType.ValueLen, (Param->Flags & AST_NODE_FLAG_POINTER_DECL) != 0, &Argument))
            {
                break;
            }
        }

        EnvDefineTyped(Interpreter, &CallEnv, Param->Token, Argument, FALSE, (Param->Flags & AST_NODE_FLAG_POINTER_DECL) != 0, HasDeclaredType ? DeclaredType.value : NULL, HasDeclaredType ? DeclaredType.ValueLen : 0);
    }

    if (Interpreter->HadError)
    {
        EnvFree(&CallEnv);
        return ValueVoid();
    }

    Result           = ValueVoid();
    SavedReturnValue = Interpreter->ReturnValue;
    Interpreter->ReturnValue = ValueVoid();
    Interpreter->FunctionDepth++;

    ExecuteBlock(Interpreter, &CallEnv, Function->Right);

    Interpreter->FunctionDepth--;
    if (Interpreter->Signal == SIGNAL_RETURN)
    {
        Result              = Interpreter->ReturnValue;
        Interpreter->Signal = SIGNAL_NONE;
    }

    Interpreter->ReturnValue = SavedReturnValue;
    EnvFree(&CallEnv);
    return Result;
}

STATIC VALUE EvalCall(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    if (Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER)
    {
        SYMBOL *Symbol;

        if (TokenEquals(&Node->Left->Token, "print"))
        {
            return EvalBuiltinPrint(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "read"))
        {
            return EvalBuiltinRead(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "argc"))
        {
            return EvalBuiltinArgc(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "arg"))
        {
            return EvalBuiltinArg(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "readfile"))
        {
            return EvalBuiltinReadFile(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "writefile"))
        {
            return EvalBuiltinWriteLikeFile(Interpreter, Env, Node, "writefile", "wb");
        }
        if (TokenEquals(&Node->Left->Token, "appendfile"))
        {
            return EvalBuiltinWriteLikeFile(Interpreter, Env, Node, "appendfile", "ab");
        }
        if (TokenEquals(&Node->Left->Token, "exists"))
        {
            return EvalBuiltinExists(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "len"))
        {
            return EvalBuiltinLen(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "charat"))
        {
            return EvalBuiltinCharAt(Interpreter, Env, Node);
        }
        if (TokenEquals(&Node->Left->Token, "substr"))
        {
            return EvalBuiltinSubstr(Interpreter, Env, Node);
        }

        Symbol = EnvFind(Env, Node->Left->Token.value, Node->Left->Token.ValueLen);
        if (Symbol == NULL)
        {
            InterpreterErrorAt(Interpreter, Node->Left->Token, "undefined function");
            return ValueVoid();
        }

        if (Symbol->Value.Type != VALUE_FUNCTION)
        {
            InterpreterErrorAt(Interpreter, Node->Left->Token, "value is not callable");
            return ValueVoid();
        }

        return EvalUserFunction(Interpreter, Env, Node, Symbol->Value);
    }

    InterpreterErrorAt(Interpreter, Node->Token, "function calls are not implemented yet");
    return ValueVoid();
}

STATIC VALUE EvalLiteral(AST_NODE *Node)
{
    CHAR8  Buffer[128];
    UINT32 Len;

    switch (Node->Type)
    {
    case AST_NODE_INTEGER:
        Len = Node->Token.ValueLen < sizeof(Buffer) - 1 ? Node->Token.ValueLen : sizeof(Buffer) - 1;
        memcpy(Buffer, Node->Token.value, Len);
        Buffer[Len] = 0;
        return ValueInt(strtoll(Buffer, NULL, 10));
    case AST_NODE_FLOAT:
        Len = Node->Token.ValueLen < sizeof(Buffer) - 1 ? Node->Token.ValueLen : sizeof(Buffer) - 1;
        memcpy(Buffer, Node->Token.value, Len);
        Buffer[Len] = 0;
        return ValueFloat(strtod(Buffer, NULL));
    case AST_NODE_STRING:
        return ValueString(Node->Token.value, Node->Token.ValueLen);
    case AST_NODE_CHAR:
        if (Node->Token.ValueLen >= 2 && Node->Token.value[0] == '\\')
        {
            switch (Node->Token.value[1])
            {
            case 'n':
                return ValueChar('\n');
            case 't':
                return ValueChar('\t');
            case 'b':
                return ValueChar('\b');
            case 'a':
                return ValueChar('\a');
            case 'v':
                return ValueChar('\v');
            case 'r':
                return ValueChar('\r');
            case '\\':
                return ValueChar('\\');
            case '"':
                return ValueChar('"');
            case '\'':
                return ValueChar('\'');
            default:
                return ValueChar(Node->Token.value[1]);
            }
        }
        return ValueChar(Node->Token.ValueLen == 0 ? 0 : Node->Token.value[0]);
    case AST_NODE_BOOLEAN:
        return ValueBool(TokenEquals(&Node->Token, "TRUE"));
    default:
        return ValueVoid();
    }
}

STATIC VALUE EvalArrayLiteral(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE  Array;
    UINT32 Index;

    Array = ValueArray(Interpreter, Node->Token, Node->ChildCount);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    for (Index = 0; Index < Node->ChildCount && !Interpreter->HadError; Index++)
    {
        Array.As.Array.Items[Index] = EvalExpression(Interpreter, Env, Node->Children[Index]);
    }

    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    return Array;
}

STATIC BOOLEAN IsLoopStepLiteral(AST_NODE *Node)
{
    if (Node == NULL)
    {
        return FALSE;
    }

    if (Node->Type == AST_NODE_INTEGER || Node->Type == AST_NODE_FLOAT)
    {
        return TRUE;
    }

    if (Node->Type == AST_NODE_UNARY && (Node->Token.type == TOKEN_OP_PLUS || Node->Token.type == TOKEN_OP_MINUS))
    {
        return Node->Left != NULL && (Node->Left->Type == AST_NODE_INTEGER || Node->Left->Type == AST_NODE_FLOAT);
    }

    return FALSE;
}

STATIC VALUE EvalUnary(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE Right;

    if (Node->Token.type == TOKEN_OP_BIT_AND)
    {
        LVALUE Target;

        Target = EvalLValue(Interpreter, Env, Node->Left);
        if (Target.Slot == NULL)
        {
            return ValueVoid();
        }

        return ValuePointer(Target.Slot, Target.IsConst, Target.IsPointerDecl, Target.TypeName, Target.TypeNameLen);
    }

    Right = EvalExpression(Interpreter, Env, Node->Left);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    switch (Node->Token.type)
    {
    case TOKEN_OP_NOT:
        return ValueBool(!ValueTruthy(Right));
    case TOKEN_OP_BIT_NOT:
        return ValueInt(~ValueAsInt(Right));
    case TOKEN_OP_PLUS:
        return Right;
    case TOKEN_OP_MINUS:
        return Right.Type == VALUE_FLOAT ? ValueFloat(-ValueAsFloat(Right)) : ValueInt(-ValueAsInt(Right));
    case TOKEN_OP_STAR:
        if (Right.Type != VALUE_POINTER || Right.As.Pointer.Slot == NULL)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "cannot dereference non-pointer value");
            return ValueVoid();
        }
        return *Right.As.Pointer.Slot;
    default:
        InterpreterErrorAt(Interpreter, Node->Token, "unsupported unary operator");
        return ValueVoid();
    }
}

STATIC VALUE EvalBinary(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE Left;
    VALUE Right;

    if (Node->Token.type == TOKEN_OP_AND)
    {
        Left = EvalExpression(Interpreter, Env, Node->Left);
        return ValueBool(ValueTruthy(Left) && ValueTruthy(EvalExpression(Interpreter, Env, Node->Right)));
    }

    if (Node->Token.type == TOKEN_OP_OR)
    {
        Left = EvalExpression(Interpreter, Env, Node->Left);
        return ValueBool(ValueTruthy(Left) || ValueTruthy(EvalExpression(Interpreter, Env, Node->Right)));
    }

    Left  = EvalExpression(Interpreter, Env, Node->Left);
    Right = EvalExpression(Interpreter, Env, Node->Right);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    if (Node->Token.type == TOKEN_OP_SWAP)
    {
        LVALUE LeftValue  = EvalLValue(Interpreter, Env, Node->Left);
        LVALUE RightValue = EvalLValue(Interpreter, Env, Node->Right);
        VALUE  Temp;
        VALUE  NewLeft;
        VALUE  NewRight;

        if (LeftValue.Slot == NULL || RightValue.Slot == NULL)
        {
            return ValueVoid();
        }

        if (LeftValue.IsConst || RightValue.IsConst)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "cannot swap const value");
            return ValueVoid();
        }

        Temp     = *LeftValue.Slot;
        NewLeft  = *RightValue.Slot;
        NewRight = Temp;
        if (!CoerceStorageValue(Interpreter, Env, Node->Token, LeftValue.TypeName, LeftValue.TypeNameLen, LeftValue.IsPointerDecl, &NewLeft) || !CoerceStorageValue(Interpreter, Env, Node->Token, RightValue.TypeName, RightValue.TypeNameLen, RightValue.IsPointerDecl, &NewRight))
        {
            return ValueVoid();
        }

        *LeftValue.Slot  = NewLeft;
        *RightValue.Slot = NewRight;
        return ValueVoid();
    }

    if (!ValueIsNumeric(Left) || !ValueIsNumeric(Right))
    {
        InterpreterErrorAt(Interpreter, Node->Token, "operator requires numeric values");
        return ValueVoid();
    }

    switch (Node->Token.type)
    {
    case TOKEN_OP_PLUS:
        return Left.Type == VALUE_FLOAT || Right.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(Left) + ValueAsFloat(Right)) : ValueInt(ValueAsInt(Left) + ValueAsInt(Right));
    case TOKEN_OP_MINUS:
        return Left.Type == VALUE_FLOAT || Right.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(Left) - ValueAsFloat(Right)) : ValueInt(ValueAsInt(Left) - ValueAsInt(Right));
    case TOKEN_OP_STAR:
        return Left.Type == VALUE_FLOAT || Right.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(Left) * ValueAsFloat(Right)) : ValueInt(ValueAsInt(Left) * ValueAsInt(Right));
    case TOKEN_OP_SLASH:
        if (ValueAsFloat(Right) == 0.0)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "division by zero");
            return ValueVoid();
        }
        return ValueFloat(ValueAsFloat(Left) / ValueAsFloat(Right));
    case TOKEN_OP_PERCENT:
        if (ValueAsInt(Right) == 0)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "modulo by zero");
            return ValueVoid();
        }
        return ValueInt(ValueAsInt(Left) % ValueAsInt(Right));
    case TOKEN_OP_EQ:
        return ValueBool(ValueEquals(Left, Right));
    case TOKEN_OP_NEQ:
        return ValueBool(!ValueEquals(Left, Right));
    case TOKEN_OP_LT:
        return ValueBool(ValueAsFloat(Left) < ValueAsFloat(Right));
    case TOKEN_OP_GT:
        return ValueBool(ValueAsFloat(Left) > ValueAsFloat(Right));
    case TOKEN_OP_LTE:
        return ValueBool(ValueAsFloat(Left) <= ValueAsFloat(Right));
    case TOKEN_OP_GTE:
        return ValueBool(ValueAsFloat(Left) >= ValueAsFloat(Right));
    case TOKEN_OP_BIT_AND:
        return ValueInt(ValueAsInt(Left) & ValueAsInt(Right));
    case TOKEN_OP_BIT_OR:
        return ValueInt(ValueAsInt(Left) | ValueAsInt(Right));
    case TOKEN_OP_BIT_XOR:
        return ValueInt(ValueAsInt(Left) ^ ValueAsInt(Right));
    case TOKEN_OP_NAND:
        return ValueInt(~(ValueAsInt(Left) & ValueAsInt(Right)));
    case TOKEN_OP_NOR:
        return ValueInt(~(ValueAsInt(Left) | ValueAsInt(Right)));
    case TOKEN_OP_LSHIFT:
        return ValueInt(ValueAsInt(Left) << ValueAsInt(Right));
    case TOKEN_OP_RSHIFT:
        return ValueInt(ValueAsInt(Left) >> ValueAsInt(Right));
    case TOKEN_OP_RLSHIFT:
    {
        UINT64 Shift = (UINT64)ValueAsInt(Right) & 63;
        UINT64 Bits  = (UINT64)ValueAsInt(Left);
        return ValueInt((INT64)(Shift == 0 ? Bits : ((Bits << Shift) | (Bits >> (64 - Shift)))));
    }
    case TOKEN_OP_RRSHIFT:
    {
        UINT64 Shift = (UINT64)ValueAsInt(Right) & 63;
        UINT64 Bits  = (UINT64)ValueAsInt(Left);
        return ValueInt((INT64)(Shift == 0 ? Bits : ((Bits >> Shift) | (Bits << (64 - Shift)))));
    }
    default:
        InterpreterErrorAt(Interpreter, Node->Token, "unsupported binary operator");
        return ValueVoid();
    }
}

STATIC VALUE EvalAssign(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    LVALUE Target;
    VALUE  Value;

    Target = EvalLValue(Interpreter, Env, Node->Left);
    if (Target.Slot == NULL)
    {
        return ValueVoid();
    }

    if (Target.IsConst)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "cannot assign to const value");
        return ValueVoid();
    }

    Value        = EvalExpression(Interpreter, Env, Node->Right);
    if (Interpreter->HadError)
    {
        return ValueVoid();
    }

    WarnPointerToNonPointer(Interpreter, Target.Token, Target, Value);
    if (!CoerceStorageValue(Interpreter, Env, Node->Token, Target.TypeName, Target.TypeNameLen, Target.IsPointerDecl, &Value))
    {
        return ValueVoid();
    }

    *Target.Slot = Value;
    return Value;
}

STATIC VALUE EvalPostfix(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    LVALUE Target;
    VALUE  OldValue;

    Target = EvalLValue(Interpreter, Env, Node->Left);
    if (Target.Slot == NULL)
    {
        return ValueVoid();
    }

    if (Target.IsConst)
    {
        InterpreterErrorAt(Interpreter, Node->Token, "cannot modify const value");
        return ValueVoid();
    }

    OldValue = *Target.Slot;
    if (Node->Token.type == TOKEN_OP_INCREMENT)
    {
        VALUE NewValue = OldValue.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(OldValue) + 1.0) : ValueInt(ValueAsInt(OldValue) + 1);
        if (!CoerceStorageValue(Interpreter, Env, Node->Token, Target.TypeName, Target.TypeNameLen, Target.IsPointerDecl, &NewValue))
        {
            return ValueVoid();
        }
        *Target.Slot = NewValue;
    }
    else
    {
        VALUE NewValue = OldValue.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(OldValue) - 1.0) : ValueInt(ValueAsInt(OldValue) - 1);
        if (!CoerceStorageValue(Interpreter, Env, Node->Token, Target.TypeName, Target.TypeNameLen, Target.IsPointerDecl, &NewValue))
        {
            return ValueVoid();
        }
        *Target.Slot = NewValue;
    }

    return OldValue;
}

STATIC VALUE EvalExpression(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    SYMBOL *Symbol;

    if (Node == NULL)
    {
        return ValueVoid();
    }

    switch (Node->Type)
    {
    case AST_NODE_INTEGER:
    case AST_NODE_FLOAT:
    case AST_NODE_STRING:
    case AST_NODE_CHAR:
    case AST_NODE_BOOLEAN:
        return EvalLiteral(Node);
    case AST_NODE_ARRAY:
        return EvalArrayLiteral(Interpreter, Env, Node);
    case AST_NODE_IDENTIFIER:
        Symbol = EnvFind(Env, Node->Token.value, Node->Token.ValueLen);
        if (Symbol == NULL)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "undefined symbol");
            return ValueVoid();
        }
        return Symbol->Value;
    case AST_NODE_UNARY:
        return EvalUnary(Interpreter, Env, Node);
    case AST_NODE_BINARY:
        return EvalBinary(Interpreter, Env, Node);
    case AST_NODE_ASSIGN:
        return EvalAssign(Interpreter, Env, Node);
    case AST_NODE_POSTFIX:
        return EvalPostfix(Interpreter, Env, Node);
    case AST_NODE_CALL:
        return EvalCall(Interpreter, Env, Node);
    case AST_NODE_INDEX:
    case AST_NODE_MEMBER:
    {
        LVALUE Value = EvalLValue(Interpreter, Env, Node);
        return Value.Slot == NULL ? ValueVoid() : *Value.Slot;
    }
    default:
        InterpreterErrorAt(Interpreter, Node->Token, "invalid expression node");
        return ValueVoid();
    }
}
