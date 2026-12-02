# AP-6.7 Browser-Version

**Größe:** XL (Teilpakete a–d) · **Phasendatei:** AP-6.7 · **ADR:** [0014](../../adr/0014-browser-version.md)

## Ziel
Wer Fission359 ausprobieren will, öffnet eine Internetadresse und konstruiert sofort im Browser, ohne Installation und ohne Konto.
Es ist dasselbe Programm wie auf dem Desktop: gleiche Bedienung, gleiche Ergebnisse, alles rechnet auf dem eigenen Rechner. Dateien
werden heruntergeladen und wieder hochgeladen; nichts geht verloren, auch nicht beim Schließen des Tabs.

## Voraussetzungen
Keine fachlichen. Wird vorgezogen (Festlegung 1) und läuft vor den übrigen Phase-6-APs.

## Vorher lesen
ADR-0014 (ganz), ADR-0002 (Renderer), ADR-0004 (vcpkg), ADR-0005 (CI), `docs/03-architektur.md` §2 (Schichten) und §5 (Threads),
`CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `.github/workflows/ci.yml`, `src/render/CMakeLists.txt` (Shader),
`src/services/` (Autosave, Wiederherstellung, Einstellungen), `src/ui/src/file_controller.cpp`, `export_controller.cpp`, `import_controller.cpp`.

## Ausgangslage im Code
- Neuberechnung und Bereichserkennung laufen in eigenen Threads (`core/recompute.h`, `ui/sketch_region_worker.h`).
- Dateizugriffe: `ui/file_controller`, `ui/export_controller`, `ui/import_controller`, `services/recovery_store`, `services/autosave`.
- Renderer: `render/scene_renderer.cpp` auf QRhi, Shader über `qt_add_shaders` in `src/render/CMakeLists.txt`.
- Qt kommt in der CI aus vcpkg (Feature `qt`) oder vom System.

## Festlegungen
1. **Reihenfolge (2026-11-10):** 6.7a–d direkt nach AP-2.2a, danach weiter mit AP-2.2b. Ab 6.7d muss jeder PR auch im Web-Job grün sein.
2. **Technik:** wie ADR-0014 (Qt for WebAssembly *multithread*, vcpkg-Triplet `wasm32-emscripten` für die übrigen Abhängigkeiten,
   Emscripten-Version passend zur Qt-Version, WebGL 2, coi-serviceworker, GitHub Pages).
3. **Ein Preset** `web-release` in `CMakePresets.json` und ein Skript `scripts/web` (bauen, lokal mit den nötigen Headern ausliefern:
   `scripts/web serve` öffnet `http://localhost:8359`). Der lokale Server ist ein kleines Python-Skript mit COOP/COEP-Headern.
4. **Speicher:** `-sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB`, Thread-Pool fest (`-sPTHREAD_POOL_SIZE=4`, Neuberechnung braucht ≤ 4).
5. **Im Browser ausgeblendet** (nicht halb angeboten): „Zuletzt geöffnet“, „Im Finder/Ordner zeigen“, Datei-Verknüpfung, Updates,
   Absturzberichte, „An Slicer senden“ als Programmstart (stattdessen Download der Druckdatei).
6. **Hinweis im Programm:** Im Browser zeigt der Startbildschirm einmal eine Karte „Du nutzt die Browser-Version: Speichern lädt die
   Datei herunter, Öffnen holt sie von deinem Rechner. Deine Arbeit wird zusätzlich im Browser gesichert.“ (DE/EN, Glossarbegriffe).
7. **Tests im Browser:** Playwright (nur CI, Apache-2.0) mit Chromium headless. Kein Playwright lokal auf dem Mac nötig.
8. **Testrechner B (Docker):** darf für die Browser-Version genutzt werden: ein eigener Container `fission3d-web` liefert den letzten
   Web-Build aus `main` im lokalen Netz aus (Port 8359, mit COOP/COEP), und Tests (Playwright, Fenster-Tests unter Xvfb) dürfen dort in
   eigenen `fission3d-*`-Containern laufen (`nice -n 19`, höchstens 2 Jobs). Übersetzt wird in der CI (der Rechner hat wenig Speicher);
   der Build kommt als CI-Artefakt. Andere Container auf dem Rechner werden nie angefasst. Zugang und Name stehen nicht im Repo.
10. **Qt-Version im Browser (2026-11-11):** Qt **6.12.0** `wasm_multithread` mit Emscripten **5.0.5** (von Qt 6.12 vorgegeben).
    Qt 6.11 verlangt Emscripten 4.0.7, dessen LLVM mit WebAssembly-Ausnahmen ungültigen Code erzeugt (6.7a). Der Desktop bleibt
    vorerst bei 6.11; QML/C++ nutzt nur API, die beide Versionen haben. 6.7b1 prüft zuerst den Kern unter 5.0.5 im Web-Job.
9. **Nicht Teil der Browser-Version 1:** Datei-Import über Ziehen aus dem Finder (folgt, wenn Qt es sauber kann), Mehrfenster.

## Haltepunkte
Alle entschieden (Festlegungen 1–8). Neue Fragen: anhalten und berichten.

## Teil 6.7a – Kern in WebAssembly
1. Emscripten-Werkzeugkette in der CI (`emsdk`, Version fest), vcpkg-Triplet `wasm32-emscripten` (ggf. Overlay-Triplet in
   `cmake/triplets/` mit `-pthread`), Preset `web-core` ohne Qt: baut `core`, `geometry` (OCCT, Manifold, PlaneGCS), `features`, `io`,
   `analysis` und deren Unit-Tests.
   **lib3mf** ist im vcpkg-Port nicht für Emscripten freigegeben (`supports` nennt nur Windows/Linux/macOS): Overlay-Port unter
   `cmake/ports/lib3mf/` mit erweitertem `supports` und nötigen Patches. 3MF-Export ist für den Druck zentral; scheitert der Bau,
   anhalten und berichten, nicht weglassen.
2. Unit-Tests laufen unter Node (`node --experimental-wasm-threads` bzw. aktuelle Node-Version) über CTest (`CMAKE_CROSSCOMPILING_EMULATOR`).
3. CI-Job „Web“ (noch **nicht** Pflicht), mit Zwischenspeicher für vcpkg-Binärpakete wie die übrigen Jobs (ADR-0005).
4. Ergebnis: Liste der Tests, die unter WebAssembly scheitern, mit Ursache. Tests werden nicht abgeschaltet; was im Browser
   grundsätzlich nicht geht (z. B. Systemschriften), bekommt einen klar begründeten `#ifdef __EMSCRIPTEN__`-Zweig mit eigenem Test.
5. Bericht: Größe der Wasm-Dateien, Bauzeit, Laufzeit von Ablauf-D-Golden-Tests im Vergleich zum Desktop.

## Teil 6.7b – Programm im Browser
1. Qt für WebAssembly (aqtinstall, `wasm_multithread`, plus passende Host-Qt-Version) in der CI; Preset `web-release` für die ganze App.
2. Shader: GLSL-ES-300-Varianten; Renderer prüft, dass alle Pässe auf WebGL 2 laufen (Fallbacks dokumentieren).
   Stand 2026-11-11: `qt_add_shaders` erzeugt `GLSL "100es,120,150,300es"` (alle 18 Shader); der Lauf auf WebGL 2 folgt mit der App.
3. Plattformzweige nur in `src/services/` (z. B. `services/platform.h`: `isBrowser()`), Festlegung 5 umsetzen.
4. `scripts/web` und lokaler Server (Festlegung 3). Startseite-HTML (`packaging/web/index.html`): Ladebalken, Hinweis bei fehlender
   Cross-Origin-Isolation oder fehlendem WebGL 2 (DE/EN, je nach Browsersprache).
5. Playwright-Test im Web-Job: Seite lädt, App meldet „bereit“ (Konsolenzeile wie beim Smoke-Test), ein Würfel wird über
   `--simulate`-Schritte (als URL-Parameter durchgereicht) platziert, ein Bildschirmfoto wird als CI-Artefakt abgelegt.

**6.7b3 – gebaut:**
- `src/services/include/fission/services/platform.h`: `services::isBrowser()` – true nur unter `__EMSCRIPTEN__`, der einzige
  erlaubte Plattformzweig außerhalb von `render/`.
- Unit-Test `tests/unit/services/test_platform.cpp` (Catch2; `static_assert` und `CHECK_FALSE` für den Desktop-Build).
- QML-Singleton `Platform` (`fission::ui::PlatformInfo`, `Q_PROPERTY(bool browser READ browser CONSTANT)` in `src/ui/`),
  registriert in `apps/fission359/src/main.cpp`; `src/ui` verlinkt `fission_services` bereits.
- Im Browser ausgeblendet (nicht halb angeboten): „Zuletzt geöffnet“ auf der Startseite (`StartPage.qml`) und die Einträge
  „Open recent“ im Datei-Menü (`Main.qml`), jeweils über `Platform.browser`.
- Hinweiskarte nur im Browser auf der Startseite (`StartPage.qml`, `visible: Platform.browser`), Texte DE/EN in
  `apps/fission359/i18n/fission359_en.ts` und `fission359_de.ts`.
- `scripts/web serve [Ordner]` liefert `build/web-release/apps/fission359` über `scripts/lib/web_server.py` auf
  http://localhost:8359 aus (127.0.0.1, COOP/COEP/CORP-Header, `application/wasm`, `Cache-Control: no-cache`);
  `scripts/web build` ruft `cmake --preset web-release` auf und meldet klar, solange das Preset noch fehlt.
- `packaging/web/index.html`: Startseite mit Ladebalken, DE/EN je nach Browsersprache, Prüfung von `crossOriginIsolated`
  und WebGL 2 vor dem Laden, lädt dann `fission359.js` (Qt-Standard: `<div id="screen">` + Loader `qtLoad`); keine externen
  Ressourcen.
- Offen: Preset `web-release` (nächstes Paket), Playwright-Test im Web-Job, weitere Ausblendungen, sobald die
  Funktionen im Browser umgesetzt sind (Dateizugriff, Autosave im Browser-Speicher – siehe Teil 6.7c).

**6.7b4 – gebaut (2026-11-30):**
- Preset `web-release` (`FISSION_WEB_APP=ON`, ohne Tests): Bibliotheken aus vcpkg mit dem Triplet `fission-wasm32-emscripten`,
  Qt aus einer Qt-für-WebAssembly-Installation (`QT_WASM_DIR`, 6.12.0 `wasm_multithread`) plus Host-Qt 6.12 (`QT_HOST_PATH`);
  vcpkg lädt Qts `qt.toolchain.cmake` nach, das Emscripten lädt.
- App: `QT_WASM_PTHREAD_POOL_SIZE 4`, `QT_WASM_MAXIMUM_MEMORY 4GB`, Speicherwachstum an; `packaging/web/index.html` liegt neben
  `fission359.js`/`.wasm`/`qtloader.js` und lädt über den Qt-6-Loader. URL-Parameter werden Programmargumente
  (`?simulate=…&smoke-test=…`), das Ende eines Laufs steht in `window.fissionExit`.
- CI-Job „Web (program in the browser)“: aqtinstall, Bau, Artefakt `fission359-web` (die fertige Seite), Playwright (`tests/web`).
- Lokal (Mac): baut in ~25 min auf vorhandenem vcpkg-Zwischenspeicher; `fission359.wasm` ≈ 79 MB unkomprimiert.

## Teil 6.7c – Dateien und „Nichts geht verloren“ im Browser
1. Öffnen (`.fission`, STL, 3MF, STEP, SVG, Bilder) über `QFileDialog::getOpenFileContent`; Speichern und Export über `saveFileContent`
   (Download). Alles hinter einer Schnittstelle in `src/services/` (z. B. `FileAccess`), Desktop-Umsetzung unverändert.
2. Autosave und Wiederherstellung im Browser-Speicher (IDBFS unter `/persist`, `FS.syncfs` nach jedem Autosave); nach Neuladen des
   Tabs bietet das Programm die Wiederherstellung wie auf dem Desktop an.
3. Einstellungen im Browser-Speicher (QSettings auf dem persistenten Pfad).
4. Hinweiskarte (Festlegung 6), Texte DE/EN.
5. Playwright-Tests: speichern → Download enthält gültige `.fission`; Tab neu laden → Wiederherstellung angeboten; Datei hochladen → Körper da.

**6.7c – gebaut (2026-11-30):**
- `services::BrowserFiles` (QML-Singleton `BrowserFiles`): Datei-Auswahl des Browsers (Datei landet unter `/upload/`), Download aus
  `/download/`, IDBFS unter `/persist` für Einstellungen, zuletzt geöffnete Dateien und Wiederherstellung. Alle `__EMSCRIPTEN__`-Zweige
  nur in `src/services/src/browser_files.cpp`; auf dem Desktop tut die Klasse nichts (Unit-Test `[browser]`).
- Statt `QFileDialog::getOpenFileContent` (Widgets) ein verstecktes `<input type=file>` per `EM_JS`; das Programm fragt das Ergebnis
  alle 200 ms ab (kein Aufruf aus JavaScript in C++ nötig).
- `Main.qml`: Öffnen, Importieren, Speichern, Speichern unter und Export gehen im Browser über `BrowserFiles`; nach dem Speichern bzw.
  Export wird die Datei heruntergeladen.
- Der Speicher wird nach dem Laden der Seite eingelesen; die Wiederherstellung wartet darauf. Danach alle 5 s und beim Beenden
  zurückgeschrieben (`FS.syncfs`).
- Simulationsschritt `wait:<ms>` für Browser-Tests. Playwright: `tests/web/files.spec.mjs` (Download → wieder öffnen → zwei Würfel;
  Autosave liegt in IndexedDB; Neuladen mitten im Lauf bietet die Rettung an, Wiederherstellen holt sie zurück).
- Im Browser hat jede Seite dieselbe Prozessnummer: Die Sitzungsmarke heißt dort `web` und gilt nie als laufend. Die Erststart-Karte
  wartet, solange die Rettungskarte gezeigt wird.
- Offen: Hinweiskarte (Punkt 4), Einstellungen werden vor dem Einlesen des Speichers gelesen (beim ersten Start nach Neuladen gelten
  noch die Standardwerte), Import weiterer Formate (STL, 3MF, SVG, Bilder) folgt mit dem jeweiligen Desktop-Import.

## Teil 6.7d – Paket zum Selbst-Hosten
**Festlegung (2026-11-30, ersetzt die frühere Planung mit GitHub Pages):** Das Projekt veröffentlicht die Browser-Version nicht
selbst. Es liefert ein Paket, das jeder auf dem eigenen Server betreibt; das Hosten übernimmt der Maintainer.
0. `packaging/web/`: `Dockerfile` (nginx), `nginx.conf` (COOP/COEP/CORP, `application/wasm`, `gzip_static` und gzip),
   `HOSTING.md` (Docker, vorhandener nginx, Caddy, SSH-Tunnel zum Testen, Prüfung mit `curl`).
1. `scripts/web package` baut `build/fission359-web-selfhost.tar.gz` (Seite mit vorkomprimierten `.gz`-Dateien, Dockerfile,
   nginx.conf, HOSTING.md, LICENSE). Die CI lädt es als Artefakt `fission359-web-selfhost` hoch, baut den Container und prüft die
   Header sowie den Programmstart (Playwright) darin.
2. Vorschau im eigenen Netz (Festlegung 8): `scripts/web deploy-preview <ssh-host> [paket]` holt ohne Paket das neueste
   Artefakt von `main` und startet/ersetzt nur den Container `fission3d-web` (Port 8359). Der Host kommt als Argument, nie aus dem Repo.
   Ohne HTTPS startet das Programm nur über `localhost` (SSH-Tunnel), weil `SharedArrayBuffer` einen sicheren Kontext braucht.
3. Offen: Web-Job als Pflicht-Check für PRs (Einstellung des Repos), Version und Commit im „Über“-Fenster.

## Tests
- 6.7a: alle Unit-Tests des Kerns unter Node grün (Ausnahmen begründet), Ablauf-D-Golden-Werte identisch zum Desktop (1e-9).
- 6.7b: Playwright-Smoke-Test (laden, bereit, Würfel, Bildschirmfoto).
- 6.7c: Download-, Hochlade- und Wiederherstellungstests (Playwright).
- 6.7d: der Container aus dem Paket liefert die Seite mit Isolation, `application/wasm` und gzip; Playwright startet das Programm darin.

## Abnahme
- So probierst du es aus: Adresse öffnen → Startbildschirm → Würfel ablegen, Loch hineinziehen → Speichern (Download) → Tab schließen
  und wieder öffnen → Wiederherstellung angeboten → Datei wieder öffnen.

## Stolperfallen
- Qt-Wasm-Binärpakete brauchen genau ihre Emscripten-Version; falsche Version = kryptische Linkfehler.
- Ohne COOP/COEP gibt es kein `SharedArrayBuffer` → Threads starten nicht. Lokal immer über `scripts/web serve`, nie `file://`.
- Blockierendes Warten im Hauptthread (`QThread::wait`, `QEventLoop::exec` ohne Asyncify) friert den Browser ein; Wartestellen in
  Tests und beim Beenden prüfen.
- OCCT braucht viel Speicher beim Linken; in der CI `-O2` statt `-O3` falls nötig, und `-flto` nur, wenn gemessen.
- `std::filesystem` funktioniert nur im Emscripten-Dateisystem; echte Pfade des Nutzers gibt es nicht.

## Nicht tun
- Keine zweite Oberfläche, keine Server-Berechnung, kein Konto, keine Analyse-/Tracking-Skripte auf der Seite.
- Keine Funktion im Browser halb anbieten (Festlegung 5). Desktop-Verhalten nicht verschlechtern.

## Nachtrag: Ausnahme-Format
Compiler- und Linker-Flags für WebAssembly (Triplet und Projekt-CMake gleich): `-pthread -fexceptions -sSUPPORT_LONGJMP=emscripten` (Ausnahmen über JavaScript, keine nativen Wasm-Ausnahmen). Begründung: ADR-0014, Nachtrag.
