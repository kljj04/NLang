package dev.kljj04.nlang;

import com.intellij.lexer.Lexer;
import com.intellij.openapi.editor.colors.TextAttributesKey;
import com.intellij.openapi.fileTypes.SyntaxHighlighterBase;
import com.intellij.psi.tree.IElementType;
import org.jetbrains.annotations.NotNull;

public final class NSyntaxHighlighter extends SyntaxHighlighterBase {
    private static final TextAttributesKey[] KEYWORD_KEYS = pack(NHighlighterColors.KEYWORD);
    private static final TextAttributesKey[] SET_KEYWORD_KEYS = pack(NHighlighterColors.SET_KEYWORD);
    private static final TextAttributesKey[] VARIABLE_KEYS = pack(NHighlighterColors.VARIABLE);
    private static final TextAttributesKey[] TYPE_KEYS = pack(NHighlighterColors.TYPE);
    private static final TextAttributesKey[] NUMBER_KEYS = pack(NHighlighterColors.NUMBER);
    private static final TextAttributesKey[] STRING_KEYS = pack(NHighlighterColors.STRING);
    private static final TextAttributesKey[] INTERPOLATION_DELIMITER_KEYS = pack(NHighlighterColors.INTERPOLATION_DELIMITER);
    private static final TextAttributesKey[] COMMENT_KEYS = pack(NHighlighterColors.COMMENT);
    private static final TextAttributesKey[] BUILTIN_KEYS = pack(NHighlighterColors.BUILTIN);
    private static final TextAttributesKey[] OPERATOR_KEYS = pack(NHighlighterColors.OPERATOR);
    private static final TextAttributesKey[] EMPTY_KEYS = new TextAttributesKey[0];

    @Override
    public @NotNull Lexer getHighlightingLexer() {
        return new NLexer();
    }

    @Override
    public TextAttributesKey @NotNull [] getTokenHighlights(IElementType tokenType) {
        if (tokenType == NTokenTypes.KEYWORD) {
            return KEYWORD_KEYS;
        }
        if (tokenType == NTokenTypes.SET_KEYWORD) {
            return SET_KEYWORD_KEYS;
        }
        if (tokenType == NTokenTypes.VARIABLE) {
            return VARIABLE_KEYS;
        }
        if (tokenType == NTokenTypes.TYPE_NAME) {
            return TYPE_KEYS;
        }
        if (tokenType == NTokenTypes.NUMBER) {
            return NUMBER_KEYS;
        }
        if (tokenType == NTokenTypes.STRING || tokenType == NTokenTypes.CHAR) {
            return STRING_KEYS;
        }
        if (tokenType == NTokenTypes.INTERPOLATION_LEFT || tokenType == NTokenTypes.INTERPOLATION_RIGHT) {
            return INTERPOLATION_DELIMITER_KEYS;
        }
        if (tokenType == NTokenTypes.COMMENT) {
            return COMMENT_KEYS;
        }
        if (tokenType == NTokenTypes.BUILTIN) {
            return BUILTIN_KEYS;
        }
        if (tokenType == NTokenTypes.OPERATOR) {
            return OPERATOR_KEYS;
        }

        return EMPTY_KEYS;
    }
}
