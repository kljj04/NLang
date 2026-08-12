package dev.kljj04.nlang;

import com.intellij.codeInsight.editorActions.TypedHandlerDelegate;
import com.intellij.openapi.editor.Document;
import com.intellij.openapi.editor.Editor;
import com.intellij.openapi.fileTypes.FileType;
import com.intellij.openapi.project.Project;
import com.intellij.psi.PsiFile;
import org.jetbrains.annotations.NotNull;

public final class NTypedHandler extends TypedHandlerDelegate {
    @Override
    public @NotNull Result beforeCharTyped(char c, @NotNull Project project, @NotNull Editor editor, @NotNull PsiFile file, @NotNull FileType fileType) {
        if (!NLanguageUtil.isNFile(file, fileType) || editor.isViewer()) {
            return Result.CONTINUE;
        }

        if (c == ')' || c == '}' || c == ']' || c == '\'' || c == '"') {
            return skipExistingClosing(editor, c);
        }

        if (c == '>' && isInsideString(editor.getDocument(), editor.getCaretModel().getOffset())) {
            return skipExistingClosing(editor, c);
        }

        return switch (c) {
            case '(' -> insertPair(editor, "()", 1);
            case '[' -> insertPair(editor, "[]", 1);
            case '{' -> insertPair(editor, "{\n\t\n}", 3);
            case '\'' -> insertPair(editor, "''", 1);
            case '"' -> insertPair(editor, "\"\"", 1);
            case '<' -> isInsideString(editor.getDocument(), editor.getCaretModel().getOffset())
                ? insertPair(editor, "<>", 1)
                : Result.CONTINUE;
            default -> Result.CONTINUE;
        };
    }

    private static Result insertPair(Editor editor, String text, int caretDelta) {
        Document document = editor.getDocument();
        int offset = editor.getCaretModel().getOffset();

        if (offset < 0 || offset > document.getTextLength()) {
            return Result.CONTINUE;
        }

        document.insertString(offset, text);
        editor.getCaretModel().moveToOffset(offset + caretDelta);
        return Result.STOP;
    }

    private static boolean isInsideString(Document document, int typedOffset) {
        CharSequence chars = document.getImmutableCharSequence();
        boolean inString = false;
        boolean inLineComment = false;
        boolean inBlockComment = false;

        for (int index = 0; index < typedOffset && index < chars.length(); index++) {
            char ch = chars.charAt(index);
            char next = index + 1 < chars.length() ? chars.charAt(index + 1) : 0;

            if (inLineComment) {
                if (ch == '\n') {
                    inLineComment = false;
                }
                continue;
            }

            if (inBlockComment) {
                if (ch == '*' && next == '/') {
                    inBlockComment = false;
                    index++;
                }
                continue;
            }

            if (!inString && ch == '/' && next == '/') {
                inLineComment = true;
                index++;
                continue;
            }

            if (!inString && ch == '/' && next == '*') {
                inBlockComment = true;
                index++;
                continue;
            }

            if (ch == '\\' && inString) {
                index++;
                continue;
            }

            if (ch == '"') {
                inString = !inString;
            }
        }

        return inString;
    }

    private static Result skipExistingClosing(Editor editor, char closing) {
        Document document = editor.getDocument();
        int offset = editor.getCaretModel().getOffset();

        if (offset < document.getTextLength() && document.getImmutableCharSequence().charAt(offset) == closing) {
            editor.getCaretModel().moveToOffset(offset + 1);
            return Result.STOP;
        }

        return Result.CONTINUE;
    }
}
