const assert = require("assert").strict;
const vscode = require("vscode");

suite("LoveC Code Actions Integration", () => {
    const extensionId = "lovec-project.lovec-language";

    async function activateLoveC() {
        const extension = vscode.extensions.getExtension(extensionId);

        assert.ok(extension, "LoveC extension must be available");

        await extension.activate();
    }

    async function openLoveCDocument(content) {
        const document = await vscode.workspace.openTextDocument({
            language: "lovec",
            content
        });

        await vscode.window.showTextDocument(document);
        return document;
    }

    async function waitForDiagnostic(document, code) {
        const deadline = Date.now() + 5000;

        while (Date.now() < deadline) {
            const diagnostics =
                vscode.languages.getDiagnostics(document.uri);

            if (diagnostics.some(item => item.code === code)) {
                return diagnostics;
            }

            await new Promise(resolve => setTimeout(resolve, 50));
        }

        throw new Error(`Diagnostic not found: ${code}`);
    }

    async function getActions(document, range) {
        return await vscode.commands.executeCommand(
            "vscode.executeCodeActionProvider",
            document.uri,
            range
        );
    }

    async function applyAction(document, actions, title) {
        const action = actions.find(item => item.title === title);

        assert.ok(action, `Missing action: ${title}`);
        assert.ok(action.edit, "Action must contain a WorkspaceEdit");

        const applied = await vscode.workspace.applyEdit(action.edit);
        assert.equal(applied, true, "WorkspaceEdit should apply");

        return document.getText();
    }

    setup(async () => {
        await activateLoveC();
    });

    test("Remove unexpected closing delimiter", async () => {
        const document = await openLoveCDocument(
            'loveprint("Hello"))'
        );

        await waitForDiagnostic(
            document,
            "lovec.delimiter.unexpected-closing"
        );

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, document.lineAt(0).text.length)
        );

        const result = await applyAction(
            document,
            actions,
            "Remove unexpected closing delimiter"
        );

        assert.equal(result, 'loveprint("Hello")');
    });

    test("Insert missing closing quote", async () => {
        const document = await openLoveCDocument(
            'loveprint("Hello'
        );

        await waitForDiagnostic(
            document,
            "lovec.string.unterminated"
        );

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, document.lineAt(0).text.length)
        );

        const result = await applyAction(
            document,
            actions,
            "Insert missing closing quote"
        );

        assert.equal(result, 'loveprint("Hello"');
    });

    test("Insert matching closing delimiter", async () => {
        const document = await openLoveCDocument(
            'loveprint("Hello"'
        );

        await waitForDiagnostic(
            document,
            "lovec.delimiter.unclosed"
        );

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, document.lineAt(0).text.length)
        );

        const result = await applyAction(
            document,
            actions,
            "Insert matching closing delimiter"
        );

        assert.equal(result, 'loveprint("Hello"\n)');
    });

    test("Fix All unexpected closing delimiters", async () => {
        const document = await openLoveCDocument("foo))");

        await waitForDiagnostic(
            document,
            "lovec.delimiter.unexpected-closing"
        );

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, 5)
        );

        const result = await applyAction(
            document,
            actions,
            "Fix All: Remove unexpected closing delimiters"
        );

        assert.equal(result, "foo");
    });

    test("Fix All nested unclosed delimiters", async () => {
        const document = await openLoveCDocument("foo((");

        await waitForDiagnostic(
            document,
            "lovec.delimiter.unclosed"
        );

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, 5)
        );

        const result = await applyAction(
            document,
            actions,
            "Fix All: Insert matching closing delimiters"
        );

        assert.equal(result, "foo((\n))");
    });

    test("Surround selected code with parentheses", async () => {
        const document = await openLoveCDocument("abc");

        const actions = await getActions(
            document,
            new vscode.Range(0, 0, 0, 3)
        );

        const result = await applyAction(
            document,
            actions,
            "Surround selection with parentheses"
        );

        assert.equal(result, "(abc)");
    });
});
