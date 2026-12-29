import * as vscode from "vscode";
import {
    LanguageClient,
    LanguageClientOptions,
    ServerOptions,
    TransportKind
} from "vscode-languageclient/node";
import { spawn, ChildProcess } from "child_process";
import * as path from "path";

let languageClient: LanguageClient | undefined;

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

    // Start the LoveC Language Server.
    const serverPath = vscode.workspace
        .getConfiguration("lovec")
        .get<string>("serverPath", "lovec-lsp");

    const serverOptions: ServerOptions = {
        command: serverPath,
        args: [],
        transport: TransportKind.stdio
    };

    const clientOptions: LanguageClientOptions = {
        documentSelector: [
            { scheme: "file", language: "lovec" }
        ]
    };

    languageClient = new LanguageClient(
        "lovec",
        "LoveC Language Server",
        serverOptions,
        clientOptions
    );

    context.subscriptions.push(languageClient);

    void languageClient.start().catch(error => {
        const message = error instanceof Error
            ? error.message
            : String(error);

        output.appendLine(
            "LoveC Language Server failed to start: " + message
        );

        vscode.window.showErrorMessage(
            "Could not start LoveC Language Server: " + message
        );
    });

    const snippets: Array<[string, string, string]> = [
        ["main", "Main function", "love_fn main() -> int\\n    ${0}\\n    love_return 0\\nend"],
        ["fn", "Function declaration", "love_fn ${1:name}(${2}) -> ${3:int}\\n    ${0}\\nend"],
        ["if", "Conditional statement", "if ${1:condition}?\\n    ${0}\\notherwise\\n    \\nend"],
        ["while", "While loop", "love_while ${1:condition}?\\n    ${0}\\nend"],
        ["for", "For loop", "love_for ${1:item} in ${2:items}\\n    ${0}\\nend"],
        ["say", "Print a value", "love_say ${1:value}"],
        ["use", "Import a module", "love_use ${1:module}"],
        ["array", "Array declaration", "${1:items} := [${2}]"]
    ];

    const completion = vscode.languages.registerCompletionItemProvider(
        { language: "lovec" },
        {
            provideCompletionItems() {
                return snippets.map(([prefix, description, body]) => {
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

                    return item;
                });
            }
        }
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

const localDiagnostics =
    vscode.languages.createDiagnosticCollection("lovec-local");
context.subscriptions.push(localDiagnostics);

function updateLocalDiagnostics(document: vscode.TextDocument) {
    if (document.languageId === "lovec") {
        localDiagnostics.set(
            document.uri,
            validateLoveCDocument(document)
        );
    }
}

context.subscriptions.push(
    vscode.workspace.onDidOpenTextDocument(document => {
        updateLocalDiagnostics(document);
    }),
    vscode.workspace.onDidChangeTextDocument(event => {
        updateLocalDiagnostics(event.document);
    }),
    vscode.workspace.onDidSaveTextDocument(document => {
        updateLocalDiagnostics(document);
    }),
    vscode.workspace.onDidCloseTextDocument(document => {
        localDiagnostics.delete(document.uri);
    })
);

for (const document of vscode.workspace.textDocuments) {
    updateLocalDiagnostics(document);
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


};





export async function deactivate(): Promise<void> {
    if (languageClient) {
        await languageClient.stop();
        languageClient = undefined;
    }
}
