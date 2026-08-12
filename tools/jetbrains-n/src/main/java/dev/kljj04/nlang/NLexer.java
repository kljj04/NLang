package dev.kljj04.nlang;

import com.intellij.lexer.LexerBase;
import com.intellij.psi.TokenType;
import com.intellij.psi.tree.IElementType;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;

import java.util.HashSet;
import java.util.Set;

public final class NLexer extends LexerBase {
    private static final int MODE_CODE = 0;
    private static final int MODE_STRING = 1;
    private static final int MODE_INTERPOLATION = 2;

    private static final Set<String> KEYWORDS = Set.of(
        "set", "const", "type", "enum",
        "if", "else", "loop",
        "stop", "resume", "return", "quit",
        "TRUE", "FALSE"
    );
    private static final Set<String> BUILTINS = Set.of("print", "read");
    private static final Set<String> PRIMITIVE_TYPES = Set.of(
        "int", "integer", "float", "string", "char", "bool", "boolean", "void"
    );

    private CharSequence buffer = "";
    private int startOffset;
    private int endOffset;
    private int tokenStart;
    private int tokenEnd;
    private int mode;
    private IElementType tokenType;
    private String pendingDeclaration;
    private final Set<String> declaredTypes = new HashSet<>();

    @Override
    public void start(@NotNull CharSequence buffer, int startOffset, int endOffset, int initialState) {
        this.buffer = buffer;
        this.startOffset = startOffset;
        this.endOffset = endOffset;
        this.tokenStart = startOffset;
        this.tokenEnd = startOffset;
        this.mode = initialState;
        this.tokenType = null;
        this.pendingDeclaration = null;
        this.declaredTypes.clear();
        advance();
    }

    @Override
    public int getState() {
        return mode;
    }

    @Override
    public @Nullable IElementType getTokenType() {
        return tokenType;
    }

    @Override
    public int getTokenStart() {
        return tokenStart;
    }

    @Override
    public int getTokenEnd() {
        return tokenEnd;
    }

    @Override
    public void advance() {
        tokenStart = tokenEnd;

        if (tokenStart >= endOffset) {
            tokenType = null;
            return;
        }

        char ch = buffer.charAt(tokenStart);

        if (mode == MODE_STRING) {
            scanStringToken();
            return;
        }

        if (mode == MODE_INTERPOLATION) {
            scanInterpolationToken();
            return;
        }

        if (Character.isWhitespace(ch)) {
            scanWhitespace();
            tokenType = TokenType.WHITE_SPACE;
            return;
        }

        if (ch == '/' && peek(1) == '/') {
            scanLineComment();
            tokenType = NTokenTypes.COMMENT;
            return;
        }

        if (ch == '/' && peek(1) == '*') {
            scanBlockComment();
            tokenType = NTokenTypes.COMMENT;
            return;
        }

        if (ch == '"') {
            tokenEnd = tokenStart + 1;
            mode = MODE_STRING;
            tokenType = NTokenTypes.STRING;
            return;
        }

        if (ch == '\'') {
            scanQuoted('\'');
            tokenType = NTokenTypes.CHAR;
            return;
        }

        if (Character.isDigit(ch)) {
            scanNumber();
            tokenType = NTokenTypes.NUMBER;
            pendingDeclaration = null;
            return;
        }

        if (isIdentifierStart(ch)) {
            scanIdentifier();
            classifyIdentifier(buffer.subSequence(tokenStart, tokenEnd).toString());
            return;
        }

        scanOperatorOrPunctuation();
    }

    @Override
    public @NotNull CharSequence getBufferSequence() {
        return buffer;
    }

    @Override
    public int getBufferEnd() {
        return endOffset;
    }

    private void classifyIdentifier(String word) {
        if ("set".equals(word)) {
            tokenType = NTokenTypes.SET_KEYWORD;
            pendingDeclaration = word;
            return;
        }

        if (KEYWORDS.contains(word)) {
            tokenType = NTokenTypes.KEYWORD;
            pendingDeclaration = switch (word) {
                case "set", "const", "type" -> word;
                default -> null;
            };
            return;
        }

        if (BUILTINS.contains(word)) {
            tokenType = NTokenTypes.BUILTIN;
            pendingDeclaration = null;
            return;
        }

        if ("type".equals(pendingDeclaration)) {
            declaredTypes.add(word);
            tokenType = NTokenTypes.TYPE_NAME;
            pendingDeclaration = null;
            return;
        }

        if (PRIMITIVE_TYPES.contains(word) || declaredTypes.contains(word)) {
            tokenType = NTokenTypes.TYPE_NAME;
            pendingDeclaration = null;
            return;
        }

        tokenType = NTokenTypes.VARIABLE;
        pendingDeclaration = null;
    }

    private void scanWhitespace() {
        tokenEnd = tokenStart + 1;
        while (tokenEnd < endOffset && Character.isWhitespace(buffer.charAt(tokenEnd))) {
            tokenEnd++;
        }
    }

    private void scanLineComment() {
        tokenEnd = tokenStart + 2;
        while (tokenEnd < endOffset && buffer.charAt(tokenEnd) != '\n') {
            tokenEnd++;
        }
    }

    private void scanBlockComment() {
        tokenEnd = tokenStart + 2;
        while (tokenEnd < endOffset) {
            if (buffer.charAt(tokenEnd) == '*' && tokenEnd + 1 < endOffset && buffer.charAt(tokenEnd + 1) == '/') {
                tokenEnd += 2;
                return;
            }
            tokenEnd++;
        }
    }

    private void scanQuoted(char quote) {
        tokenEnd = tokenStart + 1;
        while (tokenEnd < endOffset) {
            char ch = buffer.charAt(tokenEnd++);
            if (ch == '\\' && tokenEnd < endOffset) {
                tokenEnd++;
                continue;
            }
            if (ch == quote) {
                return;
            }
        }
    }

    private void scanStringToken() {
        char ch = buffer.charAt(tokenStart);

        if (ch == '"') {
            tokenEnd = tokenStart + 1;
            tokenType = NTokenTypes.STRING;
            mode = MODE_CODE;
            return;
        }

        if (ch == '<') {
            tokenEnd = tokenStart + 1;
            tokenType = NTokenTypes.INTERPOLATION_LEFT;
            mode = MODE_INTERPOLATION;
            return;
        }

        tokenEnd = tokenStart;
        while (tokenEnd < endOffset) {
            ch = buffer.charAt(tokenEnd);
            if (ch == '"' || ch == '<') {
                break;
            }
            if (ch == '\\' && tokenEnd + 1 < endOffset) {
                tokenEnd += 2;
                continue;
            }
            tokenEnd++;
        }

        if (tokenEnd == tokenStart) {
            tokenEnd++;
        }

        tokenType = NTokenTypes.STRING;
    }

    private void scanInterpolationToken() {
        char ch = buffer.charAt(tokenStart);

        if (Character.isWhitespace(ch)) {
            scanWhitespace();
            tokenType = TokenType.WHITE_SPACE;
            return;
        }

        if (ch == '>') {
            tokenEnd = tokenStart + 1;
            tokenType = NTokenTypes.INTERPOLATION_RIGHT;
            mode = MODE_STRING;
            return;
        }

        if (Character.isDigit(ch)) {
            scanNumber();
            tokenType = NTokenTypes.NUMBER;
            return;
        }

        if (isIdentifierStart(ch)) {
            scanIdentifier();
            tokenType = NTokenTypes.VARIABLE;
            return;
        }

        scanOperatorOrPunctuation();
    }

    private void scanNumber() {
        tokenEnd = tokenStart;
        boolean dotSeen = false;
        while (tokenEnd < endOffset) {
            char ch = buffer.charAt(tokenEnd);
            if (Character.isDigit(ch)) {
                tokenEnd++;
            } else if (ch == '.' && !dotSeen && tokenEnd + 1 < endOffset && Character.isDigit(buffer.charAt(tokenEnd + 1))) {
                dotSeen = true;
                tokenEnd++;
            } else {
                break;
            }
        }
    }

    private void scanIdentifier() {
        tokenEnd = tokenStart + 1;
        while (tokenEnd < endOffset && isIdentifierPart(buffer.charAt(tokenEnd))) {
            tokenEnd++;
        }
    }

    private void scanOperatorOrPunctuation() {
        char ch = buffer.charAt(tokenStart);

        String[] multi = {"<=>", "<<<", ">>>", "~&", "~|", "++", "--", "==", "!=", "<=", ">=", "&&", "||", "<<", ">>"};
        for (String operator : multi) {
            if (matches(operator)) {
                tokenEnd = tokenStart + operator.length();
                tokenType = NTokenTypes.OPERATOR;
                return;
            }
        }

        tokenEnd = tokenStart + 1;
        tokenType = switch (ch) {
            case '(' -> NTokenTypes.LPAREN;
            case ')' -> NTokenTypes.RPAREN;
            case '{' -> NTokenTypes.LBRACE;
            case '}' -> NTokenTypes.RBRACE;
            case '[' -> NTokenTypes.LBRACKET;
            case ']' -> NTokenTypes.RBRACKET;
            default -> ",;:".indexOf(ch) >= 0 ? NTokenTypes.PUNCTUATION : NTokenTypes.OPERATOR;
        };
    }

    private boolean matches(String text) {
        if (tokenStart + text.length() > endOffset) {
            return false;
        }
        for (int i = 0; i < text.length(); i++) {
            if (buffer.charAt(tokenStart + i) != text.charAt(i)) {
                return false;
            }
        }
        return true;
    }

    private char peek(int distance) {
        int index = tokenStart + distance;
        return index < endOffset ? buffer.charAt(index) : 0;
    }

    private static boolean isIdentifierStart(char ch) {
        return Character.isLetter(ch) || ch == '_';
    }

    private static boolean isIdentifierPart(char ch) {
        return Character.isLetterOrDigit(ch) || ch == '_';
    }
}
