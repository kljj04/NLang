# NLang Syntax Specification

**NLang Project**  
Copyright (C) 2026 NLang Developer `kljj04`. All rights reserved.

---

## 1. Keywords & Identifier

### 1.1 Keywords
NLang reserves the following 14 keywords:

| Keyword  | Description                                 |
|:---------|:--------------------------------------------|
| `set`    | Declares a mutable variable or function     |
| `const`  | Declares an immutable variable              |
| `if`     | Starts a conditional branch                 |
| `else`   | Specifies an alternative conditional branch |
| `loop`   | Starts a loop block                         |
| `stop`   | exits a loop block                          |
| `resume` | resume a loop                               |
| `return` | Returns a value from a function             |
| `quit`   | Terminates execution                        |
| `type`   | Declares a type                             |
| `enum`   | Defines an enum type                        |
| `struct` | Defines a struct type                       |
| `TRUE`   | Boolean true literal                        |
| `FALSE`  | Boolean false literal                       |

### 1.2 Identifiers
- Must consist of ASCII letters (`a-z`, `A-Z`), digits (`0-9`), or underscores (`_`).
- Cannot start with a digit.

---

## 2. Literals & Data Types

| Type        | Syntax Example    | Description                                |
| :---------- | :---------------- | :----------------------------------------- |
| **Integer** | `100`, `-42`      | 32/64-bit signed integer                   |
| **Float**   | `3.14`, `0.001`   | Floating-point number                      |
| **String**  | `"Hello, NLang!"` | String literal enclosed in double quotes   |
| **Char**    | `'A'`, `'\n'`     | Single character enclosed in single quotes |
| **Boolean** | `TRUE`, `FALSE`   | Boolean logical literal                    |

Supported escape sequences in string and char literals:

| Escape | Meaning         |
|:-------|:----------------|
| `\n`   | Newline         |
| `\t`   | Horizontal tab  |
| `\b`   | Backspace       |
| `\a`   | Alert           |
| `\v`   | Vertical tab    |
| `\r`   | Carriage return |
| `\\`   | Backslash       |

---

## 3. Variable Declaration

```nlang
// variable declaration
set num = 100;
set name = "NLang";
set zero;
set arr[3];
set nums = [1, 2, 3];
```

Variables without an initializer default to `0`.
Array slots created with `set arr[3];` default to `0`.

### 3.1 Array Indexing

```nlang
set arr[3];

arr[0] = 10;
arr[1] = 20;
arr[0] <=> arr[1];

print(arr[0]);
print("\n");
```

### 3.2 User Functions

```nlang
set add(set a, set b) {
    return a + b;
}

set x = add(10, 20);
print("<x>\n");
```

Function declarations use `set name(...)`.
Return type annotations are not used in function declarations.

### 3.3 Pointers

```nlang
set a = 10;
set *p = &a;

*p = 42;
print("<a>\n");
```

`&value` takes the address of an assignable value.
`*ptr` dereferences a pointer.

### 3.4 Type Declarations

```nlang
type INT = int;

type Color = enum {
    RED,
    GREEN = 5,
    BLUE
};

set color = BLUE;
print(color); // Color.BLUE
```

Struct types are registered with `type Name = struct { ... };`.
Fields may use `set`, primitive types, or registered type names.
Use `.` for direct struct access and `->` for pointer access.

```nlang
type Point = struct {
    int x;
    int y;
    string name;
};

Point p;
p.x = 10;
p.y = 32;
p.name = "origin-ish";

Point *pp = &p;
pp->x = pp->x + 100;

print("<p>\n");
```

Type declarations use the same declaration shape as value declarations:

```text
keyword target = value;
```

---

## 4. Built-in Functions

```nlang
set name;

print("name: ");
read(name);
print("hello <name>\n");
```

- `print(...)` writes values without an automatic trailing newline.
- `read(name)` reads one line from stdin into an assignable variable.
- String interpolation uses `<name>` inside string literals.
- `readfile(path)` reads an entire file into a string.
- `writefile(path, text)` writes a string to a file.
- `appendfile(path, text)` appends a string to a file.
- `exists(path)` returns whether a file can be opened.
- `len(value)`, `charat(text, index)`, and `substr(text, start, count)` provide bootstrap-friendly string helpers.

Native compiler MVP:

```sh
nlang file.n -o out
nlang file.n -o out.exe
nlang file.n -o out --target linux
nlang file.n -o out.exe --target windows
nlang file.n --emit-asm -o out.s
```

The first native compiler backend emits x86_64 assembly and links it into an executable.
It currently supports integer-style variables, arithmetic, comparisons, direct `print(...)`, `if`/`else`, condition `loop`, assignment, postfix increment/decrement, `quit`, and `return`.
Linux outputs are ELF. Windows outputs are PE/COFF and should use a `.exe` file name.

---

## 5. Operators & Precedence

### 5.1. Operators

| Token Enum           | Symbol | Category   | Description                         |
|:---------------------| :----- | :--------- | :---------------------------------- |
| `TOKEN_OP_PLUS`      | `+`    | Arithmetic | Addition / Unary plus               |
| `TOKEN_OP_INCREMENT` | `++`   | Arithmetic | Increment                           |
| `TOKEN_OP_MINUS`     | `-`    | Arithmetic | Subtraction / Unary minus           |
| `TOKEN_OP_DECREMENT` | `--`   | Arithmetic | Decrement                           |
| `TOKEN_OP_STAR`      | `*`    | Arithmetic | Multiplication / Dereference        |
| `TOKEN_OP_SLASH`     | `/`    | Arithmetic | Division                            |
| `TOKEN_OP_PERCENT`   | `%`    | Arithmetic | Modulo (Remainder)                  |
| `TOKEN_OP_ASSIGN`    | `=`    | Assignment | Variable assignment                 |
| `TOKEN_OP_EQ`        | `==`   | Equality   | Equal to                            |
| `TOKEN_OP_NEQ`       | `!=`   | Equality   | Not equal to                        |
| `TOKEN_OP_LT`        | `<`    | Relational | Less than                           |
| `TOKEN_OP_GT`        | `>`    | Relational | Greater than                        |
| `TOKEN_OP_LTE`       | `<=`   | Relational | Less than or equal to               |
| `TOKEN_OP_GTE`       | `>=`   | Relational | Greater than or equal to            |
| `TOKEN_OP_AND`       | `&&`   | Logical    | Logical AND                         |
| `TOKEN_OP_OR`        | `\|\|` | Logical    | Logical OR                          |
| `TOKEN_OP_NOT`       | `!`    | Logical    | Logical NOT                         |
| `TOKEN_OP_BIT_AND`   | `&`    | Bitwise    | Bitwise AND / Address-of            |
| `TOKEN_OP_BIT_OR`    | `\|`   | Bitwise    | Bitwise OR                          |
| `TOKEN_OP_BIT_XOR`   | `^`    | Bitwise    | Bitwise XOR                         |
| `TOKEN_OP_BIT_NOT`   | `~`    | Bitwise    | Bitwise NOT                         |
| `TOKEN_OP_LSHIFT`    | `<<`   | Shift      | Bitwise left shift                  |
| `TOKEN_OP_RSHIFT`    | `>>`   | Shift      | Bitwise right shift                 |
| `TOKEN_OP_NAND`      | `~&`   | Bitwise    | Bitwise NAND                        |
| `TOKEN_OP_NOR`       | `~\|`  | Bitwise    | Bitwise NOR                         |
| `TOKEN_OP_RLSHIFT`   | `<<<`  | Shift      | Circular left shift (Rotate left)   |
| `TOKEN_OP_RRSHIFT`   | `>>>`  | Shift      | Circular right shift (Rotate right) |
| `TOKEN_OP_SWAP`      | `<=>`  | Special    | Swaps values of two variables       |

### 5.2. Precedence

| Priority | Category         | Operators                | Description                                               |
| :------: | :--------------- | :----------------------- |:----------------------------------------------------------|
|  **1**   | Call / Subscript | `()`, `[]`, `.`, `->`    | Function invocation, indexing, and member access          |
|  **2**   | Unary            | `!`, `~`, `+`, `-`, `*`, `&` | Logical NOT, Bitwise NOT, Unary sign, pointer operations  |
|  **3**   | Factor           | `*`, `/`, `%`            | Multiplication, Division, Modulo                          |
|  **4**   | Term             | `+`, `-`                 | Addition, Subtraction                                     |
|  **5**   | Shift            | `<<`, `>>`, `<<<`, `>>>` | Bitwise shift and circular shift                          |
|  **6**   | Bit NAND / NOR   | `~&`, `~\|`              | Composite bitwise operators                               |
|  **7**   | Bit AND          | `&`                      | Bitwise AND                                               |
|  **8**   | Bit XOR          | `^`                      | Bitwise XOR                                               |
|  **9**   | Bit OR           | `\|`                     | Bitwise OR                                                |
|  **10**  | Relational       | `<`, `>`, `<=`, `>=`     | Relational comparison                                     |
|  **11**  | Equality         | `==`, `!=`               | Equality comparison                                       |
|  **12**  | Logical AND      | `&&`                     | Short-circuit logical AND                                 |
|  **13**  | Logical OR       | `\|\|`                   | Short-circuit logical OR                                  |
|  **14**  | Special Swap     | `<=>`                    | Swaps values of two variables                             |
|  **15**  | Assignment       | `=`                      | Variable assignment                                       |

---

## 6. Control Flow

### 6.1 Conditional

```nlang
if (score >= 90) {
    set grade = 'A';
} else if (score >= 80) {
    set grade = 'B';
} else {
    set grade = 'C';
}
```

### 6.2 Loop

```nlang
set count = 0;

loop(set i, 100, 1) {
    set count = count + i;
}
```

The first loop header item may declare a new counter with `set`.
If the counter already exists, omit `set`.
The third loop header item is a numeric literal step. Positive steps count up, and negative steps count down.

```nlang
set i = 2;
set count = 0;

loop(i, 100, 2) {
    set count = count + i;
}
```

```nlang
set count = 0;

loop (TRUE) {
    set count = count + 1;
    if (count == 10) {
        quit;
    }
}
```

```nlang
set count = 0;

loop (count != 10) {
    set count = count + 1;
}
```

---

## 7. Code Example

```nlang
set x = 10;
set y = 20;

// Value swap OP
x <=> y;

if (x == 20 && y == 10) {
    set flag = TRUE;
} else {
    set flag = FALSE;
}

set SHIFT_VAL = 1 <<< 3;
```
