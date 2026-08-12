package dev.kljj04.nlang;

import com.intellij.openapi.editor.colors.TextAttributesKey;
import com.intellij.openapi.editor.markup.TextAttributes;

import java.awt.Color;
import java.awt.Font;

public final class NHighlighterColors {
    public static final TextAttributesKey KEYWORD = key("N_KEYWORD", new Color(197, 134, 192));
    public static final TextAttributesKey SET_KEYWORD = key("N_SET_KEYWORD", new Color(86, 156, 214));
    public static final TextAttributesKey VARIABLE = key("N_VARIABLE", new Color(156, 220, 254));
    public static final TextAttributesKey TYPE = key("N_TYPE", new Color(78, 201, 176));
    public static final TextAttributesKey NUMBER = key("N_NUMBER", new Color(181, 206, 168));
    public static final TextAttributesKey STRING = key("N_STRING", new Color(206, 145, 120));
    public static final TextAttributesKey INTERPOLATION_DELIMITER = key("N_INTERPOLATION_DELIMITER", new Color(86, 156, 214));
    public static final TextAttributesKey COMMENT = key("N_COMMENT", new Color(106, 153, 85));
    public static final TextAttributesKey BUILTIN = key("N_BUILTIN", new Color(220, 220, 170));
    public static final TextAttributesKey OPERATOR = key("N_OPERATOR", new Color(212, 212, 212));

    private NHighlighterColors() {
    }

    private static TextAttributesKey key(String name, Color foreground) {
        return TextAttributesKey.createTextAttributesKey(
            name,
            new TextAttributes(foreground, null, null, null, Font.PLAIN)
        );
    }
}
