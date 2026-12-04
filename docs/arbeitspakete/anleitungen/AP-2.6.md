# AP-2.6 Aushöhlen und Schräge

**Größe:** M · **Phasendatei:** AP-2.6

## Ziel
**Aushöhlen**: Körper innen hohl machen, Wandstärke innen oder außen, offene Flächen wählen (Deckel weg), auf Wunsch je Fläche andere Stärke.
**Schräge** (Draft): Flächen leicht neigen, damit Gießformen sich lösen. Der klassische Problemfall (abgerundeter Quader mit offener Oberseite)
funktioniert.

## Voraussetzungen
AP-2.4 (Flächen-Offset), AP-2.10.

## Vorher lesen
- `docs/spikes/kernel-robustheit.md` (**wichtig:** Aushöhlen eines abgerundeten Quaders liefert in OCCT still ungültige oder falsche Körper;
  Gültigkeit allein beweist nichts; zuverlässig ist „großer Körper minus innerer Körper“), `tests/geometry/test_fillets.cpp` (Fälle C2, C2a, C2b)
- Phase-0-Datei, AP-0.5 „Offen“ (allgemeine Plausibilitätsprüfung einplanen)

## Haltepunkte
1. **Verfahren:** Empfohlen (aus AP-0.5): (1) Für eigene Formen (Grundformen, Extrusionen, Formen mit Rundungen aus `fillet`) Konstruktion
   „Körper minus nach innen versetzter Körper“: den Innenkörper **neu aufbauen** (Rezept mit um die Wandstärke verkleinerten Maßen und Radien:
   Rundung r → r − Wand, mindestens 0), offene Flächen durch Verlängern des Innenkörpers über die Fläche hinaus. (2) Für alle anderen Körper
   `BRepOffsetAPI_MakeThickSolid` **mit Plausibilitätsprüfung**; fällt sie durch → „braucht Hilfe“ mit Meldung „Aushöhlen hat hier nicht
   sicher geklappt“. Bestätigen lassen.

## Schritte
1. **Plausibilitätsprüfung als Baustein** (GAL, wiederverwendbar): `PlausibilityReport check(const Solid& before, const Solid& after, const
   Expectation&)` mit Erwartungen: Volumen in einem Bereich (beim Aushöhlen: zwischen Außenvolumen − Innenvolumen-Schätzung ± 2 %),
   Anzahl Körper (1), Anzahl Schalen (2 bei geschlossen, 1 bei offen), gültig. Tests mit absichtlich falschen Ergebnissen.
2. Feature-Typ `shell`: Eingang Körper, `refs["openFaces"]`, Werte `thickness`, Wort `side` (inside | outside), optional je Fläche Stärke
   (▸ Mehr: `refs` + Werte-Liste). Verfahren nach Haltepunkt 1: Feature-Typen bekommen optional `virtual std::optional<ResolvedParams>
   insetParams(const ResolvedParams&, double wall) const` (Werte des Innenkörpers); fehlt sie → Verfahren (2).
3. Feature-Typ `draft`: `refs["faces"]`, `refs["neutralPlane"]` (Fläche oder Ebene), Wert `angle`; OCCT `BRepOffsetAPI_DraftAngle`; Golden:
   Quader-Seiten 5° → Volumen nach Pyramidenstumpf-Formel.
4. Bedienung: Werkzeug „Aushöhlen“ (Gruppe Ändern), Klick auf Körper, dann offene Flächen anklicken; Griff für die Wandstärke (Pfeil auf der
   Innenseite), Tippen; Regel 10 (Synonyme „hohl“, „aushöhlen“, „wand“, „shell“, „hollow“). Schräge ebenso.
5. Meldungen: Wandstärke größer als halbe dünnste Stelle → „Die Wand ist dicker als der Körper an seiner dünnsten Stelle (%1 mm)“; Verfahren (2)
   nicht plausibel → „braucht Hilfe“ mit Erklärung.

## Tests
- **Akzeptanz:** abgerundeter Quader 40×40×20, Ecken R5, Oberseite offen, Wand 2 → gültig **und** Volumen nach Formel (Außen − Innen mit R3),
  Schalen-/Flächenzahl plausibel. Ebenso mit Wand 6 (> Radius: Innen-Radius 0 → scharfe Innenecken).
- Golden Quader, Zylinder, Extrusion; Fall C2 aus AP-0.5 über den neuen Weg.
- Plausibilitätsprüfung erkennt die bekannten falschen Ergebnisse von `MakeThickSolid` (Tests aus AP-0.5 als Eingabe).

## Abnahme
So probierst du es aus: Quader mit Eckenradius, Aushöhlen, Oberseite anklicken, `2` → offene Schale, im Schnitt (AP-2.11, sonst Röntgen-Darstellung)
gleichmäßige Wand.

## Nicht tun
Kein ungeprüftes `MakeThickSolid`-Ergebnis weiterreichen. Kein Lattice (AP-4.7).

## Stand 2026-11-04
Haltepunkt 1 vom Maintainer bestätigt: Innenkörper neu bauen, sonst die Bibliotheks-Funktion mit Plausibilitätsprüfung; nie ein ungeprüftes Ergebnis.

Gebaut:
- **Plausibilitätsprüfung** (`src/geometry/gal/include/fission/geo/plausibility.h`, kernelunabhängig): `checkPlausibility(before, after, Expectation, mayGrow)` prüft gültig, Zahl der Körper, Zahl der Schalen (neu: `SolidReport::shells`), Volumenbereich und „nicht größer als vorher“. Tests mit absichtlich falschen Ergebnissen.
- **Aushöhlen im Kern** (`GeometryKernel::hollow`, `src/geometry/occt/src/shell.cpp`): Ein Quader (mit runden senkrechten Ecken, Radius r → r − Wand, mindestens 0) und ein Zylinder werden erkannt (Flächenarten und Volumen gegen die Formel) und der Innenkörper wird neu gebaut und abgezogen; offene Flächen verlängern ihn über die Fläche hinaus. „Außen“ legt die Wand um den Körper. Ohne offene Fläche entsteht ein geschlossener Hohlkörper (zwei Schalen). Das Ergebnis wird gegen die Formel geprüft (Außen − Innen, 1e-6). Jeder andere Körper geht über `BRepOffsetAPI_MakeThickSolid` und wird nur geglaubt, wenn Wandvolumen ≈ Fläche × Wand (±25 %), eine Schale, ein Körper, gültig; sonst `invalidInput` mit Betreff „unsure“ und nichts kommt zurück. Die Wand darf dort höchstens ein Viertel der dünnsten Ausdehnung sein.
- Namen: Flächen des Körpers behalten ihre Namen (die offene Oberseite bleibt als Rand der Wand „top“), die Hohlraum-Flächen heißen `F<n>/shell/inner[<Ort>]` (Ort = `bottom`, `left`, `cornerFrontLeft`, `side` …).
- **Schräge im Kern** (`GeometryKernel::draftFaces`, `src/geometry/occt/src/draft.cpp`, `BRepOffsetAPI_DraftAngle`): neutrale Ebene durch einen Punkt, Zugrichtung, Winkel; positiv macht den Körper entlang der Zugrichtung schmaler. Test: Quader-Seiten 5° → Pyramidenstumpf-Volumen. Flächen, die der Kernel unverändert zurückgibt, werden über Art und Lage ihren Namen zugeordnet.
- Schritte `shell` (Wert `thickness`, Wort `side` innen/außen, Verweis `openFaces`, Griff an der ersten offenen Fläche nach innen) und `draft` (Wert `angle`, Verweis `faces`, versteckte Ebene und Zugrichtung) in `src/features/src/shell_draft.cpp`.
- Meldungen: „Die Wand ist dicker als der Körper an seiner dünnsten Stelle (%1 mm)“ mit der größten Wand und dem Knopf „Größtmöglichen Wert verwenden“; „Aushöhlen hat nicht sicher geklappt“ (nichts wird gemacht).
- Oberfläche: Menü „Körper ▸ Aushöhlen / Schräge“, Befehlssuche mit Synonymen, Rezeptsätze. Aushöhlen mit nur einem gewählten Körper lässt die Oberseite offen, mit gewählten Flächen diese; ohne Auswahl der Seiten gewinnt bei „Schräge“ der Körper (alle Seitenflächen), 3° zum Start.
- Tests: `tests/unit/geometry/test_plausibility.cpp`, `test_hollow.cpp`, `test_draft.cpp`, `tests/unit/features/test_shell_draft.cpp`, `tests/unit/ui/test_push_face_ui.cpp`.

Offen (Stand 2026-11-04): siehe „Stand 2026-11-30“.

## Stand 2026-11-30 (AP-2.6b)
Gebaut:
- **Innenkörper für gerade Extrusionen** (`src/geometry/occt/src/shell_prism.cpp`): Ein gerades Prisma wird an seiner Form erkannt (zwei gleiche, gegenüberliegende ebene Flächen, Körper gleich dem Prisma daraus), nicht am Rezept; das gilt auch nach späteren Änderungen. Die Endfläche wird um die Wand nach innen versetzt (`BRepOffsetAPI_MakeOffset`), kürzer neu gezogen und an offenen Enden darüber hinaus verlängert; geprüft gegen das exakte Volumen. Innere Ecken, die ins Material zeigen, werden mit Radius = Wand gerundet, damit die Wand überall gleich stark ist. Nur nach innen und nur mit offenen Endflächen; sonst Bibliotheks-Weg mit Prüfung. Zu dicke Wand: Meldung mit der größten möglichen Wand.
- **Quader mit gerundeten senkrechten Kanten aus `fillet`**: gleich gerundete vier Kanten erkennt der Quader-Weg, ungleiche oder einzelne der Prisma-Weg (Akzeptanztest 40×40×20, R5, Oberseite offen, Wand 2 und 6).
- **Werkzeug „Aushöhlen“** als Modus: Klick auf einen Körper höhlt ihn mit offener Oberseite aus, Klick auf eine Fläche verlegt die Öffnung, Umschalt+Klick nimmt eine dazu oder weg (auch am Rand einer Öffnung); jeder Klick ein Undo-Schritt; Griff und Tippen für die Wand; Esc beendet (`DocumentModel::shellToolClick`, `SelectionController::picksFaces`).
- **Schräge:** Bogen-Griff für den Winkel (ganze Grad, Umschalt frei, bis ±44°, Tippen ersetzt Ziehen; bleibt auch bei Problem sichtbar; aus der Geometrie berechnet, auch für alte Dateien). Neutrale Ebene wählbar: ebene Fläche (Verweis `neutral`) oder Hilfsebene (Verweis `datum`), in der Leiste „In der Ansicht wählen“ / „Zurück zum Boden“. Zugrichtung = deren Normale, von der Ebene in den Körper (bei einer Hilfsebene mitten im Körper deren Normale). Ohne Verweis wie bisher: Boden, nach oben. Die technischen Zahlen der Ebene stehen nicht mehr in der Leiste.
- Tests: `test_hollow.cpp`, `test_shell_draft.cpp`, `test_fission_file.cpp`, `test_push_face_ui.cpp`, `test_handles.cpp`; Fenster-Tests `app_shell_tool`, `app_draft_angle_grip` (laufen in der CI).

## Stand 2026-12-03 (AP-2.6c, Wand je Fläche)
- Schritt `shell`: Verweis `wallFaces` (Flächen des Ausgangskörpers) und Wert `wallThickness` (0 = wie `thickness`). Mit gesetzten Flächen und `wallThickness` > 0 entsteht der Hohlraum als Körper mit nach innen verschobenen Flächen (jede um ihre Wand, offene Flächen nach außen darüber hinaus) und wird abgezogen (`hollowWithWalls` in `shell_draft.cpp`, nur über die GAL). Geglaubt wird das Ergebnis nur, wenn es ein gültiger Körper ist und sein Volumen zu Fläche × Wand passt (±25 %); sonst „nicht sicher“, nichts kommt zurück. Nur „innen“; die größte Wand höchstens ein Viertel der dünnsten Ausdehnung (Meldung mit Zahlen wie bisher).
- Eine zweite Stärke für eine Flächenmenge (nicht je Fläche eigene Zahl); Flächen der Außenseite des hohlen Körpers wählen, Knöpfe „Andere Wand an gewählten Flächen“ / „Überall dieselbe Wand“ im Feld rechts (`DocumentModel::setShellWallFaces`, ein Undo-Schritt). Der Wert erscheint erst, wenn Flächen gesetzt sind.
- Golden: Quader 40×40×20, Oberseite offen, Wand 2, linke Wand 5 → Volumen 40·40·20 − 33·36·18; Wert später ändern folgt.

Offen:
- Je Fläche eine eigene Zahl, Schnittbild zum Prüfen der Wand (AP-2.11), „außen“ mit Flächen-Wänden.
- **Andere Körper** (Rundungen an waagerechten Kanten, Verbundenes, Extrusionen mit Schräge, „außen“, offene Seitenflächen eines Prismas) laufen über den Bibliotheks-Weg mit Prüfung und kommen oft mit „nicht sicher“ zurück; nie falsch.
- **Geschlossener Hohlkörper** nur für Quader und Zylinder; die Oberfläche bietet ihn nicht an.
- **Zugrichtung** unabhängig von der neutralen Ebene ist nicht wählbar.
