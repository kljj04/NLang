// ast.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdio.h>
#include <stdlib.h>

#include <ast.h>

STATIC CONST CHAR8 *AstNodeTypeName(AST_NODE_TYPE Type)
{
    switch (Type)
    {
    case AST_NODE_PROGRAM:
        return "Program";
    case AST_NODE_BLOCK:
        return "Block";
    case AST_NODE_INTEGER:
        return "Integer";
    case AST_NODE_FLOAT:
        return "Float";
    case AST_NODE_STRING:
        return "String";
    case AST_NODE_CHAR:
        return "Char";
    case AST_NODE_BOOLEAN:
        return "Boolean";
    case AST_NODE_IDENTIFIER:
        return "Identifier";
    case AST_NODE_FUNCTION:
        return "Function";
    case AST_NODE_PARAM:
        return "Param";
    case AST_NODE_SET:
        return "Set";
    case AST_NODE_CONST:
        return "Const";
    case AST_NODE_ASSIGN:
        return "Assign";
    case AST_NODE_IF:
        return "If";
    case AST_NODE_LOOP:
        return "Loop";
    case AST_NODE_RETURN:
        return "Return";
    case AST_NODE_STOP:
        return "Stop";
    case AST_NODE_RESUME:
        return "Resume";
    case AST_NODE_QUIT:
        return "Quit";
    case AST_NODE_TYPE_DECL:
        return "TypeDecl";
    case AST_NODE_ENUM:
        return "Enum";
    case AST_NODE_ENUM_MEMBER:
        return "EnumMember";
    case AST_NODE_STRUCT:
        return "Struct";
    case AST_NODE_FIELD:
        return "Field";
    case AST_NODE_EXPR_STMT:
        return "ExprStmt";
    case AST_NODE_BINARY:
        return "Binary";
    case AST_NODE_UNARY:
        return "Unary";
    case AST_NODE_POSTFIX:
        return "Postfix";
    case AST_NODE_CALL:
        return "Call";
    case AST_NODE_INDEX:
        return "Index";
    case AST_NODE_MEMBER:
        return "Member";
    case AST_NODE_ARRAY:
        return "Array";
    default:
        return "Unknown";
    }
}

AST_NODE *AstCreateNode(AST_NODE_TYPE Type, TOKEN Token)
{
    AST_NODE *Node;

    Node = (AST_NODE *)calloc(1, sizeof(AST_NODE));
    if (Node == NULL)
    {
        return NULL;
    }

    Node->Type  = Type;
    Node->Token = Token;

    return Node;
}

BOOLEAN AstAddChild(AST_NODE *Parent, AST_NODE *Child)
{
    AST_NODE **Children;
    UINT32     NewCapacity;

    if (Parent == NULL || Child == NULL)
    {
        return FALSE;
    }

    if (Parent->ChildCount == Parent->ChildCapacity)
    {
        NewCapacity = Parent->ChildCapacity == 0 ? 4 : Parent->ChildCapacity * 2;
        Children    = (AST_NODE **)realloc(Parent->Children, sizeof(AST_NODE *) * NewCapacity);
        if (Children == NULL)
        {
            return FALSE;
        }

        Parent->Children      = Children;
        Parent->ChildCapacity = NewCapacity;
    }

    Parent->Children[Parent->ChildCount++] = Child;
    return TRUE;
}

STATIC VOID AstPrintIndent(UINT32 Indent)
{
    UINT32 Index;

    for (Index = 0; Index < Indent; Index++)
    {
        printf("  ");
    }
}

VOID AstPrint(CONST AST_NODE *Node, UINT32 Indent)
{
    UINT32 Index;

    if (Node == NULL)
    {
        return;
    }

    AstPrintIndent(Indent);
    printf("%s", AstNodeTypeName(Node->Type));

    if (Node->Token.ValueLen > 0 && Node->Token.value != NULL)
    {
        printf("(%.*s)", (INT32)Node->Token.ValueLen, Node->Token.value);
    }

    printf("\n");

    if (Node->Left != NULL)
    {
        AstPrintIndent(Indent + 1);
        printf("Left:\n");
        AstPrint(Node->Left, Indent + 2);
    }

    for (Index = 0; Index < Node->ChildCount; Index++)
    {
        AstPrint(Node->Children[Index], Indent + 1);
    }

    if (Node->Right != NULL)
    {
        AstPrintIndent(Indent + 1);
        printf("Right:\n");
        AstPrint(Node->Right, Indent + 2);
    }
}

VOID AstFree(AST_NODE *Node)
{
    UINT32 Index;

    if (Node == NULL)
    {
        return;
    }

    AstFree(Node->Left);
    AstFree(Node->Right);

    for (Index = 0; Index < Node->ChildCount; Index++)
    {
        AstFree(Node->Children[Index]);
    }

    free(Node->Children);
    free(Node);
}
