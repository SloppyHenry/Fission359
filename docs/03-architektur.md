# Architektur

> Status: **gilt**. Die Phase-0-Spikes sind abgeschlossen; Entscheidungen stehen in den ADRs (docs/adr/).

## 1. Leitentscheidungen

| Entscheidung | Wahl | Begründung |
|---|---|---|
| App-Typ | **Native Desktop-App**, zusätzlich dieselbe App als **Browser-Version** über Qt for WebAssembly (ADR-0014), keine eigene Web-UI | Desktop: volle GPU-Leistung, offline, native Menüs und Trackpad-Gesten. Browser: ohne Installation ausprobieren, rechnet trotzdem lokal |
| Sprache | **C++20** | Alle relevanten Geometrie-Bibliotheken (OCCT, Manifold, PlaneGCS) sind C++. Keine Binding-Schicht, maximale Performance. |
| UI-Framework | **Qt 6 (LTS, ≥ 6.8) mit Qt Quick/QML** | Plattformübergreifend (macOS, Linux, später Windows); modernes, animiertes UI möglich; reife Barrierefreiheit und i18n; LGPL |
| Geometrie-Kern (präzise) | **OpenCASCADE Technology (OCCT) ≥ 7.9** | Einziger reifer, freier B-Rep-Kern: Booleans, Abrunden, Aushöhlen, Offset, STEP. Grundlage von FreeCAD, KiCad 3D, CadQuery |
| Geometrie (Netz/Freiform) | **Manifold ≥ 3.x** | Extrem robuste, schnelle Netz-Booleans; Level-Set/SDF-Unterstützung; auch in OpenSCAD genutzt |
| Skizzen-Solver | **PlaneGCS** (aus FreeCAD) | Bewährter 2D-Constraint-Solver, LGPL; liefert Freiheitsgrade und Konfliktdiagnose |
| Rendering | **Eigener Renderer auf Qt RHI** (Metal auf macOS, Vulkan/OpenGL auf Linux, ADR-0002) | Volle Kontrolle über Optik, die für Einsteigerfreundlichkeit zentral ist; zukunftssicher auf macOS (Metal). Fallback: OCCT AIS/V3d |
| Build | **CMake + Ninja + vcpkg (Manifest-Modus)**, CMakePresets | Reproduzierbare Abhängigkeiten auf beiden Plattformen |
| Plattformen | macOS 14+ (Apple Silicon), Linux x86_64 (Ubuntu 22.04+, Fedora 40+, Wayland und X11) | Intel-Macs werden von Apple nicht mehr unterstützt; Linux-arm64 optional später |
| Projektlizenz | **Open Source, GPL-3.0-or-later** | Schützt davor, dass jemand das Projekt geschlossen weiterverkauft; kompatibel mit allen geplanten Abhängigkeiten (LGPL, Apache-2.0, MIT, BSD) |

### Verworfene Alternativen
- **Electron/Tauri + Three.js:** Widerspricht dem Wunsch „keine Browser-App“. WebKitGTK unter Linux hat schwache WebGL-Performance. Der B-Rep-Kern läge trotzdem nativ daneben, was doppelte Komplexität bedeutet.
- **Rust (wgpu + egui/Slint):** Modern und sicher, aber OCCT-Bindings sind unreif. Man müsste große Teile per FFI anbinden. Kann für einzelne Module später neu bewertet werden.
- **Swift/SwiftUI:** Kein Linux.
- **Parasolid/ACIS (kommerzielle Kerne, wie Fusion/Shapr3D):** Lizenzkosten im fünf- bis sechsstelligen Bereich pro Jahr und mit einem Open-Source-Projekt unter GPL nicht vereinbar. Die Kernel-Abstraktion (GAL, siehe unten) hält trotzdem einen Wechsel auf einen anderen freien Kernel offen.

---

## 2. Schichtenmodell

```
┌──────────────────────────── App / UI  (Qt Quick, QML) ─────────────────────────┐
│ Fenster, Werkzeugleisten, Rezept, Eigenschaften, Hinweise, Missionen, Dialoge   │
├──────────────────────────── Interaction  (C++) ────────────────────────────────┤
│ Werkzeug-Zustandsautomaten · Griffe/Gizmos · Fangen · Auswahl · Eingabe-Mapping │
├──────────── Viewport / Renderer (Qt RHI) ────────────┬──── App-Services ────────┤
│ Szene, Shader, Picking (ID-Buffer), Overlays, Kamera │ Autosave, Settings, i18n, │
│                                                      │ Logging, Updates, Slicer  │
├──────────────────────────── Core  (C++20, OHNE Qt) ────────────────────────────┤
│ Dokument · Feature-Graph · Recompute-Engine · Parameter & Ausdrücke · Einheiten │
│ Commands & Undo · Persistente Referenzen · Serialisierung · Meldungskatalog     │
├──────────────────────── Geometry Abstraction Layer (GAL) ──────────────────────┤
│  occt/ (B-Rep)  │  mesh/ (Manifold, SDF)  │  sketch/ (PlaneGCS)  │  io/ (Formate) │
└────────────────────────────────────────────────────────────────────────────────┘
```

**Regeln:**
1. **Core kennt kein Qt** und keine konkreten Kernel-Typen in öffentlichen Headern. Er spricht nur mit der GAL. Dadurch ist er testbar ohne UI und offen für einen Kernel-Wechsel.
2. **Die GAL kapselt OCCT, Manifold und PlaneGCS.** Typen wie `TopoDS_Shape` erscheinen nicht außerhalb von `geometry/occt/`.
3. **Die UI ändert das Dokument nur über Commands.** Kein direkter Schreibzugriff, sonst funktioniert Undo nicht.
4. **Lange Berechnungen laufen nie im UI-Thread.**
5. **Abhängigkeiten zeigen nur nach unten.** Die Einhaltung wird per CMake-Target-Struktur erzwungen.

---

## 3. Core: Datenmodell

### 3.1 Dokument
```
Document
 ├─ meta           (Format-Version, App-Version, Titel, Erstellt/Geändert)
 ├─ settings       (Einheit, Druckerprofil, Toleranzen, Anzeige)
 ├─ parameters[]   (benannte Maße: Name, Ausdruck, Einheit, Kommentar)
 ├─ features[]     (gerichteter azyklischer Graph, Reihenfolge = Rezept)
 ├─ bodies[]       (Ergebnisse: id, Name, Farbe, Sichtbarkeit, Typ präzise|frei)
 └─ assets[]       (eingebettete Fonts, SVGs, Bilder, importierte Netze)
```

### 3.2 Feature
```
Feature
 ├─ id             (UUID, stabil)
 ├─ type           ("box", "extrude", "fillet", "smooth_union", …)
 ├─ typeVersion    (für Migrationen des einzelnen Feature-Typs)
 ├─ label          (optional, vom Nutzer)
 ├─ params         { name → Value }   Value = { expression: "Breite/2", resolved: 25.0, unit: mm }
 ├─ refs           { name → PersistentRef[] }   Bezüge auf Geometrie anderer Features
 ├─ suppressed     (ausgeblendet)
 ├─ status         ok | warning(Meldung) | error(Meldung)
 └─ outputs        (Körper-IDs, die erzeugt oder geändert werden)
```

- **Feature-Typen sind Plugins** mit einer festen Schnittstelle: `validate()`, `execute(inputs, params, ctx) → Result`, `describe() → Rezept-Satz`, `handles() → Griff-Definitionen`. So lassen sich neue Werkzeuge sauber ergänzen (siehe AP-1.1).
- **Werte sind immer Ausdrücke.** `40` ist der einfachste Ausdruck. Der Ausdrucksparser kennt Einheiten, Grundrechenarten, `min`, `max`, `round`, `sin`, `cos`, `sqrt` und `abs`, akzeptiert Komma und Punkt als Dezimaltrenner und meldet Zyklen.

### 3.3 Recompute-Engine
- Topologische Sortierung des Feature-Graphen; geänderte Features und alle nachfolgenden werden als *dirty* markiert.
- **Ergebnis-Cache je Feature:** Schlüssel = Hash aus (Feature-Parametern + Hashes der Eingangs-Ergebnisse). Ein Undo kostet dadurch oft keine Neuberechnung.
- **Asynchron** in einem Worker-Thread, mit Abbruch-Token. Eine neue Änderung bricht die laufende Berechnung ab.
- **Interaktive Vorschau** während des Ziehens: Nur das aktive Feature wird auf Basis des gecachten Vorgängers berechnet. Bei teuren Operationen erscheint zuerst eine Netz-Näherung.
- **Fehler sind lokal:** Ein gescheitertes Feature bekommt `status=error`. Nachfolgende Features rechnen mit dem letzten gültigen Ergebnis weiter, wenn möglich.

### 3.4 Persistente Referenzen (Topological Naming)
Das klassische Problem parametrischer CAD-Programme: Ein Feature verweist auf „Fläche 7“. Nach einer Änderung weiter oben heißt die Fläche plötzlich „Fläche 9“, und das Abrunden landet an der falschen Kante. Unsere Strategie:

1. **Generierte Namen:** Jedes Feature benennt die Flächen und Kanten, die es erzeugt, semantisch, z. B. `F12/extrude/side[sketchEdge:E3]`, `F12/extrude/cap:top`.
2. **Namensweitergabe durch Operationen:** über OCCTs Historie (`BRepBuilderAPI_MakeShape::Generated/Modified/IsDeleted`, `BRepTools_History`), auch durch Booleans hindurch.
3. **Geometrische Signatur als Rückfallebene:** Jede Referenz speichert zusätzlich Typ, Schwerpunkt, Normale, Fläche/Länge und Nachbarschaft. Wenn der Name nicht eindeutig auflösbar ist, wird nach Ähnlichkeit gesucht, mit Schwellwert.
4. **Ehrlich bleiben:** Ist die Zuordnung unsicher, bekommt das Feature den Status „braucht Hilfe“. Die UI zeigt die alte Position als Geist und bittet um eine neue Auswahl. Es wird **niemals still falsch zugeordnet**.
5. **Testsuite** mit typischen Änderungsszenarien (Maß ändern, Feature davor einfügen, Skizze ändern), siehe AP-0.6 und AP-2.10.

**Ergebnis des Spikes AP-0.6** ([ADR-0003](adr/0003-persistente-referenzen.md), [Bericht](spikes/persistente-referenzen.md)):
Das Konzept trägt (0 stille Fehler in 1 494 Verweisen). Festgelegt wurden zusätzlich: Kanten heißen nach den zwei
Flächen, die sie verbinden; Verweise tragen auch das Aussehen ihrer Nachbarn; der Körper führt ein Gedächtnis für
verbrauchte Elemente mit (die Kernel-Historie reicht für Kanten nicht); es gibt nur den strengen Modus. Jedes
Feature muss einen Namens-Vertrag erfüllen (alle erzeugten Flächen benennen, Historie liefern).

### 3.5 Commands und Undo
- Jede Änderung ist ein `Command` mit `apply()` und `revert()` auf **Dokumentebene** (Parameter, Feature hinzufügen/entfernen …), nicht auf Geometrie-Ebene. Die Geometrie wird neu berechnet oder kommt aus dem Cache.
- **Transaktionen** fassen zusammen: Ein Zieh-Vorgang mit 200 Zwischenwerten ergibt einen Undo-Schritt.
- Undo-Stack unbegrenzt (nur durch Speicher begrenzt). Er wird nicht in der Datei gespeichert; der Versionsverlauf übernimmt das (AP-5.7).
- **Umsetzung (AP-1.2):** `core::History` besitzt das `Document` und gibt es nur als `const&` heraus; geändert wird es allein über
  `History::execute(Command)`. Dadurch erzwingt der Compiler Regel 3 aus §2. Befehle speichern, was sie zum Zurücknehmen brauchen
  (alter Wert; bei entfernten Schritten Schritt, Stelle und Körper samt Ids), nicht das ganze Dokument. Ein Befehl, der nichts ändert,
  und ein abgelehnter Befehl hinterlassen keinen Schritt. Befehle beschreiben sich als Schlüssel plus Werte; die Texte entstehen in
  der Oberfläche.

---

## 4. Geometry Abstraction Layer (GAL)

```cpp
// Skizze der Schnittstelle (vereinfacht)
namespace fission::geo {
  class Solid;      // präziser Körper (B-Rep), intern TopoDS_Shape
  class Mesh;       // freier Körper, intern manifold::Manifold
  class Field;      // implizite Form (SDF), wird bei Bedarf zu Mesh

  struct OpResult { std::variant<Solid, Mesh> body; NamingMap names; std::vector<Diagnostic> diagnostics; };

  OpResult extrude(const Profile&, const ExtrudeParams&);
  OpResult fillet(const Solid&, std::span<const EdgeRef>, double radius);
  OpResult boolean(BoolOp, const Body& a, const Body& b);   // mischt Solid/Mesh automatisch
  Mesh     tessellate(const Solid&, TessParams);             // inkl. Face-/Edge-IDs je Dreieck
  Mesh     smoothUnion(std::span<const Body>, double k);     // SDF-basiert
  ...
}
```

- **Diagnostics** sind strukturierte Fehler (Code, betroffene Elemente, Zahlen wie „max. möglicher Radius“). Der Meldungskatalog macht daraus verständliche Texte. Rohe OCCT-Fehlermeldungen erreichen den Nutzer nie.
- **Gemischte Booleans:** Präzise und freie Körper werden automatisch über Tessellierung in Manifold kombiniert. Das Ergebnis ist frei.
- **SDF für Deko:** Signierte Distanzfelder aus Netzen (BVH + Winding Number oder OpenVDB, entschieden im Spike in AP-4.2) → glatte Operationen → Netz via Manifold `LevelSet`/Dual Contouring.
- **Validierung:** Jedes präzise Ergebnis durchläuft `BRepCheck_Analyzer`. Ungültige Ergebnisse werden als Fehler behandelt, nicht weitergereicht.

---

## 5. Rendering ([ADR-0002](adr/0002-viewport-technologie.md))

- **Tessellierung je Fläche,** mit Face-ID pro Dreieck; Kanten als Polylinien mit Edge-ID; Ecken als Punkte.
- **Picking über ID-Buffer:** Ein Offscreen-Render-Pass schreibt IDs. Hover wird mit 60 Hz ausgewertet.
  **Umsetzung (AP-1.4, [ADR-0009](adr/0009-auswahl-und-elementnamen.md)):** Der Durchgang zeichnet nur die 15 × 15 Bildpunkte um den
  Zeiger in ein winziges Bild (die Projektion wird darauf zugeschnitten) und liest es zurück; eine 32-Bit-Nummer je Element:
  2 Bit Art, 10 Bit Körper-Platz, 20 Bit Nummer. Kanten (1 Pixel breite Linien) und Ecken (Quadrate fester Pixelgröße) werden nur
  gezeichnet, wenn der Filter sie zulässt. Für einen Rahmen ist das Bild so groß wie der Rahmen. Auf dem M1 dauert das bei 2 Mio.
  Dreiecken 2 ms; das Ergebnis kommt mit dem nächsten Bild zurück.
- **Optik:** einfache PBR (matter Kunststoff), SSAO, weicher Schatten aufs Druckbett, Silhouetten- und Kantenlinien, 4× MSAA, Auswahl als Kontur und Aufhellung.
- **Overlays** für Griffe, Gizmos, Maße und Wertblasen: Griffe werden in 3D gerendert (Tiefe korrekt), Texte und Eingabefelder als QML-Overlay.
- **Budget:** 60 fps bei 2 Mio. Dreiecken auf einem M1 bzw. integrierter Intel/AMD-GPU (Linux).
- **Entscheidung (ADR-0002):** eigener Renderer auf **Qt RHI** (`QQuickRhiItem`), Metal auf macOS, Vulkan bzw. OpenGL auf Linux. Ausgangsbasis ist `spikes/viewport/a_rhi/` (`MeshPass` ist fensterunabhängig und headless testbar). Noch zu bauen: Kanten-/Eckenauswahl, SSAO, Silhouetten, Griffe in 3D.
- **Verworfen:** OCCT AIS/V3d eingebettet (nur OpenGL, weniger Kontrolle über die Optik). Wird neu bewertet, wenn die Revisionskriterien im ADR eintreten.

---

## 6. Präzision und Toleranzen

- **Interne Einheit:** Millimeter, `double`. OCCT-Toleranz `Precision::Confusion()` = 1e-7 mm.
- **Anzeige:** standardmäßig 2 Nachkommastellen (einstellbar). Eingaben werden mit voller Genauigkeit übernommen; `12,345` bleibt `12,345`.
- **Einheiten:** mm (Standard), cm, m, in, ft. Gemischte Eingabe in Ausdrücken ist erlaubt.
- **Anzeige-Tessellierung:** adaptiv und blickabhängig. Beim Hineinzoomen wird im Hintergrund feiner tesselliert, damit Rundungen nie facettiert aussehen. Es gibt keinen „Seiten“-Parameter für runde Formen.
- **Export-Tessellierung:** Sehnenfehler standardmäßig 0,01 mm, Winkeltoleranz 5° (0,5° wäre 15- bis 100-mal langsamer ohne bessere Maßhaltigkeit, siehe [R16](06-rueckfragen.md)). Beides ist im Export-Dialog mit Vorschau der Dreiecksanzahl einstellbar.
- **Druck-Toleranzen** (im Druckerprofil): Standard-Spiel 0,2 mm für Steckverbindungen, Lochkorrektur (+0,1 bis 0,2 mm für FDM), Mindestwandstärke = 2 × Düsendurchmesser.

---

## 7. Dateiformat `.fission`

ZIP-Container, menschenlesbar wo möglich:

```
projekt.fission
 ├─ manifest.json        Format-Version, App-Version, Checksummen
 ├─ document.json        Parameter, Features, Referenzen, Körper-Metadaten
 ├─ assets/              eingebettete Dateien: importierte STEP/IGES-Dateien (AP-2.13), später Schriften, SVGs, Bilder
 ├─ versions/            frühere Stände (AP-5.7): <n>/document.json, preview.png, info.json; assets/<sha256> nur für Versionen
 ├─ cache/               optional: BREP- und Netz-Cache für schnelles Öffnen
 └─ preview.png          Vorschaubild der 3D-Ansicht, höchstens 320 px (für Dateimanager und Startbildschirm)
```

- **Quelle der Wahrheit** ist `document.json`. Der Cache darf fehlen oder veraltet sein.
- **Eingebettete Dateien** (`assets/<Name>`) haben je eine Prüfsumme im Manifest; ein Schritt nennt sie im Wort `asset`. Es werden nur Dateien gespeichert, die ein Schritt noch nennt ([ADR-0012](adr/0012-eingebettete-dateien-und-import.md)).
- **Versionsverlauf** (`versions/`, AP-5.7): Speichern über die eigene Datei legt den bisherigen Stand als Version ab, wenn sich der Inhalt geändert hat. Höchstens 50 Versionen oder 20 MB (unkomprimiert gerechnet), älteste zuerst weg. Das Manifest nennt sie nicht, `formatVersion` bleibt: Ältere Programme übergehen den Ordner (und schreiben ihn beim Speichern nicht mit). Jede Version hat eigene Prüfsummen in `info.json`; ist sie beschädigt, fehlt nur sie, das Projekt öffnet normal. Dateien, die auch das aktuelle Dokument nutzt, liegen nur in `assets/`. Wiederherstellen läuft durch dieselbe Migrationskette.
- **Versionierung:** `formatVersion` als Ganzzahl (derzeit 14: Version 2 fügt jedem Maß das Feld `slider` hinzu, AP-2.9; Version 3 den Schritten vom Typ `sketch` das Feld `sketch`, AP-2.1, ADR-0013). Version 6 den Dokument-Einstellungen das optionale Feld `printerId` (Id des Druckerprofils, nie die Werte; AP-3.1). Version 8 den Schritt-Typ `importMesh` (freie Körper, Netz als Datei `*.fmesh` in `assets/`; AP-4.1b1, ADR-0015). Version 12 dem Dokument das Feld `groups` (Gruppen im Rezept) und den Schritt-Typ `dock` (AP-5.3, ADR-0017). Version 13 den Gruppen das Feld `kit` (AP-5.8, ADR-0018). Version 14 dem Schritt `vase` Höhen für Bauch und Hals, eigenen Querschnitt oben, Boden und Rand (AP-5.11). Für jede Erhöhung gibt es eine Migrationsfunktion, getestet mit archivierten Altdateien.
- **Varianten** (Version 10, AP-5.7b): `variants` ist eine Liste aus `name` und `measures` (je Maß `name` und `expression`, in der Reihenfolge von `parameters`), `activeVariant` der Name der aktiven oder `null`. Die aktive hat leere `measures`: Ihre Formeln stehen in `parameters`. Ältere Dateien bekommen eine leere Liste.
- **Filamente** (Version 11, AP-5.5): Jeder Eintrag von `settings.palette` hat zusätzlich `name` (leer: nicht benannt) und `material` (`plaMatte`, `silk`, `petg`, `clear`, `marble`, `wood`). Körper und Flächen speichern weiter nur ihre Farbe; ihr Filament ist der Eintrag mit genau dieser Farbe, deshalb gibt es jede Farbe in der Palette nur einmal. Ältere Dateien bekommen `""` und `plaMatte` und sehen aus wie vorher.
- **Bausteine** (`.fissionpart`, ADR-0017) sind derselbe Container mit `part.json`. Sie kommen auch von Fremden, deshalb gelten Grenzen, die vor dem Auspacken geprüft werden: Datei 64 MB, Inhalt 256 MB, 500 Schritte, 200 Maße (32 freigegebene), 16 Andockpunkte, Texte 2000 Zeichen.
- **Atomisches Speichern:** in eine temporäre Datei schreiben, dann umbenennen. Autosave alle 60 s und nach jedem 20. Command in ein Wiederherstellungsverzeichnis.
- Import und Export: **3MF** (lib3mf, inkl. Farben/Objekte), **STL** (ASCII/Binär), **STEP** (OCCT XCAF, inkl. Farben), **OBJ**, **GLB** und **USDZ** (nur Export, ADR-0019), **SVG** und **DXF** (für Skizzen), Bilder (PNG/JPG) für Reliefs.

---

## 8. Abhängigkeiten und Lizenzen

| Bibliothek | Zweck | Lizenz |
|---|---|---|
| Qt 6 | UI, Rendering-Abstraktion (RHI), Plattform | LGPL-3.0 (dynamisch gelinkt) |
| OpenCASCADE (OCCT) | B-Rep-Kern, STEP, Schriften → Konturen | LGPL-2.1 + OCCT-Ausnahme |
| Manifold | Netz-Booleans, Level-Sets | Apache-2.0 |
| PlaneGCS (+ Eigen) | Skizzen-Constraints | LGPL-2.1+ (Eigen: MPL-2.0) |
| lib3mf | 3MF Lesen/Schreiben | BSD-2-Clause |
| nanosvg | SVG-Import | zlib |
| FreeType | Schriften (über OCCT) | FreeType-Lizenz |
| stb_image | Bilder laden | Public Domain / MIT |
| nlohmann/json | JSON | MIT |
| minizip-ng | ZIP-Container | zlib |
| spdlog / fmt | Logging | MIT |
| Catch2 v3 | Tests | BSL-1.0 |
| Embree 4 *(optional)* | Strahlabfragen für Wandstärken-Analyse | Apache-2.0 |
| Sparkle 2 | Auto-Update macOS | MIT |
| Crashpad *(opt-in)* | Absturzberichte | Apache-2.0 |

**Lizenzregel:** Das Projekt ist Open Source unter **GPL-3.0-or-later**. Erlaubt sind alle **GPL-3-kompatiblen** Lizenzen, bevorzugt permissive (MIT, BSD, Apache-2.0, zlib) und LGPL. **Nicht erlaubt** sind GPL-2.0-only (inkompatibel mit GPL-3), proprietäre und „nicht-kommerziell“-Lizenzen. Jede neue Abhängigkeit wird in `THIRD_PARTY_NOTICES.md` und im Über-Dialog aufgeführt. Jede Quelldatei trägt einen SPDX-Header (`// SPDX-License-Identifier: GPL-3.0-or-later`).

**Inhalte (Motive, Schriften, Beispiele):** nur selbst erstellt oder **CC0**, **CC-BY-4.0** bzw. **OFL** (Schriften). Keine „nicht-kommerziell“-Lizenzen. Herkunft, Autor und Lizenz stehen in den Metadaten jeder Datei; ein CI-Skript prüft das.

---

## 9. Projektstruktur

```
fission359/
├─ CMakeLists.txt · CMakePresets.json · vcpkg.json · .clang-format · .clang-tidy
├─ CLAUDE.md                     ← Projektanweisung für den Coding-Agenten
├─ apps/fission359/               main.cpp, QML-Einstieg, App-Icon
├─ src/
│  ├─ core/                      Dokument, Features, Recompute, Ausdrücke, Commands, Serialisierung
│  ├─ geometry/
│  │  ├─ gal/                    öffentliche Schnittstelle
│  │  ├─ occt/                   OCCT-Implementierung
│  │  ├─ mesh/                   Manifold, SDF
│  │  └─ sketch/                 PlaneGCS-Anbindung
│  ├─ features/                  ein Unterordner je Feature-Typ (box/, extrude/, fillet/ …)
│  ├─ io/                        3MF, STL, STEP, OBJ, GLB, USDZ, SVG, DXF, Bilder
│  ├─ analysis/                  Druckcheck, Messen, Masse
│  ├─ render/                    RHI-Renderer, Picking, Overlays
│  ├─ interaction/               Werkzeuge, Griffe, Fangen, Auswahl
│  ├─ ui/                        QML-Komponenten + C++-Backends (Models)
│  └─ services/                  Autosave, Settings, i18n, Updates, Slicer-Erkennung
├─ resources/
│  ├─ i18n/ (de, en) · icons/ · fonts/ · printers/ (Druckerprofile, JSON)
│  ├─ missions/ · bausteine/ · baukaesten/ · motive/ · examples/ · messages/ (Meldungskatalog)
├─ tests/
│  ├─ unit/ · geometry/ (Golden-Tests) · naming/ · io/ · ui/ · perf/
│  └─ fixtures/                  Testmodelle, Altdateien für Migrationen
├─ packaging/
│  ├─ macos/ (Info.plist, entitlements, dmg) · linux/ (AppImage, Flatpak, .desktop, MIME)
└─ docs/
```

---

## 10. Qualitätssicherung

- **Unit-Tests** (Catch2) für Core, Ausdrücke, Commands und Serialisierung.
- **Geometrie-Golden-Tests:** Für jedes Feature Referenzmodelle mit erwarteten Werten (Volumen, Oberfläche, Bounding Box, Flächen- und Kantenzahl, `BRepCheck` gültig). Toleranz 1e-6 relativ.
- **Naming-Tests:** Szenarien „Maß ändern → Bezug muss stabil bleiben“.
- **IO-Roundtrip-Tests:** speichern → laden → identisch; Export → Re-Import → Volumen gleich.
- **Fuzzing** (libFuzzer) für Ausdrucksparser, Datei-Lader, SVG und 3MF.
- **UI-Tests:** Qt Quick Test für Komponenten; skriptbare End-to-End-Szenarien für die drei Abnahmeabläufe aus dem UX-Konzept.
- **Performance-Benchmarks** in der CI mit Schwellwerten (Regression > 15 % lässt die CI fehlschlagen).
- **Sanitizer** (ASan/UBSan) im Debug-CI-Lauf; Warnungen als Fehler.
- **Nutzertests** mit echten Einsteigern an jedem Phasenende (je 5 Personen, Think-Aloud, SUS-Fragebogen).

---

## 11. Plattform-Besonderheiten

**macOS**
- Apple Silicon (arm64), macOS 14+; Metal über Qt RHI
- Native Menüleiste, ⌘-Kürzel, Trackpad-Gesten (`QNativeGestureEvent`), Vollbild, „Bewegung reduzieren“
- Code-Signatur (Developer ID) mit Hardened Runtime, **Notarisierung**, `.dmg`
- Dateizuordnung `.fission`, später QuickLook-Vorschau-Plugin

**Linux**
- x86_64; Vulkan, sonst OpenGL; Wayland und X11
- **AppImage** (sofort startbar) und **Flatpak** (Flathub); optional `.deb`/`.rpm` später
- `.desktop`-Datei, MIME-Typ `application/x-fission359`, Icons in allen Größen, Thumbnailer

---

## 12. Performance-Budgets

| Vorgang | Budget |
|---|---|
| Kaltstart bis bedienbar | < 3 s |
| Viewport | 60 fps bei 2 Mio. Dreiecken |
| Hover/Picking-Feedback | < 16 ms |
| Griff-Vorschau beim Ziehen (einfaches Feature) | < 50 ms |
| Neuberechnung typisches Modell (≤ 50 Features) | < 300 ms |
| Datei öffnen (mit Cache) | < 1 s |
| UI-Thread blockiert | nie > 100 ms |
