package dev.kljj04.nlang;

import com.intellij.openapi.fileTypes.FileType;
import com.intellij.openapi.vfs.VirtualFile;
import com.intellij.psi.PsiFile;

public final class NLanguageUtil {
    private NLanguageUtil() {
    }

    public static boolean isNExtension(String extension) {
        return "n".equalsIgnoreCase(extension);
    }

    public static boolean isNFile(PsiFile file, FileType fileType) {
        if (file.getLanguage().isKindOf(NLanguage.INSTANCE)) {
            return true;
        }

        if (fileType == NFileType.INSTANCE) {
            return true;
        }

        VirtualFile virtualFile = file.getVirtualFile();
        return virtualFile != null && isNExtension(virtualFile.getExtension());
    }

    public static boolean isNFile(PsiFile file) {
        if (file.getLanguage().isKindOf(NLanguage.INSTANCE) || file.getFileType() == NFileType.INSTANCE) {
            return true;
        }

        VirtualFile virtualFile = file.getVirtualFile();
        return virtualFile != null && isNExtension(virtualFile.getExtension());
    }
}
