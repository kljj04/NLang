package dev.kljj04.nlang;

import com.intellij.psi.tree.IElementType;
import org.jetbrains.annotations.NonNls;
import org.jetbrains.annotations.NotNull;

public final class NTokenType extends IElementType {
    public NTokenType(@NonNls @NotNull String debugName) {
        super(debugName, NLanguage.INSTANCE);
    }
}
