package dev.kljj04.nlang;

import com.intellij.lang.Language;

public final class NLanguage extends Language {
    public static final NLanguage INSTANCE = new NLanguage();

    private NLanguage() {
        super("N");
    }
}
