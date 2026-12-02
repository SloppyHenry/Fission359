// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Browser smoke test of the WebAssembly build (AP-6.7b4, ADR-0014): the page loads with
// cross-origin isolation, the program reports its first frame, and a box is placed through the
// same --simulate steps as the desktop window tests (passed as URL parameters). The screenshot
// is kept as a CI artifact. Runs in CI only (Playwright, Chromium headless).
//
//   FISSION_WEB_URL=http://localhost:8359 npx playwright test tests/web

import { test, expect } from "@playwright/test";

const base = process.env.FISSION_WEB_URL || "http://localhost:8359";
const shots = process.env.FISSION_WEB_SHOTS || "web-shots";

test.setTimeout(240_000);

function collect(page) {
    const lines = [];
    page.on("console", (message) => lines.push(message.text()));
    page.on("pageerror", (error) => lines.push("pageerror: " + error.message));
    return lines;
}

test("the page loads and the program draws its first frame", async ({ page }) => {
    const lines = collect(page);
    await page.goto(`${base}/index.html?language=en`);
    expect(await page.evaluate(() => window.crossOriginIsolated)).toBe(true);
    await expect.poll(() => lines.some((line) => line.includes("start time:")), {
        timeout: 180_000,
        message: "the program did not report its first frame:\n" + lines.join("\n"),
    }).toBe(true);
    await page.waitForTimeout(2000);
    await page.screenshot({ path: `${shots}/start.png` });
    expect(lines.filter((line) => line.startsWith("pageerror"))).toEqual([]);
});

test("a box is placed through simulated steps", async ({ page }) => {
    const lines = collect(page);
    // The program starts with a box; put:box adds a second one.
    const steps = "put:box;recipe:box,box";
    await page.goto(
        `${base}/index.html?language=en&smoke-test=/tmp/web-smoke.png&simulate=${encodeURIComponent(steps)}`);
    await expect.poll(() => page.evaluate(() => window.fissionExit), {
        timeout: 180_000,
        message: "the simulated run did not end:\n" + lines.join("\n"),
    }).not.toBeUndefined();
    await page.screenshot({ path: `${shots}/box.png` });
    expect(await page.evaluate(() => window.fissionExit), lines.join("\n")).toBe(0);
});

// The sketch solver runs in the browser: a level line gets its rule "level" and a typed length of
// 30 mm, both solved by PlaneGCS. Before the fix the program hung here (the solver waited for a
// helper thread that the browser could not start), so the run never ended.
test("a level line is drawn and given a typed length", async ({ page }) => {
    const lines = collect(page);
    const steps = "menu:sketch;click:60,60;expectsketch:active;key:L;sketchclickmm:-40,0;" +
        "sketchmovemm:0,0;type:30;key:Return;key:Escape;expectsketchelements:line=1;" +
        "expectsketchsize:30,0;menu:sketchtool.rectangle;sketchclickmm:-40,-30;sketchclickmm:40,30;" +
        "expectsketchelements:line=5";
    await page.goto(
        `${base}/index.html?language=en&camera=0%2C90%2C260&smoke-test=/tmp/web-sketch.png&simulate=${encodeURIComponent(steps)}`);
    await expect.poll(() => page.evaluate(() => window.fissionExit), {
        timeout: 180_000,
        message: "the sketch run did not end (the solver hangs?):\n" + lines.join("\n"),
    }).not.toBeUndefined();
    await page.screenshot({ path: `${shots}/sketch.png` });
    expect(await page.evaluate(() => window.fissionExit), lines.join("\n")).toBe(0);
});
