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
- Mutable variables with `set` and immutable values with `const`
- Default variable initialization to `0`
- Integers, floats, strings, chars, booleans, arrays, functions, and pointers
- `if` / `else`, `loop`, `stop`, `resume`, `quit`, and `return`
- Built-in `print(...)` and `read(...)`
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
```

## Status

NLang is experimental and under active development. The interpreter is usable for small programs, but the language and runtime are still changing.

## License

NLang is released under the MIT License. See [LICENSE](LICENSE).
