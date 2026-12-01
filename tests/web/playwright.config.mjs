// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Playwright settings for the browser tests (AP-6.7b4): Chromium only, one test at a time
// (each loads the whole program), WebGL through SwiftShader on machines without a GPU.
import { defineConfig } from "@playwright/test";

export default defineConfig({
    testDir: ".",
    workers: 1,
    retries: 0,
    reporter: [["list"], ["junit", { outputFile: "web-browser-tests.xml" }]],
    use: {
        browserName: "chromium",
        viewport: { width: 1280, height: 800 },
        launchOptions: { args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"] },
    },
});
