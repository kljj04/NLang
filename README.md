<p align="center">
  <img src="assets/logo.svg" width="420" alt="NLang">
</p>

# NLang

NLang is a small interpreted programming language written in C. It is built around a simple pipeline:

```text
source -> lexer -> parser -> AST -> interpreter
```

The project currently focuses on the interpreter and language front end. Token dumping and AST dumping are available for debugging.

## Features

- Lexer, parser, AST, and interpreter written in C
- Native compiler backend that emits x86_64 assembly
- Mutable variables with `set` and immutable values with `const`
- Default variable initialization to `0`
- Integers, floats, strings, chars, booleans, arrays, functions, structs, and pointers
- `if`, `else if`, `else`, `loop`, `stop`, `resume`, `quit`, and `return`
- `type` declarations, enum types, and struct types
- Built-in `print(...)` and `read(...)`
- File I/O with `readfile(...)`, `writefile(...)`, `appendfile(...)`, and `exists(...)`
- Bootstrap string helpers: `len(...)`, `charat(...)`, and `substr(...)`
- String interpolation with `<name>`
- Array indexing and array literals
- Pointer declaration, address-of, and dereference syntax
- Diagnostics with source lines, colors, and caret markers

## Build

Requirements:

- `clang`
- `lld`
- `make`
- Bash, for `build.sh`

Build with:

```sh
./build.sh
```

Or directly:

```sh
make
```

The Linux executable is written to:

```text
NLang/interpreter/nlang
```

On Linux, the makefile also attempts to build a Windows executable:

```text
NLang/interpreter/nlang.exe
```

## Usage

Run a program:

```sh
nlang test.n
```

Dump tokens:

```sh
nlang test.n --tokens
```

Dump the AST:

```sh
nlang test.n --ast
```

If the `nlang` alias is not loaded yet, use the binary directly:

```sh
./NLang/interpreter/nlang test.n
```

Compile a program to a native executable:

```sh
nlang test.n -o test
nlang test.n -o test.exe
nlang test.n -o test --target linux
nlang test.n -o test.exe --target windows
```

On Linux, output names without `.exe` default to ELF. Output names ending in `.exe` default to Windows PE.

Emit assembly only:

```sh
nlang test.n --emit-asm -o test.s
```


## Example

```nlang
set fib(set n) {
    if (n <= 1) {
        return n;
    }

    return fib(n - 1) + fib(n - 2);
}

set value = fib(10);
print("fib(10): <value>");
```

Arrays and loops:

```nlang
set nums = [5, 1, 4, 2, 3];

loop(set i, 5, 1) {
    print(nums[i]);
    print(" ");
}
```

Pointers:

```nlang
set a = 10;
set *p = &a;

*p = 42;
print("a: <a>");
```

Enum types:

```nlang
type Color = enum {
    RED,
    GREEN = 5,
    BLUE
};

set color = BLUE;
print(color); // Color.BLUE
```

Struct types:

```nlang
type Point = struct {
    int x;
    int y;
};

Point p;
p.x = 10;
p.y = 32;

Point *pp = &p;
pp->x = 110;
print(p); // Point{ x: 110, y: 32 }
```

## Syntax Notes

Variables:

```nlang
set x = 10;
set y;
const answer = 42;
```

Functions:

```nlang
set add(set a, set b) {
    return a + b;
}
```

Loops:

```nlang
loop(set i, 10, 1) {
    print(i, " ");
}
```

The first loop item can declare a new counter with `set`. If the counter already exists, omit `set`. The third loop item is a numeric literal step.

Strings support escapes such as `\n`, `\t`, `\b`, `\a`, `\v`, `\r`, and `\\`.

For the full language notes, see [syntax.md](syntax.md).

## VSCode Extension

Syntax highlighting and basic LSP support live in [tools/vscode-n](tools/vscode-n).

```sh
cd tools/vscode-n
npm install
npm run check
npm run package
```

The packaged extension is written to:

```text
tools/vscode-n/n-language-support-0.1.3.vsix
```

## JetBrains Extension

CLion and JetBrains IDE syntax highlighting lives in [tools/jetbrains-n](tools/jetbrains-n).

```sh
cd tools/jetbrains-n
gradle buildPlugin
```

The plugin zip is written under:

```text
tools/jetbrains-n/build/distributions/
```

## Project Layout

```text
src/
  NLang.c                  CLI entry point
  lexer/                   lexical analysis
  parser/                  parser
  ast/                     AST creation and printing
  interpreter/             runtime/interpreter
  include/                 public project headers
  common/                  shared types
assets/
  n.svg                    icon
  logo.svg                 README wordmark
  namuwiki-logo.svg        representative logo
tools/vscode-n/            VSCode language extension
tools/jetbrains-n/         CLion and JetBrains language extension
```

## Status

NLang is experimental and under active development. The interpreter is usable for small programs, but the language and runtime are still changing.

## License

NLang is released under the MIT License. See [LICENSE](LICENSE).
