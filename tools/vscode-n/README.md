# N Language Support

VSCode support for the N programming language.

## Features

- Syntax highlighting for `.n` files
- Bracket/comment configuration
- Snippets for `set`, `const`, `loop`, `if`, functions, enums, pointers, `print`, and `read`
- File icon theme using the N icon
- Language server with completions, hover text, document symbols, and diagnostics

If `nlang` is already built in the workspace, the language server runs it with `--ast` on a temporary copy of the current file and forwards parser diagnostics to VSCode.

## Development

```sh
npm install
npm run check
```

Open this folder in VSCode and press `F5` to launch an Extension Development Host.

To package a local `.vsix`:

```sh
npm run package
```

## Settings

- `n.executablePath`: explicit path to the `nlang` binary
- `n.diagnostics.useInterpreter`: enable or disable parser diagnostics through `nlang --ast`
