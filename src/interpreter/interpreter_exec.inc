STATIC VOID ExecuteBlock(INTERPRETER *Interpreter, ENV *Parent, AST_NODE *Block)
{
    ENV    Env;
    UINT32 Index;

    Env.Symbols = NULL;
    Env.Parent  = Parent;

    for (Index = 0; Index < Block->ChildCount && !Interpreter->HadError && Interpreter->Signal == SIGNAL_NONE; Index++)
    {
        ExecuteStatement(Interpreter, &Env, Block->Children[Index]);
    }

    EnvFree(&Env);
}

STATIC VOID ExecuteVarDecl(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node, BOOLEAN IsConst)
{
    UINT32 Index;
    INT64  ArrayLen;
    VALUE  Value;
    VALUE  SizeValue;
    TOKEN  DeclaredType;
    BOOLEAN HasDeclaredType;

    memset(&DeclaredType, 0, sizeof(DeclaredType));
    HasDeclaredType = Node->Left != NULL && Node->Left->Type == AST_NODE_IDENTIFIER;
    if (HasDeclaredType)
    {
        DeclaredType = Node->Left->Token;
    }

    for (Index = 0; Index < Node->ChildCount && !Interpreter->HadError; Index++)
    {
        BOOLEAN IsArrayDecl;
        BOOLEAN IsPointerDecl;

        IsArrayDecl = Node->Children[Index]->Left != NULL && Node->Children[Index]->Left->Type == AST_NODE_ARRAY;
        IsPointerDecl = (Node->Children[Index]->Flags & AST_NODE_FLAG_POINTER_DECL) != 0;
        Value = HasDeclaredType ? DefaultValueForDeclaredType(Interpreter, Env, DeclaredType) : ValueInt(0);

        if (IsPointerDecl && !IsArrayDecl && Node->Children[Index]->Right == NULL)
        {
            Value = ValuePointer(NULL, FALSE, TRUE, HasDeclaredType ? DeclaredType.value : NULL, HasDeclaredType ? DeclaredType.ValueLen : 0);
        }

        if (IsArrayDecl)
        {
            if (Node->Children[Index]->Right != NULL)
            {
                Value = EvalExpression(Interpreter, Env, Node->Children[Index]->Right);
                if (!Interpreter->HadError && Value.Type != VALUE_ARRAY)
                {
                    InterpreterErrorAt(Interpreter, Node->Children[Index]->Token, "array initializer must be an array");
                }
            }
            else if (Node->Children[Index]->Left->Left != NULL)
            {
                SizeValue = EvalExpression(Interpreter, Env, Node->Children[Index]->Left->Left);
                if (!Interpreter->HadError && !ValueIsNumeric(SizeValue))
                {
                    InterpreterErrorAt(Interpreter, Node->Children[Index]->Left->Token, "array size must be numeric");
                }
                ArrayLen = ValueAsInt(SizeValue);
                if (!Interpreter->HadError && ArrayLen < 0)
                {
                    InterpreterErrorAt(Interpreter, Node->Children[Index]->Left->Token, "array size cannot be negative");
                }
                if (!Interpreter->HadError)
                {
                    Value = ValueArray(Interpreter, Node->Children[Index]->Left->Token, (UINT32)ArrayLen);
                }
            }
            else
            {
                Value = ValueArray(Interpreter, Node->Children[Index]->Left->Token, 0);
            }
        }
        else if (Node->Children[Index]->Right != NULL)
        {
            Value = EvalExpression(Interpreter, Env, Node->Children[Index]->Right);
        }

        if (Interpreter->HadError)
        {
            break;
        }

        if (Value.Type == VALUE_POINTER && !IsPointerDecl)
        {
            InterpreterWarningAt(Interpreter, Node->Children[Index]->Token, "initializing non-pointer variable with pointer value");
            InterpreterPointerDeclarationNote(Interpreter, Node->Children[Index]->Token);
        }

        if (HasDeclaredType && !IsArrayDecl && !CoerceStorageValue(Interpreter, Env, Node->Children[Index]->Right != NULL ? Node->Children[Index]->Right->Token : Node->Children[Index]->Token, DeclaredType.value, DeclaredType.ValueLen, IsPointerDecl, &Value))
        {
            break;
        }

        EnvDefineTyped(Interpreter, Env, Node->Children[Index]->Token, Value, IsConst, IsPointerDecl, HasDeclaredType && !IsArrayDecl ? DeclaredType.value : NULL, HasDeclaredType && !IsArrayDecl ? DeclaredType.ValueLen : 0);
    }
}

STATIC VOID ExecuteTypeDecl(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    INT64  NextEnumValue;
    UINT32 Index;

    if ((Node->Flags & AST_NODE_FLAG_TYPE_REGISTERED) != 0)
    {
        EnvDefine(Interpreter, Env, Node->Token, ValueTypeInfo(Node->Token, Node->Left), TRUE, FALSE);
    }

    if (Interpreter->HadError || Node->Left == NULL || Node->Left->Type != AST_NODE_ENUM)
    {
        return;
    }

    NextEnumValue = 0;
    for (Index = 0; Index < Node->Left->ChildCount && !Interpreter->HadError; Index++)
    {
        AST_NODE *Member;
        INT64     MemberValue;

        Member      = Node->Left->Children[Index];
        MemberValue = NextEnumValue;

        if (Member->Right != NULL)
        {
            VALUE ExplicitValue;

            ExplicitValue = EvalExpression(Interpreter, Env, Member->Right);
            if (Interpreter->HadError)
            {
                break;
            }
            if (!ValueIsNumeric(ExplicitValue))
            {
                InterpreterErrorAt(Interpreter, Member->Token, "enum value must be numeric");
                break;
            }

            MemberValue = ValueAsInt(ExplicitValue);
        }

        EnvDefine(Interpreter, Env, Member->Token, ValueEnum(Node->Token, Member->Token, MemberValue), TRUE, FALSE);
        NextEnumValue = MemberValue + 1;
    }
}

STATIC VOID ExecuteIf(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    VALUE Condition;

    Condition = EvalExpression(Interpreter, Env, Node->Left);
    if (Interpreter->HadError)
    {
        return;
    }

    if (ValueTruthy(Condition))
    {
        if (Node->ChildCount > 0)
        {
            ExecuteBlock(Interpreter, Env, Node->Children[0]);
        }
    }
    else if (Node->ChildCount > 1)
    {
        if (Node->Children[1]->Type == AST_NODE_IF)
        {
            ExecuteIf(Interpreter, Env, Node->Children[1]);
        }
        else
        {
            ExecuteBlock(Interpreter, Env, Node->Children[1]);
        }
    }
}

STATIC VOID ExecuteLoop(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    UINT32 Guard;

    Interpreter->LoopDepth++;

    if (Node->ChildCount == 1)
    {
        Guard = 0;
        while (!Interpreter->HadError && ValueTruthy(EvalExpression(Interpreter, Env, Node->Children[0])))
        {
            ExecuteBlock(Interpreter, Env, Node->Right);
            if (Interpreter->Signal == SIGNAL_STOP)
            {
                Interpreter->Signal = SIGNAL_NONE;
                break;
            }
            if (Interpreter->Signal == SIGNAL_RESUME)
            {
                Interpreter->Signal = SIGNAL_NONE;
            }
            if (Interpreter->Signal == SIGNAL_RETURN || Interpreter->Signal == SIGNAL_QUIT)
            {
                break;
            }
            if (++Guard > 1000000)
            {
                InterpreterErrorAt(Interpreter, Node->Token, "loop iteration limit exceeded");
                break;
            }
        }
    }
    else if (Node->ChildCount == 3)
    {
        AST_NODE *CounterNode;
        SYMBOL   *Counter;
        VALUE     Limit;
        VALUE     Step;

        CounterNode = Node->Children[0];
        Counter     = NULL;

        if (CounterNode->Type == AST_NODE_SET)
        {
            VALUE InitialValue;
            TOKEN DeclaredType;
            BOOLEAN HasDeclaredType;
            BOOLEAN IsPointerDecl;

            if (CounterNode->ChildCount != 1)
            {
                InterpreterErrorAt(Interpreter, CounterNode->Token, "loop initializer expects one variable");
            }
            else
            {
                HasDeclaredType = CounterNode->Left != NULL && CounterNode->Left->Type == AST_NODE_IDENTIFIER;
                memset(&DeclaredType, 0, sizeof(DeclaredType));
                if (HasDeclaredType)
                {
                    DeclaredType = CounterNode->Left->Token;
                }

                CounterNode = CounterNode->Children[0];
                if (EnvFind(Env, CounterNode->Token.value, CounterNode->Token.ValueLen) != NULL)
                {
                    InterpreterErrorAt(Interpreter, CounterNode->Token, "loop variable already defined; omit declaration");
                }
                else
                {
                    IsPointerDecl = (CounterNode->Flags & AST_NODE_FLAG_POINTER_DECL) != 0;
                    InitialValue = HasDeclaredType ? DefaultValueForDeclaredType(Interpreter, Env, DeclaredType) : ValueInt(0);
                    if (CounterNode->Right != NULL)
                    {
                        InitialValue = EvalExpression(Interpreter, Env, CounterNode->Right);
                    }
                    if (!Interpreter->HadError && HasDeclaredType && !CoerceStorageValue(Interpreter, Env, CounterNode->Right != NULL ? CounterNode->Right->Token : CounterNode->Token, DeclaredType.value, DeclaredType.ValueLen, IsPointerDecl, &InitialValue))
                    {
                        Interpreter->LoopDepth--;
                        return;
                    }
                    if (!Interpreter->HadError)
                    {
                        Counter = EnvDefineTyped(Interpreter, Env, CounterNode->Token, InitialValue, FALSE, IsPointerDecl, HasDeclaredType ? DeclaredType.value : NULL, HasDeclaredType ? DeclaredType.ValueLen : 0);
                    }
                }
            }
        }
        else if (CounterNode->Type == AST_NODE_IDENTIFIER)
        {
            Counter = EnvFind(Env, CounterNode->Token.value, CounterNode->Token.ValueLen);
            if (Counter == NULL)
            {
                InterpreterErrorAt(Interpreter, CounterNode->Token, "undefined loop variable; use set to declare it");
            }
        }
        else
        {
            InterpreterErrorAt(Interpreter, CounterNode->Token, "loop counter must be an identifier");
        }

        if (Counter != NULL)
        {
            FLOAT64 StepFloat;
            INT64   StepInt;

            if (!IsLoopStepLiteral(Node->Children[2]))
            {
                InterpreterErrorAt(Interpreter, Node->Children[2]->Token, "loop step must be a numeric literal");
                Interpreter->LoopDepth--;
                return;
            }

            Step = EvalExpression(Interpreter, Env, Node->Children[2]);
            if (Interpreter->HadError)
            {
                Interpreter->LoopDepth--;
                return;
            }

            if (!ValueIsNumeric(Step))
            {
                InterpreterErrorAt(Interpreter, Node->Children[2]->Token, "loop step must be numeric");
                Interpreter->LoopDepth--;
                return;
            }

            StepFloat = ValueAsFloat(Step);
            StepInt   = ValueAsInt(Step);
            if (StepFloat == 0.0)
            {
                InterpreterErrorAt(Interpreter, Node->Children[2]->Token, "loop step cannot be zero");
                Interpreter->LoopDepth--;
                return;
            }

            Guard = 0;
            while (!Interpreter->HadError)
            {
                FLOAT64 CounterValue;
                FLOAT64 LimitValue;

                Limit = EvalExpression(Interpreter, Env, Node->Children[1]);
                if (Interpreter->HadError)
                {
                    break;
                }

                if (!ValueIsNumeric(Limit))
                {
                    InterpreterErrorAt(Interpreter, Node->Children[1]->Token, "loop limit must be numeric");
                    break;
                }

                CounterValue = ValueAsFloat(Counter->Value);
                LimitValue   = ValueAsFloat(Limit);

                if ((StepFloat > 0.0 && CounterValue >= LimitValue) || (StepFloat < 0.0 && CounterValue <= LimitValue))
                {
                    break;
                }

                ExecuteBlock(Interpreter, Env, Node->Right);
                if (Interpreter->Signal == SIGNAL_STOP)
                {
                    Interpreter->Signal = SIGNAL_NONE;
                    break;
                }
                if (Interpreter->Signal == SIGNAL_RETURN || Interpreter->Signal == SIGNAL_QUIT)
                {
                    break;
                }

                Interpreter->Signal = SIGNAL_NONE;
                Counter->Value = Counter->Value.Type == VALUE_FLOAT || Limit.Type == VALUE_FLOAT || Step.Type == VALUE_FLOAT ? ValueFloat(ValueAsFloat(Counter->Value) + StepFloat) : ValueInt(ValueAsInt(Counter->Value) + StepInt);

                if (++Guard > 1000000)
                {
                    InterpreterErrorAt(Interpreter, Node->Token, "loop iteration limit exceeded");
                    break;
                }
            }
        }
    }
    else
    {
        InterpreterErrorAt(Interpreter, Node->Token, "loop expects one or three header expressions");
    }

    Interpreter->LoopDepth--;
}

STATIC VOID ExecuteStatement(INTERPRETER *Interpreter, ENV *Env, AST_NODE *Node)
{
    if (Node == NULL || Interpreter->HadError || Interpreter->Signal != SIGNAL_NONE)
    {
        return;
    }

    switch (Node->Type)
    {
    case AST_NODE_FUNCTION:
        EnvDefine(Interpreter, Env, Node->Token, ValueFunction(Node), TRUE, FALSE);
        break;
    case AST_NODE_SET:
        ExecuteVarDecl(Interpreter, Env, Node, FALSE);
        break;
    case AST_NODE_CONST:
        ExecuteVarDecl(Interpreter, Env, Node, TRUE);
        break;
    case AST_NODE_TYPE_DECL:
        ExecuteTypeDecl(Interpreter, Env, Node);
        break;
    case AST_NODE_EXPR_STMT:
        EvalExpression(Interpreter, Env, Node->Left);
        break;
    case AST_NODE_IF:
        ExecuteIf(Interpreter, Env, Node);
        break;
    case AST_NODE_LOOP:
        ExecuteLoop(Interpreter, Env, Node);
        break;
    case AST_NODE_RETURN:
        if (Interpreter->FunctionDepth == 0)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "return outside function");
            break;
        }
        Interpreter->ReturnValue = EvalExpression(Interpreter, Env, Node->Left);
        Interpreter->Signal      = SIGNAL_RETURN;
        break;
    case AST_NODE_STOP:
        if (Interpreter->LoopDepth == 0)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "stop outside loop");
            break;
        }
        Interpreter->Signal = SIGNAL_STOP;
        break;
    case AST_NODE_RESUME:
        if (Interpreter->LoopDepth == 0)
        {
            InterpreterErrorAt(Interpreter, Node->Token, "resume outside loop");
            break;
        }
        Interpreter->Signal = SIGNAL_RESUME;
        break;
    case AST_NODE_QUIT:
        Interpreter->Signal = SIGNAL_QUIT;
        break;
    default:
        InterpreterErrorAt(Interpreter, Node->Token, "invalid statement node");
        break;
    }
}

BOOLEAN InterpreterExecuteWithArgs(AST_NODE *Program, CONST CHAR8 *SourceCode, INT32 Argc, CHAR8 **Argv)
{
    INTERPRETER Interpreter;
    UINT32      Index;

    memset(&Interpreter, 0, sizeof(Interpreter));
    Interpreter.SourceCode = SourceCode;
    Interpreter.Argc       = Argc;
    Interpreter.Argv       = Argv;

    for (Index = 0; Index < Program->ChildCount && !Interpreter.HadError && Interpreter.Signal == SIGNAL_NONE; Index++)
    {
        ExecuteStatement(&Interpreter, &Interpreter.Global, Program->Children[Index]);
    }

    if (Interpreter.HasStdoutOutput && Interpreter.LastStdoutChar != '\n')
    {
        putchar('\n');
        fflush(stdout);
    }

    EnvFree(&Interpreter.Global);
    return !Interpreter.HadError;
}

BOOLEAN InterpreterExecute(AST_NODE *Program, CONST CHAR8 *SourceCode)
{
    return InterpreterExecuteWithArgs(Program, SourceCode, 0, NULL);
}
