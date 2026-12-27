import * as vscode from "vscode";
import { spawn } from "child_process";
import * as path from "path";

function runProcess(
    executable: string,
    args: string[],
    cwd: string
): Promise<{ code: number; output: string }> {
    return new Promise((resolve, reject) => {
        const child = spawn(executable, args, {
            cwd,
            shell: false,
            windowsHide: true
        });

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

    const completion = vscode.languages.registerCompletionItemProvider(
        { language: "lovec" },
        {
            provideCompletionItems() {
                return keywords.map(word => {
                    const item = new vscode.CompletionItem(
                        word,
                        vscode.CompletionItemKind.Keyword
                    );
                    item.detail = "LoveC 1.0.0";
                    return item;
                });
            }
        }
    );

    context.subscriptions.push(completion);
}

export function deactivate() {}
