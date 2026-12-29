const path = require("path");
const { runTests } = require("@vscode/test-electron");

async function main() {
    console.log("===== STARTING LOVEC VSCODIUM TEST HOST =====");
    try {
        const exitCode = await runTests({
            vscodeExecutablePath:
                process.env.VSCODIUM_EXECUTABLE ||
                "/usr/share/codium/codium",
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
        console.log(`===== VSCODIUM TEST HOST EXIT CODE: ${exitCode} =====`);
        if (exitCode !== 0) {
            process.exitCode = 1;
        }
    } catch (error) {
        console.error("LoveC extension integration tests failed:");
        console.error(error);
        process.exit(1);
    }
}

main();
