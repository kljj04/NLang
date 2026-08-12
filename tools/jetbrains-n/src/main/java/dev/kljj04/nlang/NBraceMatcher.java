package dev.kljj04.nlang;

import com.intellij.lang.BracePair;
import com.intellij.lang.PairedBraceMatcher;
import com.intellij.psi.PsiFile;
import com.intellij.psi.tree.IElementType;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;

public final class NBraceMatcher implements PairedBraceMatcher {
    private static final BracePair[] PAIRS = {
        new BracePair(NTokenTypes.LPAREN, NTokenTypes.RPAREN, false),
        new BracePair(NTokenTypes.LBRACE, NTokenTypes.RBRACE, true),
        new BracePair(NTokenTypes.LBRACKET, NTokenTypes.RBRACKET, false),
        new BracePair(NTokenTypes.INTERPOLATION_LEFT, NTokenTypes.INTERPOLATION_RIGHT, false)
    };

    @Override
    public BracePair @NotNull [] getPairs() {
        return PAIRS;
    }

    @Override
    public boolean isPairedBracesAllowedBeforeType(@NotNull IElementType leftBraceType, @Nullable IElementType contextType) {
        return true;
    }

    @Override
    public int getCodeConstructStart(PsiFile file, int openingBraceOffset) {
        return openingBraceOffset;
    }
}
