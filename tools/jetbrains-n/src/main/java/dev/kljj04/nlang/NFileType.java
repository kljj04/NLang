package dev.kljj04.nlang;

import com.intellij.openapi.fileTypes.LanguageFileType;
import org.jetbrains.annotations.NonNls;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;

import javax.swing.Icon;

public final class NFileType extends LanguageFileType {
    public static final NFileType INSTANCE = new NFileType();

    private NFileType() {
        super(NLanguage.INSTANCE);
    }

    @Override
    public @NonNls @NotNull String getName() {
        return "N";
    }

    @Override
    public @NotNull String getDescription() {
        return "N language file";
    }

    @Override
    public @NotNull String getDefaultExtension() {
        return "n";
    }

    @Override
    public @Nullable Icon getIcon() {
        return NIcons.FILE;
    }
}
