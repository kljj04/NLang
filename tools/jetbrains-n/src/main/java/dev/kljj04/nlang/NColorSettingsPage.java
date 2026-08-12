package dev.kljj04.nlang;

import com.intellij.openapi.editor.colors.TextAttributesKey;
import com.intellij.openapi.fileTypes.SyntaxHighlighter;
import com.intellij.openapi.options.colors.AttributesDescriptor;
import com.intellij.openapi.options.colors.ColorDescriptor;
import com.intellij.openapi.options.colors.ColorSettingsPage;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;

import javax.swing.Icon;
import java.util.Map;

public final class NColorSettingsPage implements ColorSettingsPage {
    private static final AttributesDescriptor[] DESCRIPTORS = {
        new AttributesDescriptor("Keyword", NHighlighterColors.KEYWORD),
        new AttributesDescriptor("set keyword", NHighlighterColors.SET_KEYWORD),
        new AttributesDescriptor("Variable", NHighlighterColors.VARIABLE),
        new AttributesDescriptor("Type declared with type", NHighlighterColors.TYPE),
        new AttributesDescriptor("Number", NHighlighterColors.NUMBER),
        new AttributesDescriptor("String and char", NHighlighterColors.STRING),
        new AttributesDescriptor("Interpolation delimiter", NHighlighterColors.INTERPOLATION_DELIMITER),
        new AttributesDescriptor("Built-in function", NHighlighterColors.BUILTIN),
        new AttributesDescriptor("Comment", NHighlighterColors.COMMENT),
        new AttributesDescriptor("Operator", NHighlighterColors.OPERATOR)
    };

    @Override
    public @Nullable Icon getIcon() {
        return NIcons.FILE;
    }

    @Override
    public @NotNull SyntaxHighlighter getHighlighter() {
        return new NSyntaxHighlighter();
    }

    @Override
    public @NotNull String getDemoText() {
        return """
            type Color = enum {
                RED,
                GREEN = 5,
                BLUE
            };

            const SIZE = 3;
            set name = "N";
            set nums = [42, 7, 13];

            loop(set i, SIZE, 1) {
                print("value: <nums[i]>\\n");
            }
            """;
    }

    @Override
    public @Nullable Map<String, TextAttributesKey> getAdditionalHighlightingTagToDescriptorMap() {
        return null;
    }

    @Override
    public AttributesDescriptor @NotNull [] getAttributeDescriptors() {
        return DESCRIPTORS;
    }

    @Override
    public ColorDescriptor @NotNull [] getColorDescriptors() {
        return ColorDescriptor.EMPTY_ARRAY;
    }

    @Override
    public @NotNull String getDisplayName() {
        return "N";
    }
}
