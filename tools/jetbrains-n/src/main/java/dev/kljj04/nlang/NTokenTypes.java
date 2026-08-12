package dev.kljj04.nlang;

import com.intellij.psi.tree.IElementType;

public final class NTokenTypes {
    public static final IElementType KEYWORD = new NTokenType("KEYWORD");
    public static final IElementType SET_KEYWORD = new NTokenType("SET_KEYWORD");
    public static final IElementType BUILTIN = new NTokenType("BUILTIN");
    public static final IElementType TYPE_NAME = new NTokenType("TYPE_NAME");
    public static final IElementType VARIABLE = new NTokenType("VARIABLE");
    public static final IElementType NUMBER = new NTokenType("NUMBER");
    public static final IElementType STRING = new NTokenType("STRING");
    public static final IElementType CHAR = new NTokenType("CHAR");
    public static final IElementType INTERPOLATION_LEFT = new NTokenType("INTERPOLATION_LEFT");
    public static final IElementType INTERPOLATION_RIGHT = new NTokenType("INTERPOLATION_RIGHT");
    public static final IElementType COMMENT = new NTokenType("COMMENT");
    public static final IElementType OPERATOR = new NTokenType("OPERATOR");
    public static final IElementType PUNCTUATION = new NTokenType("PUNCTUATION");
    public static final IElementType LPAREN = new NTokenType("LPAREN");
    public static final IElementType RPAREN = new NTokenType("RPAREN");
    public static final IElementType LBRACE = new NTokenType("LBRACE");
    public static final IElementType RBRACE = new NTokenType("RBRACE");
    public static final IElementType LBRACKET = new NTokenType("LBRACKET");
    public static final IElementType RBRACKET = new NTokenType("RBRACKET");

    private NTokenTypes() {
    }
}
