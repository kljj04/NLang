STATIC LVALUE MakeInvalidLValue(VOID)
{
    LVALUE LValue;

    memset(&LValue, 0, sizeof(LValue));
    return LValue;
}

STATIC LVALUE MakeLValue(VALUE *Slot, BOOLEAN IsConst, BOOLEAN IsPointerDecl, TOKEN Token)
{
    LVALUE LValue;

    LValue.Slot    = Slot;
    LValue.IsConst = IsConst;
    LValue.IsPointerDecl = IsPointerDecl;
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
        return MakeLValue(&Symbol->Value, Symbol->IsConst, Symbol->IsPointerDecl, Node->Token);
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

        return MakeLValue(&Base.Slot->As.Array.Items[Index], Base.IsConst, Base.IsPointerDecl, Node->Token);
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

        return MakeLValue(Pointer.As.Pointer.Slot, Pointer.As.Pointer.IsConst, Pointer.As.Pointer.IsPointerDecl, Node->Token);
    }

    InterpreterErrorAt(Interpreter, Node->Token, "expression is not assignable");
    return MakeInvalidLValue();
}

STATIC BOOLEAN IsIdentifierStart(CHAR8 Ch)
{
    return isalpha((unsigned char)Ch) || Ch == '_';
}

STATIC BOOLEAN IsIdentifierPart(CHAR8 Ch)
{
    return isalnum((unsigned char)Ch) || Ch == '_';
}

STATIC BOOLEAN IsInterpolationName(CONST CHAR8 *Text, UINT32 Len)
{
    UINT32 Index;

    if (Len == 0 || !IsIdentifierStart(Text[0]))
    {
        return FALSE;
    }

    for (Index = 1; Index < Len; Index++)
    {
        if (!IsIdentifierPart(Text[Index]))
        {
            return FALSE;
        }
    }

    return TRUE;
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
    case VALUE_VOID:
    default:
        InterpreterWriteString(Interpreter, "void");
        break;
    }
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
            while (End < Value.As.String.Len && Value.As.String.Data[End] != '>')
            {
                End++;
            }

            if (End < Value.As.String.Len && IsInterpolationName(Value.As.String.Data + Index + 1, End - Index - 1))
            {
                SYMBOL *Symbol;

                PrintEscapedString(Interpreter, Value.As.String.Data + SegmentStart, Index - SegmentStart);

                Symbol = EnvFind(Env, Value.As.String.Data + Index + 1, End - Index - 1);
                if (Symbol == NULL)
                {
                    InterpreterErrorAt(Interpreter, Token, "undefined interpolation symbol");
                    return;
                }

                PrintRawValue(Interpreter, Symbol->Value);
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

    *Target.Slot = Value;
    return Value;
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
        VALUE Argument;

        Argument = EvalExpression(Interpreter, Env, Call->Children[Index]);
        if (Interpreter->HadError)
        {
            break;
        }

        if (Argument.Type == VALUE_POINTER && (Function->Children[Index]->Flags & AST_NODE_FLAG_POINTER_DECL) == 0)
        {
            InterpreterWarningAt(Interpreter, Function->Children[Index]->Token, "passing pointer value to non-pointer parameter");
            InterpreterPointerDeclarationNote(Interpreter, Function->Children[Index]->Token);
        }

        EnvDefine(Interpreter, &CallEnv, Function->Children[Index]->Token, Argument, FALSE, (Function->Children[Index]->Flags & AST_NODE_FLAG_POINTER_DECL) != 0);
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

        return ValuePointer(Target.Slot, Target.IsConst, Target.IsPointerDecl);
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

        if (LeftValue.Slot == NULL || RightValue.Slot == NULL)
        {
            return ValueVoid();
        }

        if (LeftValue.IsConst || RightValue.IsConst)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "cannot swap const value");
            return ValueVoid();
        }

        Temp             = *LeftValue.Slot;
        *LeftValue.Slot  = *RightValue.Slot;
        *RightValue.Slot = Temp;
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
        return ValueBool(ValueAsFloat(Left) == ValueAsFloat(Right));
    case TOKEN_OP_NEQ:
        return ValueBool(ValueAsFloat(Left) != ValueAsFloat(Right));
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
        *Target.Slot = OldValue.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(OldValue) + 1.0) : ValueInt(ValueAsInt(OldValue) + 1);
    }
    else
    {
        *Target.Slot = OldValue.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(OldValue) - 1.0) : ValueInt(ValueAsInt(OldValue) - 1);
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
    {
        LVALUE Value = EvalLValue(Interpreter, Env, Node);
        return Value.Slot == NULL ? ValueVoid() : *Value.Slot;
    }
    default:
        InterpreterErrorAt(Interpreter, Node->Token, "invalid expression node");
        return ValueVoid();
    }
}
