"use strict";

const fs = require("fs");
const os = require("os");
const path = require("path");
const crypto = require("crypto");
const { spawn } = require("child_process");
const { fileURLToPath, pathToFileURL } = require("url");
const {
  CompletionItemKind,
  createConnection,
  DiagnosticSeverity,
  DocumentSymbol,
  InsertTextFormat,
  ProposedFeatures,
  Range,
  SemanticTokensBuilder,
  SymbolKind,
  TextDocumentSyncKind
} = require("vscode-languageserver/node");
const { TextDocument } = require("vscode-languageserver-textdocument");

const connection = createConnection(ProposedFeatures.all);
const documents = new (require("vscode-languageserver/node").TextDocuments)(TextDocument);

const keywords = [
  "set",
  "include",
  "const",
  "type",
  "enum",
  "struct",
  "if",
  "else",
  "loop",
  "stop",
  "resume",
  "return",
  "quit",
  "TRUE",
  "FALSE"
];

const builtins = ["print", "read", "argc", "arg", "readfile", "writefile", "appendfile", "exists", "len", "charat", "substr"];
const primitiveTypes = ["int", "integer", "float", "double", "char", "string", "bool", "boolean"];
const semanticTokenTypes = ["variable", "parameter", "function", "type", "enumMember", "keyword"];
const semanticTokenModifiers = ["declaration", "readonly"];
const semanticTokenTypeMap = new Map(semanticTokenTypes.map((type, index) => [type, index]));
const semanticTokenModifierMap = new Map(semanticTokenModifiers.map((modifier, index) => [modifier, 1 << index]));

let workspaceFolders = [];
let settings = {
  executablePath: "",
  diagnostics: {
    useInterpreter: true,
    bootstrapBundleMode: true
  }
};

connection.onInitialize((params) => {
  workspaceFolders = params.workspaceFolders || [];

  return {
    capabilities: {
      textDocumentSync: TextDocumentSyncKind.Incremental,
      completionProvider: {
        triggerCharacters: [" ", "(", "<"]
      },
      documentSymbolProvider: true,
      hoverProvider: true,
      semanticTokensProvider: {
        legend: {
          tokenTypes: semanticTokenTypes,
          tokenModifiers: semanticTokenModifiers
        },
        full: true
      }
    }
  };
});

connection.onDidChangeConfiguration((change) => {
  settings = Object.assign({}, settings, change.settings && change.settings.n ? change.settings.n : {});
  validateAllDocuments();
});

documents.onDidChangeContent((change) => validateTextDocument(change.document));
documents.onDidClose((event) => connection.sendDiagnostics({ uri: event.document.uri, diagnostics: [] }));

connection.onCompletion(() => {
  const items = [];

  for (const keyword of keywords) {
    items.push({
      label: keyword,
      kind: keyword === "TRUE" || keyword === "FALSE" ? CompletionItemKind.Constant : CompletionItemKind.Keyword
    });
  }

  for (const builtin of builtins) {
    items.push({
      label: builtin,
      kind: CompletionItemKind.Function,
      insertText: `${builtin}($1);`,
      insertTextFormat: InsertTextFormat.Snippet
    });
  }

  for (const typeName of primitiveTypes) {
    items.push({
      label: typeName,
      kind: CompletionItemKind.TypeParameter
    });
  }

  return items;
});

connection.onHover((params) => {
  const document = documents.get(params.textDocument.uri);
  if (!document) {
    return null;
  }

  const word = getWordAt(document, params.position);
  const docs = {
    set: "Declares a mutable variable or function.",
    include: "Expands another N source file before parsing.",
    const: "Declares an immutable value.",
    type: "Declares a type alias, enum type, or struct type.",
    enum: "Defines an enum type body.",
    struct: "Defines a struct type body.",
    loop: "Runs a condition loop or a counter loop.",
    stop: "Exits the nearest loop.",
    resume: "Continues the nearest loop.",
    quit: "Terminates the program immediately.",
    print: "Writes values without adding a newline.",
    read: "Reads one line from stdin into a variable.",
    argc: "Returns the number of program arguments.",
    arg: "Returns a program argument by zero-based index.",
    readfile: "Reads an entire file into a string.",
    writefile: "Writes a string to a file.",
    appendfile: "Appends a string to a file.",
    exists: "Returns TRUE if a file can be opened.",
    len: "Returns the length of a string or array.",
    charat: "Returns the character at a string index.",
    substr: "Returns a string slice.",
    TRUE: "Boolean true.",
    FALSE: "Boolean false."
  };

  if (!word || !docs[word]) {
    return null;
  }

  return {
    contents: {
      kind: "markdown",
      value: `\`${word}\` - ${docs[word]}`
    }
  };
});

connection.onDocumentSymbol((params) => {
  const document = documents.get(params.textDocument.uri);
  if (!document) {
    return [];
  }

  return collectDocumentSymbols(document);
});

connection.languages.semanticTokens.on((params) => {
  const document = documents.get(params.textDocument.uri);
  if (!document) {
    return { data: [] };
  }

  return buildSemanticTokens(document);
});

async function validateAllDocuments() {
  for (const document of documents.all()) {
    await validateTextDocument(document);
  }
}

async function validateTextDocument(document) {
  const basicDiagnostics = runBasicDiagnostics(document);
  const nlangDiagnostics = isBootstrapSourceDocument(document) ? [] : await runNlangDiagnostics(document);
  const diagnostics = mergeDiagnostics(basicDiagnostics, suppressCoveredNlangDiagnostics(basicDiagnostics, nlangDiagnostics));

  connection.sendDiagnostics({
    uri: document.uri,
    diagnostics
  });
}

function suppressCoveredNlangDiagnostics(basicDiagnostics, nlangDiagnostics) {
  const hasSemicolonDiagnostic = basicDiagnostics.some((diagnostic) =>
    diagnostic.message.startsWith("expected ';'")
  );

  if (!hasSemicolonDiagnostic) {
    return nlangDiagnostics;
  }

  return nlangDiagnostics.filter((diagnostic) =>
    !/expected ';'/.test(diagnostic.message)
  );
}

function mergeDiagnostics(...groups) {
  const diagnostics = [];
  const seen = new Set();

  for (const group of groups) {
    for (const diagnostic of group) {
      const key = [
        diagnostic.range.start.line,
        diagnostic.range.start.character,
        diagnostic.range.end.line,
        diagnostic.range.end.character,
        diagnostic.message
      ].join(":");

      if (seen.has(key)) {
        continue;
      }

      seen.add(key);
      diagnostics.push(diagnostic);
    }
  }

  return diagnostics;
}

async function runNlangDiagnostics(document) {
  if (!settings.diagnostics || settings.diagnostics.useInterpreter === false) {
    return [];
  }

  const executable = resolveNlangExecutable(document.uri);
  if (!executable) {
    return [];
  }

  const tempFile = makeTempDocumentPath(document);
  fs.mkdirSync(path.dirname(tempFile), { recursive: true });
  fs.writeFileSync(tempFile, document.getText(), "utf8");

  try {
    const result = await runProcess(executable, [tempFile, "--ast"], 2500);
    return parseNlangDiagnostics(document, `${result.stdout}\n${result.stderr}`);
  } catch (error) {
    return [];
  } finally {
    fs.rm(tempFile, () => {});
  }
}

function runProcess(command, args, timeoutMs) {
  return new Promise((resolve, reject) => {
    const child = spawn(command, args, {
      cwd: path.dirname(command),
      windowsHide: true
    });

    let stdout = "";
    let stderr = "";
    const timer = setTimeout(() => {
      child.kill();
      reject(new Error("nlang diagnostics timed out"));
    }, timeoutMs);

    child.stdout.on("data", (chunk) => {
      stdout += chunk.toString();
    });
    child.stderr.on("data", (chunk) => {
      stderr += chunk.toString();
    });
    child.on("error", (error) => {
      clearTimeout(timer);
      reject(error);
    });
    child.on("close", () => {
      clearTimeout(timer);
      resolve({ stdout, stderr });
    });
  });
}

function parseNlangDiagnostics(document, output) {
  const diagnostics = [];
  const lines = output.replace(/\u001b\[[0-9;]*m/g, "").split(/\r?\n/);

  for (const line of lines) {
    const match = line.match(/^nlang:\s+(error|warning)\s+at\s+line\s+(\d+),\s+col\s+(\d+):\s+(.+)$/i);
    if (!match) {
      continue;
    }

    const severity = match[1].toLowerCase() === "warning" ? DiagnosticSeverity.Warning : DiagnosticSeverity.Error;
    const lineNumber = Math.max(0, Number(match[2]) - 1);
    const column = Math.max(0, Number(match[3]) - 1);
    diagnostics.push({
      severity,
      range: getWordRange(document, lineNumber, column),
      message: match[4],
      source: "nlang"
    });
  }

  return diagnostics;
}

function runBasicDiagnostics(document) {
  const text = document.getText();
  const diagnostics = [];
  const stack = [];
  const pairs = {
    "(": ")",
    "[": "]",
    "{": "}"
  };
  const closers = new Set([")", "]", "}"]);
  let state = "code";
  let stringStart = null;
  let blockStart = null;

  for (let offset = 0; offset < text.length; offset++) {
    const ch = text[offset];
    const next = text[offset + 1];
    const pos = document.positionAt(offset);

    if (state === "lineComment") {
      if (ch === "\n") {
        state = "code";
      }
      continue;
    }

    if (state === "blockComment") {
      if (ch === "*" && next === "/") {
        state = "code";
        offset++;
      }
      continue;
    }

    if (state === "string") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "\"") {
        state = "code";
      }
      continue;
    }

    if (state === "char") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "'") {
        state = "code";
      }
      continue;
    }

    if (ch === "/" && next === "/") {
      state = "lineComment";
      offset++;
      continue;
    }

    if (ch === "/" && next === "*") {
      state = "blockComment";
      blockStart = pos;
      offset++;
      continue;
    }

    if (ch === "\"") {
      state = "string";
      stringStart = pos;
      continue;
    }

    if (ch === "'") {
      state = "char";
      stringStart = pos;
      continue;
    }

    if (pairs[ch]) {
      stack.push({ ch, pos });
      continue;
    }

    if (closers.has(ch)) {
      const last = stack.pop();
      if (!last || pairs[last.ch] !== ch) {
        diagnostics.push(makeDiagnostic(pos, `unexpected '${ch}'`, DiagnosticSeverity.Error));
      }
    }
  }

  if (state === "string" || state === "char") {
    diagnostics.push(makeDiagnostic(stringStart, "unterminated literal", DiagnosticSeverity.Error));
  }

  if (state === "blockComment") {
    diagnostics.push(makeDiagnostic(blockStart, "unterminated block comment", DiagnosticSeverity.Error));
  }

  while (stack.length > 0) {
    const last = stack.pop();
    diagnostics.push(makeDiagnostic(last.pos, `unclosed '${last.ch}'`, DiagnosticSeverity.Error));
  }

  addInvalidCharacterDiagnostics(document, diagnostics);
  addMissingSemicolonDiagnostics(document, diagnostics);
  addUndefinedIdentifierDiagnostics(document, diagnostics);
  addPatternDiagnostics(document, diagnostics);
  return diagnostics;
}

function addInvalidCharacterDiagnostics(document, diagnostics) {
  const text = document.getText();
  let state = "code";

  for (let offset = 0; offset < text.length; offset++) {
    const ch = text[offset];
    const next = text[offset + 1];

    if (state === "lineComment") {
      if (ch === "\n") {
        state = "code";
      }
      continue;
    }

    if (state === "blockComment") {
      if (ch === "*" && next === "/") {
        state = "code";
        offset++;
      }
      continue;
    }

    if (state === "string") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "\"") {
        state = "code";
      }
      continue;
    }

    if (state === "char") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "'") {
        state = "code";
      }
      continue;
    }

    if (ch === "/" && next === "/") {
      state = "lineComment";
      offset++;
      continue;
    }

    if (ch === "/" && next === "*") {
      state = "blockComment";
      offset++;
      continue;
    }

    if (ch === "\"") {
      state = "string";
      continue;
    }

    if (ch === "'") {
      state = "char";
      continue;
    }

    if (isValidCodeCharacter(ch)) {
      continue;
    }

    const start = offset;
    while (offset < text.length && !isValidCodeCharacter(text[offset])) {
      offset++;
    }

    diagnostics.push({
      severity: DiagnosticSeverity.Error,
      range: rangeFromOffset(document, start, offset - start),
      message: "unexpected character in source",
      source: "n"
    });
    offset--;
  }
}

function isValidCodeCharacter(ch) {
  return /[A-Za-z0-9_\s]/.test(ch) || "(){}[];,.:+-*/%!~&|^<>=\"'".includes(ch);
}

function addMissingSemicolonDiagnostics(document, diagnostics) {
  const tokens = scanSemanticTokens(document);
  const lines = new Map();
  const enumMemberLines = collectEnumMemberLines(tokens);
  const structFieldLines = collectStructFieldLines(tokens);

  for (const token of tokens) {
    if (!lines.has(token.line)) {
      lines.set(token.line, []);
    }
    lines.get(token.line).push(token);
  }

  const sortedLines = Array.from(lines.keys()).sort((a, b) => a - b);
  for (let lineIndex = 0; lineIndex < sortedLines.length; lineIndex++) {
    const line = sortedLines[lineIndex];
    if (enumMemberLines.has(line) || structFieldLines.has(line)) {
      continue;
    }

    const lineTokens = lines.get(line);
    const first = lineTokens[0];
    const last = lineTokens[lineTokens.length - 1];

    if (!shouldCheckSemicolonForLine(first, last)) {
      continue;
    }

    const nextLine = sortedLines[lineIndex + 1];
    const next = nextLine === undefined ? null : lines.get(nextLine)[0];
    if (next && ["{", ",", ".", "->", "else"].includes(next.value)) {
      continue;
    }

    diagnostics.push({
      severity: DiagnosticSeverity.Error,
      range: rangeFromOffset(document, last.offset, last.length),
      message: "expected ';' after expression",
      source: "n"
    });
  }
}

function shouldCheckSemicolonForLine(first, last) {
  if (!first || !last) {
    return false;
  }

  if ([";", "{", "}", ",", ":"].includes(last.value)) {
    return false;
  }

  if (["if", "else", "loop"].includes(first.value)) {
    return false;
  }

  return last.kind === "identifier" || [")", "]"].includes(last.value);
}

function collectEnumMemberLines(tokens) {
  const lines = new Set();

  for (let index = 0; index < tokens.length; index++) {
    if (tokens[index].kind !== "identifier" || tokens[index].value !== "enum") {
      continue;
    }

    const openIndex = findEnumOpenIndex(tokens, index);
    if (openIndex < 0) {
      continue;
    }

    let depth = 0;
    for (let memberIndex = openIndex; memberIndex < tokens.length; memberIndex++) {
      const token = tokens[memberIndex];

      if (token.value === "{") {
        depth++;
        continue;
      }

      if (token.value === "}") {
        depth--;
        if (depth <= 0) {
          index = memberIndex;
          break;
        }
        continue;
      }

      if (depth === 1 && token.kind === "identifier" && !keywords.includes(token.value)) {
        lines.add(token.line);
      }
    }
  }

  return lines;
}

function collectStructFieldLines(tokens) {
  return collectBracedBodyLines(tokens, "struct");
}

function collectBracedBodyLines(tokens, keyword) {
  const lines = new Set();

  for (let index = 0; index < tokens.length; index++) {
    if (tokens[index].kind !== "identifier" || tokens[index].value !== keyword) {
      continue;
    }

    const openIndex = findBracedTypeOpenIndex(tokens, index);
    if (openIndex < 0) {
      continue;
    }

    let depth = 0;
    for (let memberIndex = openIndex; memberIndex < tokens.length; memberIndex++) {
      const token = tokens[memberIndex];

      if (token.value === "{") {
        depth++;
        continue;
      }

      if (token.value === "}") {
        depth--;
        if (depth <= 0) {
          index = memberIndex;
          break;
        }
        continue;
      }

      if (depth === 1 && token.kind === "identifier" && !keywords.includes(token.value)) {
        lines.add(token.line);
      }
    }
  }

  return lines;
}

function addUndefinedIdentifierDiagnostics(document, diagnostics) {
  const tokens = scanSemanticTokens(document);
  const symbols = collectDocumentSemanticSymbols(document, tokens);

  for (const token of tokens) {
    if (token.kind !== "identifier") {
      continue;
    }

    if (isKnownIdentifier(token, symbols)) {
      continue;
    }

    const previous = previousSignificantToken(tokens, token.index - 1);
    if (previous && [".", "->"].includes(previous.value)) {
      continue;
    }

    diagnostics.push({
      severity: DiagnosticSeverity.Error,
      range: rangeFromOffset(document, token.offset, token.length),
      message: `undefined identifier '${token.value}'`,
      source: "n"
    });
  }
}

function collectDocumentSemanticSymbols(document, tokens) {
  if (!isBootstrapSourceDocument(document)) {
    return collectSemanticSymbolNames(tokens);
  }

  return collectBootstrapSemanticSymbols(document, tokens);
}

function isBootstrapSourceDocument(document) {
  if (!settings.diagnostics || settings.diagnostics.bootstrapBundleMode === false) {
    return false;
  }
  if (!document || !document.uri || !document.uri.startsWith("file:")) {
    return false;
  }

  const filePath = fileURLToPath(document.uri);
  return path.extname(filePath) === ".n" && getBootstrapSourceRoot(filePath) !== null;
}

function collectBootstrapSemanticSymbols(document, currentTokens) {
  const filePath = fileURLToPath(document.uri);
  const sourceRoot = getBootstrapSourceRoot(filePath);
  const root = sourceRoot ? path.dirname(sourceRoot) : path.dirname(path.dirname(filePath));
  const sourceUnits = [];
  const seedSymbols = emptySemanticSymbols();
  const symbols = emptySemanticSymbols();
  const files = listBootstrapSourceFiles(root);

  for (const sourceFile of files) {
    const sourceText = readSourceFileForSymbols(sourceFile, filePath, document);
    if (sourceText === null) {
      continue;
    }

    const sourceTokens = path.resolve(sourceFile) === path.resolve(filePath)
      ? currentTokens
      : scanTextSemanticTokens(sourceText);
    sourceUnits.push({
      tokens: sourceTokens,
      isCurrent: path.resolve(sourceFile) === path.resolve(filePath)
    });
    mergeSemanticSymbols(seedSymbols, collectSemanticSymbolNames(sourceTokens), false);
  }

  for (const sourceUnit of sourceUnits) {
    mergeSemanticSymbols(
      symbols,
      collectSemanticSymbolNames(sourceUnit.tokens, seedSymbols.types),
      sourceUnit.isCurrent
    );
  }

  if (files.length === 0) {
    mergeSemanticSymbols(symbols, collectSemanticSymbolNames(currentTokens), true);
  }

  return symbols;
}

function listBootstrapSourceFiles(root) {
  const sourceDir = path.join(root, "nsrc");
  return listNFilesRecursive(sourceDir).sort();
}

function getBootstrapSourceRoot(filePath) {
  const parts = path.resolve(filePath).split(path.sep);
  const index = parts.lastIndexOf("nsrc");
  if (index < 0) {
    return null;
  }

  return parts.slice(0, index + 1).join(path.sep) || path.sep;
}

function listNFilesRecursive(dir) {
  const files = [];

  try {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const entryPath = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        files.push(...listNFilesRecursive(entryPath));
      } else if (entry.isFile() && entry.name.endsWith(".n")) {
        files.push(entryPath);
      }
    }
  } catch (error) {
    return files;
  }

  return files;
}

function readSourceFileForSymbols(sourceFile, currentPath, currentDocument) {
  if (path.resolve(sourceFile) === path.resolve(currentPath)) {
    return currentDocument.getText();
  }

  const openDocument = documents.get(pathToFileURL(sourceFile).toString());
  if (openDocument) {
    return openDocument.getText();
  }

  return readTextFile(sourceFile);
}

function readTextFile(filePath) {
  try {
    return fs.readFileSync(filePath, "utf8");
  } catch (error) {
    return null;
  }
}

function emptySemanticSymbols() {
  return {
    variables: new Set(),
    parameters: new Set(),
    constants: new Set(),
    functions: new Set(),
    types: new Set(primitiveTypes),
    enumTags: new Set(),
    enumMembers: new Set(),
    structTags: new Set(),
    declarations: new Set()
  };
}

function mergeSemanticSymbols(target, source, includeDeclarations) {
  for (const key of ["variables", "parameters", "constants", "functions", "types", "enumTags", "enumMembers", "structTags"]) {
    for (const value of source[key]) {
      target[key].add(value);
    }
  }

  if (includeDeclarations) {
    for (const value of source.declarations) {
      target.declarations.add(value);
    }
  }
}

function isKnownIdentifier(token, symbols) {
  return keywords.includes(token.value) ||
    builtins.includes(token.value) ||
    primitiveTypes.includes(token.value) ||
    symbols.declarations.has(token.offset) ||
    symbols.variables.has(token.value) ||
    symbols.parameters.has(token.value) ||
    symbols.constants.has(token.value) ||
    symbols.functions.has(token.value) ||
    symbols.types.has(token.value) ||
    symbols.enumTags.has(token.value) ||
    symbols.structTags.has(token.value) ||
    symbols.enumMembers.has(token.value);
}

function addPatternDiagnostics(document, diagnostics) {
  const text = document.getText();
  const loopZero = /\bloop\s*\([^,\n]+,[^,\n]+,\s*0\s*\)/g;
  let match;

  while ((match = loopZero.exec(text))) {
    const zeroOffset = match.index + match[0].lastIndexOf("0");
    diagnostics.push({
      severity: DiagnosticSeverity.Error,
      range: rangeFromOffset(document, zeroOffset, 1),
      message: "loop step cannot be zero",
      source: "n"
    });
  }

  const adjacentCallString = /\b[A-Za-z_][A-Za-z0-9_]*\s+"/g;
  while ((match = adjacentCallString.exec(text))) {
    const previousToken = match[0].match(/^[A-Za-z_][A-Za-z0-9_]*/);
    if (previousToken && previousToken[0] === "include") {
      continue;
    }

    const quoteOffset = match.index + match[0].lastIndexOf("\"");
    const diagnosticOffset = previousToken ? match.index + previousToken[0].length : quoteOffset;
    diagnostics.push({
      severity: DiagnosticSeverity.Warning,
      range: rangeFromOffset(document, diagnosticOffset, Math.max(0, quoteOffset - diagnosticOffset)),
      message: "missing operator or comma before string literal",
      source: "n"
    });
  }
}

function makeDiagnostic(position, message, severity) {
  return {
    severity,
    range: Range.create(position, {
      line: position.line,
      character: position.character + 1
    }),
    message,
    source: "n"
  };
}

function rangeFromOffset(document, offset, length) {
  const start = document.positionAt(offset);
  const end = document.positionAt(offset + length);
  return Range.create(start, end);
}

function getWordRange(document, line, column) {
  const lineText = getLine(document.getText(), line);
  let start = Math.min(column, lineText.length);
  let end = start;

  while (start > 0 && /[A-Za-z0-9_]/.test(lineText[start - 1])) {
    start--;
  }
  while (end < lineText.length && /[A-Za-z0-9_]/.test(lineText[end])) {
    end++;
  }

  if (start === end) {
    end = Math.min(lineText.length, start + 1);
  }

  return Range.create({ line, character: start }, { line, character: end });
}

function collectDocumentSymbols(document) {
  const symbols = [];
  const text = document.getText();
  const lines = text.split(/\r?\n/);
  let activeEnum = null;

  for (let line = 0; line < lines.length; line++) {
    const lineText = lines[line];
    const clean = lineText.replace(/\/\/.*$/, "");
    const fullRange = Range.create({ line, character: 0 }, { line, character: lineText.length });
    const selection = (name) => {
      const index = Math.max(0, lineText.indexOf(name));
      return Range.create({ line, character: index }, { line, character: index + name.length });
    };

    let match = clean.match(/^\s*type\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*enum\b/);
    if (match) {
      const symbol = DocumentSymbol.create(match[1], "enum", SymbolKind.Enum, fullRange, selection(match[1]), []);
      symbols.push(symbol);
      activeEnum = symbol;
      continue;
    }

    match = clean.match(/^\s*type\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*struct\b/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "struct", SymbolKind.Struct, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*type\s+([A-Za-z_][A-Za-z0-9_]*)\s*=/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "type", SymbolKind.Class, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*enum\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{/);
    if (match) {
      const symbol = DocumentSymbol.create(match[1], "enum", SymbolKind.Enum, fullRange, selection(match[1]), []);
      symbols.push(symbol);
      activeEnum = symbol;
      continue;
    }

    match = clean.match(/^\s*enum\s*\{/);
    if (match) {
      const symbol = DocumentSymbol.create("(anonymous enum)", "enum", SymbolKind.Enum, fullRange, fullRange, []);
      symbols.push(symbol);
      activeEnum = symbol;
      continue;
    }

    match = clean.match(/^\s*struct\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "struct", SymbolKind.Struct, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*struct\s*\{/);
    if (match) {
      symbols.push(DocumentSymbol.create("(anonymous struct)", "struct", SymbolKind.Struct, fullRange, fullRange));
      continue;
    }

    match = clean.match(/^\s*\}\s*([A-Za-z_][A-Za-z0-9_]*)\s*;/);
    if (match) {
      if (activeEnum) {
        activeEnum.name = match[1];
        activeEnum.selectionRange = selection(match[1]);
        activeEnum = null;
      }
      continue;
    }

    if (activeEnum && clean.includes("};")) {
      activeEnum = null;
      continue;
    }

    if (activeEnum) {
      match = clean.match(/^\s*([A-Z][A-Z0-9_]*)\b/);
      if (match) {
        activeEnum.children.push(DocumentSymbol.create(match[1], "member", SymbolKind.EnumMember, fullRange, selection(match[1])));
      }
      continue;
    }

    match = clean.match(/^\s*const\s+([A-Za-z_][A-Za-z0-9_]*)\s+\*?\s*([A-Za-z_][A-Za-z0-9_]*)\b/);
    if (match && isPrimitiveOrLikelyTypeName(match[1])) {
      symbols.push(DocumentSymbol.create(match[2], match[1], SymbolKind.Constant, fullRange, selection(match[2])));
      continue;
    }

    match = clean.match(/^\s*const\s+([A-Za-z_][A-Za-z0-9_]*)\b/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "const", SymbolKind.Constant, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*set\s+(?:\([^)]*\)\s*)?(?:\*\s*)?([A-Za-z_][A-Za-z0-9_]*)\s*\(/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "function", SymbolKind.Function, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*set\s+(?:\([^)]*\)\s*)?(?:\*\s*)?([A-Za-z_][A-Za-z0-9_]*)\b/);
    if (match) {
      symbols.push(DocumentSymbol.create(match[1], "variable", SymbolKind.Variable, fullRange, selection(match[1])));
      continue;
    }

    match = clean.match(/^\s*([A-Za-z_][A-Za-z0-9_]*)\s+\*?\s*([A-Za-z_][A-Za-z0-9_]*)\b/);
    if (match && isPrimitiveOrLikelyTypeName(match[1])) {
      symbols.push(DocumentSymbol.create(match[2], match[1], SymbolKind.Variable, fullRange, selection(match[2])));
    }
  }

  return symbols;
}

function isPrimitiveOrLikelyTypeName(name) {
  return primitiveTypes.includes(name) || /^[A-Z]/.test(name);
}

function buildSemanticTokens(document) {
  const tokens = scanSemanticTokens(document);
  const symbols = collectDocumentSemanticSymbols(document, tokens);
  const builder = new SemanticTokensBuilder();

  for (const token of tokens) {
    if (token.kind !== "identifier") {
      continue;
    }

    if (keywords.includes(token.value) || builtins.includes(token.value) || primitiveTypes.includes(token.value)) {
      continue;
    }

    const semantic = resolveSemanticToken(token, symbols);
    if (!semantic) {
      continue;
    }

    builder.push(
      token.line,
      token.character,
      token.length,
      semanticTokenTypeMap.get(semantic.type),
      modifiersToMask(semantic.modifiers)
    );
  }

  return builder.build();
}

function resolveSemanticToken(token, symbols) {
  const modifiers = [];
  if (symbols.declarations.has(token.offset)) {
    modifiers.push("declaration");
  }

  if (symbols.constants.has(token.value)) {
    modifiers.push("readonly");
    return { type: "variable", modifiers };
  }

  if (symbols.parameters.has(token.value)) {
    return { type: "parameter", modifiers };
  }

  if (symbols.variables.has(token.value)) {
    return { type: "variable", modifiers };
  }

  if (symbols.functions.has(token.value)) {
    return { type: "function", modifiers };
  }

  if (symbols.types.has(token.value)) {
    return { type: "type", modifiers };
  }

  if (symbols.enumMembers.has(token.value)) {
    return { type: "enumMember", modifiers };
  }

  return null;
}

function modifiersToMask(modifiers) {
  let mask = 0;
  for (const modifier of modifiers) {
    mask |= semanticTokenModifierMap.get(modifier) || 0;
  }
  return mask;
}

function collectSemanticSymbolNames(tokens, seedTypes) {
  const symbols = {
    variables: new Set(),
    parameters: new Set(),
    constants: new Set(),
    functions: new Set(),
    types: new Set(seedTypes || primitiveTypes),
    enumTags: new Set(),
    enumMembers: new Set(),
    structTags: new Set(),
    declarations: new Set()
  };

  for (let index = 0; index < tokens.length; index++) {
    const token = tokens[index];
    if (token.kind !== "identifier") {
      continue;
    }

    if (token.value === "type") {
      const name = nextIdentifier(tokens, index + 1);
      if (name) {
        symbols.types.add(name.value);
        symbols.declarations.add(name.offset);
      }
      continue;
    }

    if (isKnownTypeName(token, symbols)) {
      collectTypedDeclarationNames(tokens, index, "variables", symbols);
      continue;
    }

    if (token.value === "const") {
      const typeToken = nextSignificantToken(tokens, index + 1);
      if (typeToken && isKnownTypeName(typeToken, symbols)) {
        collectTypedDeclarationNames(tokens, typeToken.index, "constants", symbols);
        continue;
      }

      const name = nextDeclarationName(tokens, index + 1);
      if (name) {
        symbols.constants.add(name.value);
        symbols.declarations.add(name.offset);
      }
      continue;
    }

    if (token.value !== "set") {
      continue;
    }

    const nameIndex = findSetNameIndex(tokens, index + 1);
    if (nameIndex < 0) {
      continue;
    }

    const name = tokens[nameIndex];
    const next = nextSignificantToken(tokens, nameIndex + 1);
    symbols.declarations.add(name.offset);

    if (next && next.value === "(") {
      symbols.functions.add(name.value);
      collectParameterNames(tokens, nameIndex + 1, symbols);
    } else if (isFunctionParameter(tokens, index)) {
      symbols.parameters.add(name.value);
    } else {
      symbols.variables.add(name.value);
    }
  }

  collectEnumMembers(tokens, symbols);
  collectStructFields(tokens, symbols);
  return symbols;
}

function isKnownTypeName(token, symbols) {
  return token.kind === "identifier" && (primitiveTypes.includes(token.value) || symbols.types.has(token.value));
}

function collectTypedDeclarationNames(tokens, typeIndex, target, symbols) {
  let index = findTypedNameIndex(tokens, typeIndex + 1);

  while (index < tokens.length) {
    const name = tokens[index];
    if (!name || name.kind !== "identifier") {
      return;
    }

    symbols[target].add(name.value);
    symbols.declarations.add(name.offset);
    index++;

    if (tokens[index] && tokens[index].value === "[") {
      index = skipBalanced(tokens, index, "[", "]") + 1;
    }

    if (tokens[index] && tokens[index].value === "=") {
      index++;
      while (index < tokens.length && ![";", ","].includes(tokens[index].value)) {
        index++;
      }
    }

    if (!tokens[index] || tokens[index].value === ";") {
      return;
    }

    if (tokens[index].value !== ",") {
      return;
    }

    index++;
  }
}

function findTypedNameIndex(tokens, startIndex) {
  let index = startIndex;

  while (index < tokens.length && tokens[index].value === "*") {
    index++;
  }

  const name = nextSignificantToken(tokens, index);
  if (!name || name.kind !== "identifier") {
    return -1;
  }

  return name.index;
}

function collectParameterNames(tokens, openParenIndex, symbols) {
  let depth = 0;

  for (let index = openParenIndex; index < tokens.length; index++) {
    const token = tokens[index];
    if (token.value === "(") {
      depth++;
      continue;
    }
    if (token.value === ")") {
      depth--;
      if (depth <= 0) {
        return;
      }
      continue;
    }

    if (depth === 1 && token.kind === "identifier" && token.value === "set") {
      const nameIndex = findSetNameIndex(tokens, index + 1);
      if (nameIndex >= 0) {
        const name = tokens[nameIndex];
        symbols.parameters.add(name.value);
        symbols.declarations.add(name.offset);
        index = nameIndex;
      }
      continue;
    }

    if (depth === 1 && isKnownTypeName(token, symbols)) {
      const nameIndex = findTypedNameIndex(tokens, token.index + 1);
      if (nameIndex >= 0) {
        const name = tokens[nameIndex];
        symbols.parameters.add(name.value);
        symbols.declarations.add(name.offset);
        index = nameIndex;
      }
    }
  }
}

function collectEnumMembers(tokens, symbols) {
  for (let index = 0; index < tokens.length; index++) {
    if (tokens[index].kind !== "identifier" || tokens[index].value !== "enum") {
      continue;
    }

    const tag = collectEnumTag(tokens, index);
    if (tag) {
      symbols.enumTags.add(tag.value);
      symbols.declarations.add(tag.offset);
    }

    const openIndex = findEnumOpenIndex(tokens, index);
    if (openIndex < 0) {
      continue;
    }

    let depth = 0;
    for (let memberIndex = openIndex; memberIndex < tokens.length; memberIndex++) {
      const token = tokens[memberIndex];
      if (token.value === "{") {
        depth++;
        continue;
      }
      if (token.value === "}") {
        depth--;
        if (depth <= 0) {
          index = memberIndex;
          break;
        }
        continue;
      }

      if (depth === 1 && token.kind === "identifier" && !keywords.includes(token.value)) {
        symbols.enumMembers.add(token.value);
        symbols.declarations.add(token.offset);
      }
    }
  }
}

function collectStructFields(tokens, symbols) {
  for (let index = 0; index < tokens.length; index++) {
    if (tokens[index].kind !== "identifier" || tokens[index].value !== "struct") {
      continue;
    }

    const tag = collectStructTag(tokens, index);
    if (tag) {
      symbols.structTags.add(tag.value);
      symbols.declarations.add(tag.offset);
    }

    const openIndex = findStructOpenIndex(tokens, index);
    if (openIndex < 0) {
      continue;
    }

    let depth = 0;
    for (let fieldIndex = openIndex; fieldIndex < tokens.length; fieldIndex++) {
      const token = tokens[fieldIndex];
      if (token.value === "{") {
        depth++;
        continue;
      }
      if (token.value === "}") {
        depth--;
        if (depth <= 0) {
          index = fieldIndex;
          break;
        }
        continue;
      }

      if (depth === 1 && token.kind === "identifier" && !keywords.includes(token.value)) {
        symbols.declarations.add(token.offset);
      }
    }
  }
}

function collectEnumTag(tokens, enumIndex) {
  return collectBracedTypeTag(tokens, enumIndex);
}

function collectStructTag(tokens, structIndex) {
  return collectBracedTypeTag(tokens, structIndex);
}

function collectBracedTypeTag(tokens, enumIndex) {
  const first = nextSignificantToken(tokens, enumIndex + 1);
  if (!first) {
    return null;
  }

  if (first.kind === "identifier") {
    return first;
  }

  if (first.value !== "{") {
    return null;
  }

  const closeIndex = skipBalanced(tokens, first.index, "{", "}");
  const after = nextSignificantToken(tokens, closeIndex + 1);
  return after && after.kind === "identifier" ? after : null;
}

function findEnumOpenIndex(tokens, enumIndex) {
  return findBracedTypeOpenIndex(tokens, enumIndex);
}

function findStructOpenIndex(tokens, structIndex) {
  return findBracedTypeOpenIndex(tokens, structIndex);
}

function findBracedTypeOpenIndex(tokens, enumIndex) {
  const first = nextSignificantToken(tokens, enumIndex + 1);
  if (!first) {
    return -1;
  }

  if (first.value === "{") {
    return first.index;
  }

  if (first.kind === "identifier") {
    const second = nextSignificantToken(tokens, first.index + 1);
    return second && second.value === "{" ? second.index : -1;
  }

  return -1;
}

function nextIdentifier(tokens, startIndex) {
  for (let index = startIndex; index < tokens.length; index++) {
    if (tokens[index].kind === "identifier") {
      return tokens[index];
    }
    if (tokens[index].value === ";" || tokens[index].value === "{" || tokens[index].value === "}") {
      return null;
    }
  }
  return null;
}

function nextDeclarationName(tokens, startIndex) {
  const index = findSetNameIndex(tokens, startIndex);
  return index >= 0 ? tokens[index] : null;
}

function findSetNameIndex(tokens, startIndex) {
  let index = startIndex;
  const first = nextSignificantToken(tokens, index);

  if (first && first.value === "(") {
    index = skipBalanced(tokens, first.index, "(", ")") + 1;
  }

  while (index < tokens.length && tokens[index].value === "*") {
    index++;
  }

  const name = nextSignificantToken(tokens, index);
  if (!name || name.kind !== "identifier") {
    return -1;
  }

  return name.index;
}

function isFunctionParameter(tokens, setIndex) {
  let depth = 0;
  for (let index = setIndex - 1; index >= 0; index--) {
    const token = tokens[index];
    if (token.value === ")") {
      depth++;
    } else if (token.value === "(") {
      if (depth === 0) {
        const before = previousSignificantToken(tokens, index - 1);
        return Boolean(before && before.kind === "identifier" && !keywords.includes(before.value));
      }
      depth--;
    } else if (depth === 0 && (token.value === ";" || token.value === "{" || token.value === "}")) {
      return false;
    }
  }
  return false;
}

function findNextValue(tokens, startIndex, value) {
  for (let index = startIndex; index < tokens.length; index++) {
    if (tokens[index].value === value) {
      return index;
    }
    if (tokens[index].value === ";") {
      return -1;
    }
  }
  return -1;
}

function skipBalanced(tokens, openIndex, open, close) {
  let depth = 0;
  for (let index = openIndex; index < tokens.length; index++) {
    if (tokens[index].value === open) {
      depth++;
    } else if (tokens[index].value === close) {
      depth--;
      if (depth === 0) {
        return index;
      }
    }
  }
  return openIndex;
}

function nextSignificantToken(tokens, startIndex) {
  for (let index = startIndex; index < tokens.length; index++) {
    tokens[index].index = index;
    return tokens[index];
  }
  return null;
}

function previousSignificantToken(tokens, startIndex) {
  for (let index = startIndex; index >= 0; index--) {
    return tokens[index];
  }
  return null;
}

function scanSemanticTokens(document) {
  const text = document.getText();
  const tokens = [];
  let state = "code";

  for (let offset = 0; offset < text.length; offset++) {
    const ch = text[offset];
    const next = text[offset + 1];

    if (state === "lineComment") {
      if (ch === "\n") {
        state = "code";
      }
      continue;
    }

    if (state === "blockComment") {
      if (ch === "*" && next === "/") {
        state = "code";
        offset++;
      }
      continue;
    }

    if (state === "string") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "\"") {
        state = "code";
      } else if (ch === "<") {
        const match = text.slice(offset + 1).match(/^([A-Za-z_][A-Za-z0-9_]*)>/);
        if (match) {
          addSemanticToken(document, tokens, offset + 1, match[1], "identifier");
          offset += match[0].length;
        }
      }
      continue;
    }

    if (state === "char") {
      if (ch === "\\") {
        offset++;
      } else if (ch === "'") {
        state = "code";
      }
      continue;
    }

    if (ch === "/" && next === "/") {
      state = "lineComment";
      offset++;
      continue;
    }

    if (ch === "/" && next === "*") {
      state = "blockComment";
      offset++;
      continue;
    }

    if (ch === "\"") {
      state = "string";
      continue;
    }

    if (ch === "'") {
      state = "char";
      continue;
    }

    if (/[A-Za-z_]/.test(ch)) {
      const match = text.slice(offset).match(/^[A-Za-z_][A-Za-z0-9_]*/);
      addSemanticToken(document, tokens, offset, match[0], "identifier");
      offset += match[0].length - 1;
      continue;
    }

    if ("(){}[];,=*.".includes(ch)) {
      addSemanticToken(document, tokens, offset, ch, "symbol");
    } else if (ch === "-" && next === ">") {
      addSemanticToken(document, tokens, offset, "->", "symbol");
      offset++;
    }
  }

  tokens.forEach((token, index) => {
    token.index = index;
  });
  return tokens;
}

function scanTextSemanticTokens(text) {
  const document = TextDocument.create("n-bootstrap://bundle-part.n", "n", 0, text);
  return scanSemanticTokens(document);
}

function addSemanticToken(document, tokens, offset, value, kind) {
  const position = document.positionAt(offset);
  tokens.push({
    kind,
    value,
    offset,
    line: position.line,
    character: position.character,
    length: value.length
  });
}

function getWordAt(document, position) {
  const line = getLine(document.getText(), position.line);
  const before = line.slice(0, position.character + 1).match(/[A-Za-z_][A-Za-z0-9_]*$/);
  const after = line.slice(position.character + 1).match(/^[A-Za-z0-9_]*/);

  if (!before) {
    return "";
  }

  return before[0] + (after ? after[0] : "");
}

function getLine(text, lineNumber) {
  return text.split(/\r?\n/)[lineNumber] || "";
}

function resolveNlangExecutable(uri) {
  if (settings.executablePath && isExecutable(settings.executablePath)) {
    return settings.executablePath;
  }

  const roots = [];
  for (const folder of workspaceFolders) {
    if (folder.uri && folder.uri.startsWith("file:")) {
      roots.push(fileURLToPath(folder.uri));
    }
  }

  if (uri && uri.startsWith("file:")) {
    let current = path.dirname(fileURLToPath(uri));
    for (let i = 0; i < 6; i++) {
      roots.push(current);
      current = path.dirname(current);
    }
  }

  const seen = new Set();
  for (const root of roots) {
    if (seen.has(root)) {
      continue;
    }
    seen.add(root);

    const candidates = [
      path.join(root, "NLang", "interpreter", "nlang"),
      path.join(root, "NLang", "interpreter", "nlang.exe"),
      path.join(root, "nlang"),
      path.join(root, "nlang.exe")
    ];

    for (const candidate of candidates) {
      if (isExecutable(candidate)) {
        return candidate;
      }
    }
  }

  return "";
}

function isExecutable(filePath) {
  try {
    fs.accessSync(filePath, fs.constants.X_OK);
    return true;
  } catch (error) {
    return false;
  }
}

function makeTempDocumentPath(document) {
  const name = crypto.createHash("sha1").update(document.uri).digest("hex");
  return path.join(os.tmpdir(), "nlang-vscode", `${name}.n`);
}

documents.listen(connection);
connection.listen();
