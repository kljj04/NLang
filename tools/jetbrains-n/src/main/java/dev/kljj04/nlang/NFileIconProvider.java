package dev.kljj04.nlang;

import com.intellij.ide.FileIconProvider;
import com.intellij.openapi.project.Project;
import com.intellij.openapi.vfs.VirtualFile;

import javax.swing.Icon;

public final class NFileIconProvider implements FileIconProvider {
    @Override
    public Icon getIcon(VirtualFile file, int flags, Project project) {
        if (NLanguageUtil.isNExtension(file.getExtension())) {
            return NIcons.FILE;
        }

        return null;
    }
}
