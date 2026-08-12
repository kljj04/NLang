package dev.kljj04.nlang;

import com.intellij.ide.IconProvider;
import com.intellij.psi.PsiElement;
import com.intellij.psi.PsiFile;

import javax.swing.Icon;

public final class NIconProvider extends IconProvider {
    @Override
    public Icon getIcon(PsiElement element, int flags) {
        PsiFile file = element instanceof PsiFile ? (PsiFile) element : element.getContainingFile();
        if (file != null && NLanguageUtil.isNFile(file)) {
            return NIcons.FILE;
        }

        return null;
    }
}
