const assert = require("assert").strict;
const vscode = require("vscode");
const fs = require("fs");
const path = require("path");

suite("LoveC Language Server Integration", () => {
    const extensionId = "lovec-project.lovec-language";

    let workspaceRoot;
    let testDirectory;
    const documents = [];

    async function openFile(name, content) {
        const filePath = path.join(testDirectory, name);
        fs.mkdirSync(path.dirname(filePath), { recursive: true });
        fs.writeFileSync(filePath, content);

        const document = await vscode.workspace.openTextDocument(
            vscode.Uri.file(filePath)
        );

        await vscode.window.showTextDocument(document);
        documents.push(document);

        return document;
    }

    async function waitFor(predicate, description, timeout = 10000) {
        const deadline = Date.now() + timeout;

        while (Date.now() < deadline) {
            const result = predicate();
            if (result) return result;

            await new Promise(resolve => setTimeout(resolve, 100));
        }

        throw new Error("Timed out waiting for: " + description);
    }

    setup(async () => {
        const extension = vscode.extensions.getExtension(extensionId);

        assert.ok(extension, "LoveC extension must be installed");
        await extension.activate();

        assert.ok(
            vscode.workspace.workspaceFolders?.length,
            "LoveC workspace must be open"
        );

        workspaceRoot = vscode.workspace.workspaceFolders[0].uri.fsPath;

        if (!testDirectory) {
            testDirectory = fs.mkdtempSync(
                path.join(workspaceRoot, ".lovec-vscodium-test-")
            );
        }
    });

    test("Language Server starts and publishes compiler diagnostics", async () => {
        const document = await openFile(
            "diagnostics.lc",
            'love_fn main() -> int\n    love_return "wrong"\n'
        );

        const diagnostics = await waitFor(() => {
            const items = vscode.languages.getDiagnostics(document.uri);
            return items.find(item => item.source === "LoveC");
        }, "LoveC Language Server diagnostics");

        assert.ok(diagnostics.message.length > 0);
        console.log("Verified: diagnostics came from the LoveC Language Server.");
    });

    test("Language Server provides completion", async () => {
        const document = await openFile(
            "completion.lc",
            "love_fn main() -> int\n    love_return 0\nend\n"
        );

        const items = await vscode.commands.executeCommand(
            "vscode.executeCompletionItemProvider",
            document.uri,
            new vscode.Position(1, 4)
        );

        assert.ok(items, "Completion provider must return items");

        const completionItems = Array.isArray(items)
            ? items
            : items.items;

        assert.ok(
            Array.isArray(completionItems),
            "Completion response must contain an item array"
        );

        assert.ok(
            completionItems.some(item => item.label === "love_random"),
            "LoveC built-in completion must include love_random"
        );
    });

    test("Language Server provides hover information", async () => {
        const source =
            "love_fn main() -> int\n" +
            "    love_say love_random(1, 2)\n" +
            "    love_return 0\n" +
            "end\n";

        const document = await openFile("hover.lc", source);
        const character = document.lineAt(1).text.indexOf("love_random") + 2;

        const hovers = await vscode.commands.executeCommand(
            "vscode.executeHoverProvider",
            document.uri,
            new vscode.Position(1, character)
        );

        assert.ok(hovers?.length, "Hover information must be returned");

        const contents = hovers.flatMap(item =>
            item.contents.map(content =>
                typeof content === "string" ? content : content.value
            )
        ).join("\n");

        assert.ok(
            contents.includes("love_random"),
            "Hover must describe love_random"
        );
    });

    test("Language Server provides Go to Definition", async () => {
        const source =
            "love_fn greet() -> int\n" +
            "    love_return 0\n" +
            "end\n\n" +
            "love_fn main() -> int\n" +
            "    greet()\n" +
            "    love_return 0\n" +
            "end\n";

        const document = await openFile("definition.lc", source);

        const definitions = await vscode.commands.executeCommand(
            "vscode.executeDefinitionProvider",
            document.uri,
            new vscode.Position(5, 5)
        );

        assert.ok(definitions?.length, "Definition must be returned");
        assert.equal(definitions[0].range.start.line, 0);
        assert.equal(definitions[0].range.start.character, 8);
    });

    test("Language Server provides document symbols", async () => {
        const document = await openFile(
            "symbols.lc",
            "love_fn greet() -> int\n" +
            "    love_return 0\n" +
            "end\n\n" +
            "love_fn main() -> int\n" +
            "    love_return 0\n" +
            "end\n"
        );

        const symbols = await vscode.commands.executeCommand(
            "vscode.executeDocumentSymbolProvider",
            document.uri
        );

        assert.ok(symbols?.length >= 2);
        assert.ok(symbols.some(symbol => symbol.name === "greet"));
        assert.ok(symbols.some(symbol => symbol.name === "main"));
    });

    test("Language Server formats LoveC documents", async () => {
        const document = await openFile(
            "formatting.lc",
            "love_fn main() -> int\n" +
            "love_say \"Hello\"\n" +
            "love_return 0\n" +
            "end\n"
        );

        const edits = await vscode.commands.executeCommand(
            "vscode.executeFormatDocumentProvider",
            document.uri,
            {
                tabSize: 4,
                insertSpaces: true
            }
        );

        assert.ok(edits?.length, "Formatting edits must be returned");

        const workspaceEdit = new vscode.WorkspaceEdit();
        workspaceEdit.set(document.uri, edits);

        const applied = await vscode.workspace.applyEdit(workspaceEdit);
        assert.equal(applied, true);

        assert.ok(
            document.getText().includes('    love_say "Hello"'),
            "Formatter must indent function body"
        );
    });

    test("LoveC Compile and Run command works", async () => {
        const document = await openFile(
            "compile_run.lc",
            "love_fn main() -> int\n" +
            '    love_say "VSCodium Compile Run Passed"\n' +
            "    love_return 0\n" +
            "end\n"
        );

        await document.save();

        await vscode.commands.executeCommand("lovec.compileAndRun");

        const executable = path.join(
            testDirectory,
            "compile_run" + (process.platform === "win32" ? ".exe" : "")
        );

        assert.ok(
            fs.existsSync(executable),
            "Compile and Run must produce the executable"
        );
    });

    teardown(async () => {
        await vscode.commands.executeCommand(
            "workbench.action.closeAllEditors"
        );

        if (testDirectory && fs.existsSync(testDirectory)) {
            fs.rmSync(testDirectory, { recursive: true, force: true });
        }
    });
});
