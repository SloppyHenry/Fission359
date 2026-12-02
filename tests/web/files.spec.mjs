// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Files in the browser (AP-6.7c): saving hands the project over as a download, the downloaded file
// opens again through the browser's file chooser, and autosave keeps the work in the browser's own
// storage (IndexedDB), where a reload finds it.

import { expect, test } from "@playwright/test";
import fs from "node:fs";

const base = process.env.FISSION_WEB_URL ?? "http://127.0.0.1:8359";
const shots = process.env.FISSION_WEB_SHOTS ?? "web-shots";
const started = { timeout: 180_000 };

// Each test starts the program twice; the first start compiles about 80 MB of WebAssembly.
test.setTimeout(300_000);

function collect(page) {
    const lines = [];
    page.on("console", (message) => lines.push(message.text()));
    // "ExitStatus" is how the program ends a test run in the browser, not an error.
    page.on("pageerror", (error) => {
        if (error.message !== "ExitStatus") {
            lines.push("pageerror: " + error.message);
        }
    });
    return lines;
}

async function waitFor(lines, text, timeout = 180_000) {
    await expect.poll(() => lines.some((line) => line.includes(text)), {
        timeout,
        message: `no "${text}" in:\n` + lines.join("\n"),
    }).toBe(true);
}

test("saving downloads the project and the download opens again", async ({ page }, info) => {
    const lines = collect(page);
    // The program starts with a box; a second one is put down, then "Save" is chosen.
    const steps = "put:box;menu:save;wait:2000;expectmodified:false;wait:2000";
    const download = page.waitForEvent("download", started);
    await page.goto(`${base}/index.html?language=en&smoke-test=/tmp/save.png&simulate=${encodeURIComponent(steps)}`);
    const file = await download;
    expect(file.suggestedFilename()).toBe("Fission359.fission");
    const saved = info.outputPath("Fission359.fission");
    await file.saveAs(saved);
    expect(fs.statSync(saved).size).toBeGreaterThan(200);
    expect(fs.readFileSync(saved).subarray(0, 2).toString()).toBe("PK"); // a zip container

    // Open it again: the program asks for a file with the browser's own chooser, and the two
    // boxes of the saved project are back.
    const opened = collect(page);
    // A browser shows its file chooser only shortly after a real click of the person (as when
    // "Open" is clicked); here a click on the status bar stands in for it, until the chooser comes.
    let chosen = null;
    page.once("filechooser", (chooser) => { chosen = chooser; });
    const again = "wait:2000;menu:open;wait:8000;recipe:box,box";
    await page.goto(`${base}/index.html?language=en&smoke-test=/tmp/open.png&simulate=${encodeURIComponent(again)}`);
    await waitFor(opened, "start time:");
    for (let i = 0; i < 40 && chosen === null; ++i) {
        await page.mouse.click(640, 790);
        await page.waitForTimeout(500);
    }
    expect(chosen, "no file chooser:\n" + opened.join("\n")).not.toBeNull();
    await chosen.setFiles(saved);
    await waitFor(opened, "fission: file ready /upload/Fission359.fission");
    await expect.poll(() => page.evaluate(() => window.fissionExit), {
        timeout: 60_000,
        message: "the run did not end:\n" + opened.join("\n"),
    }).not.toBeUndefined();
    await page.screenshot({ path: `${shots}/opened.png` });
    expect(await page.evaluate(() => window.fissionExit), opened.join("\n")).toBe(0);
    expect(lines.concat(opened).filter((line) => line.startsWith("pageerror"))).toEqual([]);
});

test("autosave keeps the work in the browser's storage", async ({ page }) => {
    const lines = collect(page);
    await page.goto(
        `${base}/index.html?language=en&smoke-test=/tmp/autosave.png&simulate=${encodeURIComponent("put:box;autosave:;wait:120000")}`);
    await waitFor(lines, "fission: browser storage ready");
    await waitFor(lines, "fission: browser storage written", 60_000);
    // The storage is written every few seconds; wait until the rescue file itself is in it (the
    // first write may come before the autosave).
    const storedKeys = () =>
        page.evaluate(
            () =>
                new Promise((resolve) => {
                    const request = indexedDB.open("/persist");
                    request.onerror = () => resolve([]);
                    request.onsuccess = () => {
                        const db = request.result;
                        const keys = db.transaction("FILE_DATA").objectStore("FILE_DATA").getAllKeys();
                        keys.onsuccess = () => resolve(keys.result.map(String));
                        keys.onerror = () => resolve([]);
                    };
                }));
    let stored = [];
    await expect.poll(async () => {
        stored = await storedKeys();
        return stored.some((key) => key.startsWith("/persist/recovery/") && key.endsWith(".json"));
    }, { timeout: 60_000, message: "no rescue file in the storage" }).toBe(true);
    console.log("stored before the reload:\n" + stored.filter((key) => key.includes("recovery")).join("\n"));

    // The page is reloaded while the program still runs (no clean end, like a closed tab): the
    // next start finds the storage again and offers the rescued work.
    const again = collect(page);
    await page.reload();
    await waitFor(again, "fission: browser storage ready");
    await waitFor(again, "start time:");
    // The page before did not end cleanly: its work is offered, and the card is not hidden by
    // the first-run question.
    await waitFor(again, "fission: rescued work offered", 60_000);
    await page.screenshot({ path: `${shots}/after-reload.png` });
    expect(lines.concat(again).filter((line) => line.startsWith("pageerror"))).toEqual([]);

    // Restoring brings the box back.
    const restored = collect(page);
    await page.goto(
        `${base}/index.html?language=en&smoke-test=/tmp/restored.png&simulate=${encodeURIComponent("rescue:restore")}`);
    await waitFor(restored, "fission: browser storage ready");
    await expect.poll(() => page.evaluate(() => window.fissionExit), {
        timeout: 60_000,
        message: "the run did not end:\n" + restored.join("\n"),
    }).not.toBeUndefined();
    await page.screenshot({ path: `${shots}/restored.png` });
    expect(await page.evaluate(() => window.fissionExit), restored.join("\n")).toBe(0);
});
