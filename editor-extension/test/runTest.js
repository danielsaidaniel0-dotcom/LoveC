const path = require("path");
const { runTests } = require("@vscode/test-electron");

async function main() {
    const editorName =
        process.env.LOVEC_EDITOR_NAME || "VSCodium";

    const editorExecutable =
        process.env.LOVEC_EDITOR_EXECUTABLE ||
        process.env.VSCODIUM_EXECUTABLE ||
        "/usr/share/codium/codium";

    console.log(`===== STARTING LOVEC ${editorName} TEST HOST =====`);
    console.log(`Executable: ${editorExecutable}`);

    try {
        const exitCode = await runTests({
            vscodeExecutablePath: editorExecutable,
            extensionDevelopmentPath: path.resolve(__dirname, ".."),
            extensionTestsPath: path.resolve(
                __dirname,
                "suite",
                "index"
            ),
            launchArgs: [
                "--no-sandbox",
                "--disable-gpu",
                "--disable-dev-shm-usage",
                path.resolve(__dirname, "..", "..")
            ]
        });

        console.log(
            `===== ${editorName.toUpperCase()} TEST HOST EXIT CODE: ${exitCode} =====`
        );

        if (exitCode !== 0) {
            process.exitCode = 1;
        }
    } catch (error) {
        console.error(
            `LoveC ${editorName} integration tests failed:`
        );
        console.error(error);
        process.exit(1);
    }
}

main();
