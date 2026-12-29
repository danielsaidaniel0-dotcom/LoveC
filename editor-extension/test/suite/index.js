const Mocha = require("mocha");
const path = require("path");

function run() {
    console.log("===== LOVEC TEST SUITE STARTED =====");
    const mocha = new Mocha({
        ui: "tdd",
        color: true,
        reporter: "spec",
        timeout: 15000
    });

    mocha.addFile(
        path.resolve(__dirname, "codeActions.test.js")
    );

    mocha.addFile(
        path.resolve(__dirname, "lspIntegration.test.js")
    );

    return new Promise((resolve, reject) => {
        try {
            mocha.run(failures => {
                console.log(`===== MOCHA FINISHED: ${failures} FAILURE(S) =====`);
                if (failures > 0) {
                    reject(new Error(
                        `${failures} integration test(s) failed.`
                    ));
                } else {
                    resolve();
                }
            });
        } catch (error) {
            reject(error);
        }
    });
}

module.exports = { run };
