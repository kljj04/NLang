# N Language Support for JetBrains IDEs

CLion and other JetBrains IDE language support for `.n` files.

## Features

- Registers `.n` as the N language file type
- Uses the existing N icon for `.n` files
- Uses the representative N logo as the plugin icon
- Syntax highlighting for keywords, variables, `type` declarations, numbers, strings, chars, comments, built-ins, and operators
- Color settings page under `Settings | Editor | Color Scheme | N`
- Auto-closing and paired deletion for `()`, `[]`, `''`, `""`, string interpolation `<>`, and block skeletons as `{\n\t|\n}`, with closing-character skip

## Default Colors

| Element | Color |
|:--|:--|
| Variable | Dark+ variable blue `#9CDCFE` |
| Type declared with `type` | Dark+ type cyan `#4EC9B0` |
| `set` keyword | Dark+ keyword blue `#569CD6` |
| Keyword | Dark+ control purple `#C586C0` |
| Number | Dark+ number green `#B5CEA8` |
| String / char | Dark+ string orange `#CE9178` |
| Interpolation `<` and `>` | Dark+ keyword blue `#569CD6` |
| Comment | Dark+ comment green `#6A9955` |
| Built-in function | Dark+ function yellow `#DCDCAA` |

## Build

This project builds against the locally installed CLion snap at `/snap/clion/current`.
Install JDK 25 or newer when building against CLion 2026.2, then open this folder in CLion and let the IDE import the Gradle project.

With a locally installed Gradle:

```sh
gradle buildPlugin
```

The plugin zip is written under:

```text
build/distributions/
```
