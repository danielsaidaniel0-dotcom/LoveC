import * as vscode from "vscode";
import { spawn, ChildProcess } from "child_process";
import * as path from "path";

function runProcess(
    executable: string,
    args: string[],
    cwd: string,
    onSpawn?: (child: ChildProcess) => void
): Promise<{ code: number; output: string }> {
    return new Promise((resolve, reject) => {
        const child = spawn(executable, args, {
            cwd,
            shell: false,
            windowsHide: true
        });

        onSpawn?.(child);

        let output = "";

        child.stdout.on("data", data => {
            output += data.toString();
        });

        child.stderr.on("data", data => {
            output += data.toString();
        });

        child.on("error", reject);

        child.on("close", code => {
            resolve({ code: code ?? 1, output });
        });
    });
}

export function activate(context: vscode.ExtensionContext) {
    const output = vscode.window.createOutputChannel("LoveC");
    context.subscriptions.push(output);

    const runCommand = vscode.commands.registerCommand(
        "lovec.compileAndRun",
        async () => {
            const editor = vscode.window.activeTextEditor;

            if (!editor || editor.document.languageId !== "lovec") {
                vscode.window.showWarningMessage(
                    "Open a LoveC (.lc) file first."
                );
                return;
            }

            const document = editor.document;

            if (document.isUntitled) {
                vscode.window.showWarningMessage(
                    "Save your LoveC file before running it."
                );
                return;
            }

            await document.save();

            const source = document.fileName;
            const directory = path.dirname(source);
            const parsed = path.parse(source);
            const executable = path.join(
                directory,
                parsed.name + (process.platform === "win32" ? ".exe" : "")
            );

            const config = vscode.workspace.getConfiguration("lovec");
            const compiler = config.get<string>(
                "compilerPath",
                "lovec1"
            );

            const shouldRun = config.get<boolean>("runAfterCompile", true);

            output.clear();
            output.show(true);
            output.appendLine("LoveC 1.0.0");
            output.appendLine("Compiling: " + path.basename(source));

            try {
                const compilation = await runProcess(
                    compiler,
                    [source, "-o", executable],
                    directory
                );

                if (compilation.output.trim()) {
                    output.appendLine(compilation.output.trimEnd());
                }

                if (compilation.code !== 0) {
                    vscode.window.showErrorMessage(
                        "LoveC compilation failed. Check the LoveC output."
                    );
                    return;
                }

                output.appendLine("");
                if (!shouldRun) {
                    output.appendLine("Compilation successful. Execution skipped.");
                    return;
                }

                const fs = await import("fs");

                if (!fs.existsSync(executable)) {
                    output.appendLine("Error: Compiler did not produce an executable.");
                    vscode.window.showErrorMessage(
                        "LoveC compilation produced no executable."
                    );
                    return;
                }

                output.appendLine("Running " + path.basename(executable));
                output.appendLine("--------------------------------");

                const execution = await runProcess(
                    executable,
                    [],
                    directory
                );

                if (execution.output) {
                    output.append(execution.output);
                }

                if (execution.code !== 0) {
                    output.appendLine(
                        "\nProgram exited with code " + execution.code
                    );
                    vscode.window.showWarningMessage(
                        "LoveC program exited with an error."
                    );
                } else {
                    output.appendLine("\nProgram finished successfully.");
                }
            } catch (error) {
                const message = error instanceof Error
                    ? error.message
                    : String(error);

                output.appendLine(message);

                vscode.window.showErrorMessage(
                    "Could not start LoveC compiler: " + message
                );
            }
        }
    );

    context.subscriptions.push(runCommand);

    const keywords = [
        "love_fn", "love_return", "love_say", "love_read",
        "love_while", "love_for", "love_break", "love_continue",
        "love_use", "otherwise", "end", "love_count",
        "love_random", "int", "float", "bool", "string", "array",
        "true", "false"
    ];

    const snippets: Array<[string, string, string]> = [
        ["main", "Main function", "love_fn main() -> int\n    ${0}\n    love_return 0\nend"],
        ["fn", "Function declaration", "love_fn ${1:name}(${2}) -> ${3:int}\n    ${0}\nend"],
        ["if", "Conditional statement", "if ${1:condition}?\n    ${0}\notherwise\n    \nend"],
        ["while", "While loop", "love_while ${1:condition}?\n    ${0}\nend"],
        ["for", "For loop", "love_for ${1:item} in ${2:items}\n    ${0}\nend"],
        ["say", "Print a value", "love_say ${1:value}"],
        ["use", "Import a module", "love_use ${1:module}"],
        ["array", "Array declaration", "${1:items} := [${2}]"]
    ];

    const completion = vscode.languages.registerCompletionItemProvider(
        { language: "lovec" },
        {
            provideCompletionItems(document, position) {
                const items: vscode.CompletionItem[] = keywords.map(word => {
                    const item = new vscode.CompletionItem(
                        word,
                        vscode.CompletionItemKind.Keyword
                    );
                    item.detail = "LoveC 1.0.0 keyword";
                    item.sortText = "1_" + word;
                    return item;
                });

                for (const [prefix, description, body] of snippets) {
                    const item = new vscode.CompletionItem(
                        prefix,
                        vscode.CompletionItemKind.Snippet
                    );
                    item.detail = description;
                    item.documentation = new vscode.MarkdownString(
                        "LoveC code snippet: **" + description + "**"
                    );
                    item.insertText = new vscode.SnippetString(body);
                    item.sortText = "0_" + prefix;
                    items.push(item);
                }

                const wordRange = document.getWordRangeAtPosition(position);
                const currentWord = wordRange
                    ? document.getText(wordRange)
                    : "";

                if (currentWord.length > 0) {
                    const functionPattern = /love_fn\s+([A-Za-z_][A-Za-z0-9_]*)/g;
                    const text = document.getText();
                    let match: RegExpExecArray | null;

                    while ((match = functionPattern.exec(text)) !== null) {
                        const name = match[1];
                        const item = new vscode.CompletionItem(
                            name,
                            vscode.CompletionItemKind.Function
                        );
                        item.detail = "LoveC function";
                        item.sortText = "2_" + name;
                        items.push(item);
                    }
                }

                return items;
            }
        },
        ".", "_"
    );

    context.subscriptions.push(completion);

// LOVEC_EDITOR_INTELLIGENCE


function createLoveCDiagnostic(
    range: vscode.Range,
    message: string,
    severity: vscode.DiagnosticSeverity,
    source: string,
    category: string
): vscode.Diagnostic {
    const diagnostic = new vscode.Diagnostic(range, message, severity);
    diagnostic.source = source;
    diagnostic.code = "lovec." + category;
    return diagnostic;
}

function classifyCompilerDiagnostic(message: string): string {
    if (/\bsemantic\b/i.test(message)) return "semantic";
    if (/\bsyntax\b|\bparse\b/i.test(message)) return "syntax";
    if (/\btype\b|\btype-check/i.test(message)) return "type";
    if (/\bcodegen\b|\bbackend\b/i.test(message)) return "backend";
    return "compiler";
}

function compilerDiagnosticSeverity(
    message: string
): vscode.DiagnosticSeverity {
    if (/\bwarning\b/i.test(message)) {
        return vscode.DiagnosticSeverity.Warning;
    }

    if (/\b(note|info|information)\b/i.test(message)) {
        return vscode.DiagnosticSeverity.Information;
    }

    return vscode.DiagnosticSeverity.Error;
}

function validateLoveCDocument(document: vscode.TextDocument): vscode.Diagnostic[] {
    const diagnostics: vscode.Diagnostic[] = [];
    const stack: Array<{ character: string; position: vscode.Position }> = [];
    const pairs: Record<string, string> = {
        ")": "(", "]": "[", "}": "{"
    };

    for (let lineNumber = 0; lineNumber < document.lineCount; lineNumber++) {
        const line = document.lineAt(lineNumber).text;
        let inString = false;
        let escaped = false;
        let comment = false;

        for (let column = 0; column < line.length; column++) {
            const character = line[column];
            const next = line[column + 1];

            if (comment) break;

            if (inString) {
                if (escaped) {
                    escaped = false;
                } else if (character === "\\") {
                    escaped = true;
                } else if (character === '"') {
                    inString = false;
                }
                continue;
            }

            if (character === '"') {
                inString = true;
                continue;
            }

            if (character === "#" || (character === "/" && next === "/")) {
                comment = true;
                break;
            }

            if ("([{".includes(character)) {
                stack.push({
                    character,
                    position: new vscode.Position(lineNumber, column)
                });
            } else if (pairs[character]) {
                const previous = stack.pop();

                if (!previous || previous.character !== pairs[character]) {
                    diagnostics.push(createLoveCDiagnostic(
                        new vscode.Range(lineNumber, column, lineNumber, column + 1),
                        "Unexpected closing delimiter: " + character,
                        vscode.DiagnosticSeverity.Error,
                        "LoveC Editor",
                        "delimiter.unexpected-closing"
                    ));
                }
            }
        }

        if (inString) {
            diagnostics.push(createLoveCDiagnostic(
                new vscode.Range(lineNumber, line.length, line.length, line.length),
                "Unterminated string literal.",
                vscode.DiagnosticSeverity.Error,
                "LoveC Editor",
                "string.unterminated"
            ));
        }
    }

    for (const item of stack) {
        diagnostics.push(createLoveCDiagnostic(
            new vscode.Range(item.position, item.position.translate(0, 1)),
            "Unclosed delimiter: " + item.character,
            vscode.DiagnosticSeverity.Error,
            "LoveC Editor",
            "delimiter.unclosed"
        ));
    }

    return diagnostics;
}

function findLoveCDefinitions(
    document: vscode.TextDocument,
    name: string
): vscode.Location[] {
    const locations: vscode.Location[] = [];
    const patterns = [
        new RegExp("\\blove_fn\\s+" + name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + "\\b", "g"),
        new RegExp("^\\s*" + name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + "\\s*:=", "gm")
    ];

    const text = document.getText();

    for (const pattern of patterns) {
        let match: RegExpExecArray | null;

        while ((match = pattern.exec(text)) !== null) {
            const offset = match.index + match[0].indexOf(name);
            const position = document.positionAt(offset);

            locations.push(new vscode.Location(
                document.uri,
                new vscode.Range(position, position.translate(0, name.length))
            ));
        }
    }

    return locations;
}


const diagnostics = vscode.languages.createDiagnosticCollection("lovec");
context.subscriptions.push(diagnostics);

const validationRuns = new Map<string, number>();
const compilerTimers = new Map<string, ReturnType<typeof setTimeout>>();
const activeCompilerProcesses = new Map<string, ChildProcess>();
let validationSequence = 0;

function stopActiveCompiler(uri: string) {
    const child = activeCompilerProcesses.get(uri);

    if (child) {
        activeCompilerProcesses.delete(uri);

        if (child.exitCode === null && !child.killed) {
            child.kill();
        }
    }
}

async function updateCompilerDiagnostics(document: vscode.TextDocument) {
    if (document.languageId !== "lovec" || document.isUntitled) {
        return;
    }

    const uri = document.uri.toString();
    const runId = ++validationSequence;
    validationRuns.set(uri, runId);
    stopActiveCompiler(uri);

    const localDiagnostics = validateLoveCDocument(document);

    try {
        const fs = await import("fs");
        const os = await import("os");

        const config = vscode.workspace.getConfiguration("lovec");
        const configuredCompiler = config.get<string>("compilerPath", "lovec1");

        const workspaceRoot = vscode.workspace.workspaceFolders?.[0]?.uri.fsPath
            ?? path.dirname(document.fileName);

        const localCompiler = path.join(
            workspaceRoot,
            "compiler",
            "lovec1",
            "build",
            process.platform === "win32" ? "lovec1.exe" : "lovec1"
        );

        const compiler = configuredCompiler === "lovec1" &&
            fs.existsSync(localCompiler)
            ? localCompiler
            : configuredCompiler;

        const executable = path.join(
            os.tmpdir(),
            "lovec-diagnostics-" + process.pid + "-" + runId +
            (process.platform === "win32" ? ".exe" : "")
        );

        let compilerDiagnostics: vscode.Diagnostic[] = [];
        let compilerProcess: ChildProcess | undefined;

        try {
            const result = await runProcess(
                compiler,
                [document.fileName, "-o", executable],
                path.dirname(document.fileName),
                child => {
                    compilerProcess = child;
                    activeCompilerProcesses.set(uri, child);
                }
            );

            if (validationRuns.get(uri) !== runId) {
                return;
            }

            const lines = result.output.split(/\r?\n/);

            for (const outputLine of lines) {
                if (!outputLine.trim()) continue;

                const match = outputLine.match(
                    /(?:at\s+)?line\s+(\d+),\s*column\s+(\d+):?\s*(.*)/i
                );

                if (match) {
                    const lineNumber = Math.max(
                        0,
                        Math.min(document.lineCount - 1, Number(match[1]) - 1)
                    );

                    const line = document.lineAt(lineNumber);
                    const column = Math.max(
                        0,
                        Math.min(line.text.length, Number(match[2]) - 1)
                    );

                    const range = new vscode.Range(
                        lineNumber,
                        column,
                        lineNumber,
                        Math.min(line.text.length, column + 1)
                    );

                    const message = match[3] || outputLine.trim();

                    compilerDiagnostics.push(createLoveCDiagnostic(
                        range,
                        message,
                        compilerDiagnosticSeverity(outputLine),
                        "LoveC Compiler",
                        classifyCompilerDiagnostic(message)
                    ));
                }
            }

            if (result.code !== 0 && compilerDiagnostics.length === 0) {
                const message = result.output.trim() ||
                    "LoveC compilation failed without a diagnostic message.";

                compilerDiagnostics.push(createLoveCDiagnostic(
                    new vscode.Range(0, 0, 0, 0),
                    message,
                    vscode.DiagnosticSeverity.Error,
                    "LoveC Compiler",
                    "compiler"
                ));
            }
        } finally {
            if (
                compilerProcess &&
                activeCompilerProcesses.get(uri) === compilerProcess
            ) {
                activeCompilerProcesses.delete(uri);
            }

            await fs.promises.rm(executable, { force: true }).catch(() => {});
        }

        if (validationRuns.get(uri) === runId) {
            diagnostics.set(document.uri, [
                ...localDiagnostics,
                ...compilerDiagnostics
            ]);
        }
    } catch (error) {
        if (validationRuns.get(uri) === runId) {
            const message = error instanceof Error
                ? error.message
                : String(error);

            diagnostics.set(document.uri, [
                ...localDiagnostics,
                createLoveCDiagnostic(
                    new vscode.Range(0, 0, 0, 0),
                    "Could not run LoveC compiler: " + message,
                    vscode.DiagnosticSeverity.Warning,
                    "LoveC Extension",
                    "compiler.unavailable"
                )
            ]);
        }
    }
}

function updateLocalDiagnostics(document: vscode.TextDocument) {
    if (document.languageId === "lovec") {
        diagnostics.set(document.uri, validateLoveCDocument(document));
    }
}

function scheduleCompilerDiagnostics(document: vscode.TextDocument) {
    if (document.languageId !== "lovec" || document.isUntitled) {
        return;
    }

    const uri = document.uri.toString();

    // Stop an outdated check as soon as the document changes.
    validationRuns.set(uri, ++validationSequence);
    stopActiveCompiler(uri);

    const previousTimer = compilerTimers.get(uri);

    if (previousTimer) {
        clearTimeout(previousTimer);
    }

    const timer = setTimeout(() => {
        compilerTimers.delete(uri);

        if (!document.isClosed) {
            void updateCompilerDiagnostics(document);
        }
    }, 500);

    compilerTimers.set(uri, timer);
}

function cancelCompilerDiagnostics(document: vscode.TextDocument) {
    const uri = document.uri.toString();
    const timer = compilerTimers.get(uri);

    if (timer) {
        clearTimeout(timer);
        compilerTimers.delete(uri);
    }

    stopActiveCompiler(uri);
}

context.subscriptions.push(
    vscode.workspace.onDidOpenTextDocument(document => {
        updateLocalDiagnostics(document);
        void updateCompilerDiagnostics(document);
    }),
    vscode.workspace.onDidChangeTextDocument(event => {
        updateLocalDiagnostics(event.document);
        scheduleCompilerDiagnostics(event.document);
    }),
    vscode.workspace.onDidSaveTextDocument(document => {
        cancelCompilerDiagnostics(document);
        void updateCompilerDiagnostics(document);
    }),
    vscode.workspace.onDidCloseTextDocument(document => {
        cancelCompilerDiagnostics(document);
        validationRuns.delete(document.uri.toString());
        diagnostics.delete(document.uri);
    })
);

for (const document of vscode.workspace.textDocuments) {
    updateLocalDiagnostics(document);
    if (!document.isDirty) {
        void updateCompilerDiagnostics(document);
    }
}


// LOVEC_CODE_ACTIONS

const codeActionProvider = vscode.languages.registerCodeActionsProvider(
    { language: "lovec" },
    {
        provideCodeActions(document, range, context) {
            const actions: vscode.CodeAction[] = [];
            const allDiagnostics = vscode.languages.getDiagnostics(
                document.uri
            );

            const unclosed = allDiagnostics.filter(
                diagnostic =>
                    diagnostic.code === "lovec.delimiter.unclosed"
            );

            const unexpected = allDiagnostics.filter(
                diagnostic =>
                    diagnostic.code === "lovec.delimiter.unexpected-closing"
            );

            for (const diagnostic of context.diagnostics) {
                if (
                    diagnostic.code ===
                    "lovec.delimiter.unexpected-closing"
                ) {
                    const character = document.getText(diagnostic.range);

                    if ([")", "]", "}"].includes(character)) {
                        const action = new vscode.CodeAction(
                            "Remove unexpected closing delimiter",
                            vscode.CodeActionKind.QuickFix
                        );

                        const edit = new vscode.WorkspaceEdit();
                        edit.delete(document.uri, diagnostic.range);

                        action.edit = edit;
                        action.diagnostics = [diagnostic];
                        action.isPreferred = true;
                        actions.push(action);
                    }
                }

                if (diagnostic.code === "lovec.string.unterminated") {
                    const line = document.lineAt(
                        diagnostic.range.start.line
                    );

                    if (
                        diagnostic.range.start.character === line.text.length
                    ) {
                        const action = new vscode.CodeAction(
                            "Insert missing closing quote",
                            vscode.CodeActionKind.QuickFix
                        );

                        const edit = new vscode.WorkspaceEdit();
                        edit.insert(
                            document.uri,
                            diagnostic.range.start,
                            '"'
                        );

                        action.edit = edit;
                        action.diagnostics = [diagnostic];
                        action.isPreferred = true;
                        actions.push(action);
                    }
                }

                if (
                    diagnostic.code === "lovec.delimiter.unclosed" &&
                    unclosed.length === 1
                ) {
                    const opener = document.getText(diagnostic.range);
                    const closing: Record<string, string> = {
                        "(": ")",
                        "[": "]",
                        "{": "}"
                    };

                    const expected = closing[opener];

                    if (expected) {
                        const action = new vscode.CodeAction(
                            "Insert matching closing delimiter",
                            vscode.CodeActionKind.QuickFix
                        );

                        const edit = new vscode.WorkspaceEdit();
                        const text = document.getText();
                        const newline =
                        document.eol === vscode.EndOfLine.CRLF
                            ? "\r\n"
                            : "\n";
                    const suffix =
                        text.endsWith("\n") || text.endsWith("\r")
                            ? ""
                            : newline;

                        edit.insert(
                            document.uri,
                            document.positionAt(text.length),
                            suffix + expected
                        );

                        action.edit = edit;
                        action.diagnostics = [diagnostic];
                        action.isPreferred = true;
                        actions.push(action);
                    }
                }
            }

            // Fix all independently diagnosed unexpected closing delimiters.
            if (unexpected.length > 1) {
                const action = new vscode.CodeAction(
                    "Fix All: Remove unexpected closing delimiters",
                    vscode.CodeActionKind.SourceFixAll
                );

                const edit = new vscode.WorkspaceEdit();

                for (const diagnostic of unexpected) {
                    edit.delete(document.uri, diagnostic.range);
                }

                action.edit = edit;
                action.diagnostics = unexpected;
                actions.push(action);
            }

            // Close nested delimiters in reverse opening order.
            if (unclosed.length > 1 && unexpected.length === 0) {
                const closing: Record<string, string> = {
                    "(": ")",
                    "[": "]",
                    "{": "}"
                };

                const closers = [...unclosed]
                    .sort((a, b) =>
                        b.range.start.compareTo(a.range.start)
                    )
                    .map(diagnostic =>
                        closing[document.getText(diagnostic.range)]
                    );

                if (closers.every(Boolean)) {
                    const action = new vscode.CodeAction(
                        "Fix All: Insert matching closing delimiters",
                        vscode.CodeActionKind.SourceFixAll
                    );

                    const edit = new vscode.WorkspaceEdit();
                    const text = document.getText();
                    const newline =
                        document.eol === vscode.EndOfLine.CRLF
                            ? "\r\n"
                            : "\n";
                    const suffix =
                        text.endsWith("\n") || text.endsWith("\r")
                            ? ""
                            : newline;

                    edit.insert(
                        document.uri,
                        document.positionAt(text.length),
                        suffix + closers.join("")
                    );

                    action.edit = edit;
                    action.diagnostics = unclosed;
                    actions.push(action);
                }
            }

            // Explicit refactoring: surround the selected code with parentheses.
            if (!range.isEmpty) {
                const action = new vscode.CodeAction(
                    "Surround selection with parentheses",
                    vscode.CodeActionKind.RefactorRewrite
                );

                const edit = new vscode.WorkspaceEdit();
                edit.insert(document.uri, range.start, "(");
                edit.insert(document.uri, range.end, ")");

                action.edit = edit;
                actions.push(action);
            }

            return actions;
        }
    },
    {
        providedCodeActionKinds: [
            vscode.CodeActionKind.QuickFix,
            vscode.CodeActionKind.SourceFixAll,
            vscode.CodeActionKind.RefactorRewrite
        ]
    }
);

context.subscriptions.push(codeActionProvider);

// Go to Definition for LoveC functions and := variable declarations.
context.subscriptions.push(
    vscode.languages.registerDefinitionProvider(
        { language: "lovec" },
        {
            provideDefinition(document, position) {
                const range = document.getWordRangeAtPosition(position);
                if (!range) return undefined;

                const name = document.getText(range);
                return findLoveCDefinitions(document, name);
            }
        }
    )
);

// Document Outline: functions and variable declarations.
context.subscriptions.push(
    vscode.languages.registerDocumentSymbolProvider(
        { language: "lovec" },
        {
            provideDocumentSymbols(document) {
                const symbols: vscode.DocumentSymbol[] = [];

                for (let i = 0; i < document.lineCount; i++) {
                    const line = document.lineAt(i);
                    const functionMatch = line.text.match(
                        /^\s*love_fn\s+([A-Za-z_][A-Za-z0-9_]*)/
                    );

                    const variableMatch = line.text.match(
                        /^\s*([A-Za-z_][A-Za-z0-9_]*)\s*:=/
                    );

                    if (functionMatch) {
                        const range = new vscode.Range(
                            i, 0, i, line.text.length
                        );

                        symbols.push(new vscode.DocumentSymbol(
                            functionMatch[1],
                            "LoveC function",
                            vscode.SymbolKind.Function,
                            range,
                            new vscode.Range(
                                i,
                                line.text.indexOf(functionMatch[1]),
                                i,
                                line.text.indexOf(functionMatch[1]) + functionMatch[1].length
                            )
                        ));
                    } else if (variableMatch) {
                        const range = new vscode.Range(
                            i, 0, i, line.text.length
                        );

                        symbols.push(new vscode.DocumentSymbol(
                            variableMatch[1],
                            "LoveC variable",
                            vscode.SymbolKind.Variable,
                            range,
                            new vscode.Range(
                                i,
                                line.text.indexOf(variableMatch[1]),
                                i,
                                line.text.indexOf(variableMatch[1]) + variableMatch[1].length
                            )
                        ));
                    }
                }

                return symbols;
            }
        }
    )
);

// Hover documentation for built-in LoveC keywords and functions.
const hoverDocumentation: Record<string, string> = {
    "love_fn": "Declares a LoveC function.",
    "love_return": "Returns a value from the current function.",
    "love_say": "Prints a value to the program output.",
    "love_read": "Reads input from the user.",
    "love_while": "Starts a while loop.",
    "love_for": "Starts a for loop.",
    "love_break": "Exits the current loop.",
    "love_continue": "Continues with the next loop iteration.",
    "love_use": "Imports a LoveC module.",
    "love_count": "Returns the count of elements in a supported value.",
    "love_random": "Generates a random integer within the supplied range.",
    "otherwise": "Alternative branch of a conditional statement.",
    "end": "Closes a LoveC block.",
    "int": "Integer type.",
    "float": "Floating-point type.",
    "bool": "Boolean type.",
    "string": "String type.",
    "array": "Array type."
};

context.subscriptions.push(
    vscode.languages.registerHoverProvider(
        { language: "lovec" },
        {
            provideHover(document, position) {
                const range = document.getWordRangeAtPosition(position);
                if (!range) return undefined;

                const word = document.getText(range);
                const description = hoverDocumentation[word];

                if (!description) return undefined;

                const markdown = new vscode.MarkdownString();
                markdown.appendCodeblock(word, "lovec");
                markdown.appendMarkdown(description);

                return new vscode.Hover(markdown, range);
            }
        }
    )
);
}



export function deactivate() {}
