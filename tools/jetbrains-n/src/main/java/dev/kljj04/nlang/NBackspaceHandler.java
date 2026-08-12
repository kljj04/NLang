package dev.kljj04.nlang;

import com.intellij.codeInsight.editorActions.BackspaceHandlerDelegate;
import com.intellij.openapi.editor.Document;
import com.intellij.openapi.editor.Editor;
import com.intellij.psi.PsiFile;

public final class NBackspaceHandler extends BackspaceHandlerDelegate {
    @Override
    public void beforeCharDeleted(char c, PsiFile file, Editor editor) {
    }

    @Override
    public boolean charDeleted(char c, PsiFile file, Editor editor) {
        if (!NLanguageUtil.isNFile(file) || editor.isViewer()) {
            return false;
        }

        Document document = editor.getDocument();
        int offset = editor.getCaretModel().getOffset();

        if (c == '{' && deleteIfPresent(document, offset, "\n\t\n}")) {
            return true;
        }

        return switch (c) {
            case '(' -> deleteIfPresent(document, offset, ")");
            case '[' -> deleteIfPresent(document, offset, "]");
            case '\'' -> deleteIfPresent(document, offset, "'");
            case '"' -> deleteIfPresent(document, offset, "\"");
            case '<' -> deleteIfPresent(document, offset, ">");
            default -> false;
        };
    }

    private static boolean deleteIfPresent(Document document, int offset, String text) {
        if (offset < 0 || offset + text.length() > document.getTextLength()) {
            return false;
        }

        CharSequence chars = document.getImmutableCharSequence();
        for (int index = 0; index < text.length(); index++) {
            if (chars.charAt(offset + index) != text.charAt(index)) {
                return false;
            }
        }

        document.deleteString(offset, offset + text.length());
        return true;
    }
}
