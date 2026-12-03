# AP-2.3 Aus Skizzen werden Körper

**Größe:** L, Teile a–e · **Phasendatei:** AP-2.3

## Ziel
Aus Skizzen-Bereichen entstehen Körper: **Ziehen** (Distanz, bis Fläche, symmetrisch, durch alles; Verjüngung; Neu/Vereinen/Ausschneiden/
Überlappung **automatisch vorgeschlagen**), **Drehkörper** (um Achse, Winkel), **Entlang Pfad**, **Übergang** zwischen Profilen. Ein Pfeil
direkt auf der Skizzenfläche zieht ohne Werkzeugwahl. Ändert man die Skizze, folgt der Körper; spätere Schritte behalten ihre Bezüge.

## Voraussetzungen
AP-2.2 (gelöste Skizzen mit Bereichen), AP-2.10 (Bezüge), AP-1.7 (Booleans für Vereinen/Ausschneiden).

## Vorher lesen
- `docs/02-ux-konzept.md` §2.2 (Skizzenfläche: Pfeil, Modus automatisch), §7.1 (Ausschneiden per Hineindrücken), §12 (Ziehen/Pull,
  Drehkörper/Spin, Entlang Pfad/Along Path, Übergang/Blend Between), §15 B Schritt 2
- `docs/adr/0003` Punkt 1 (Namen `F3/extrude/side[S2]`), ADR „Skizzen im Dokument“ (AP-2.1)
- AP-1.7-Anleitung (`combine`), `tests/geometry/test_sweeps.cpp` (AP-0.5, Wendel-Sweep)

## Ausgangslage im Code
Skizzen liefern Bereiche (Flächen in der Ebene) mit Ids aus ihren Kanten (AP-2.1g: `interaction::computeSketchRegions`, `SketchRegionInfo` mit Id, Elementen, Rand, Löchern, Fläche; die Id ist die Grundlage
für den Verweis „dieser Bereich“; Bereiche sind abgeleitet und nicht gespeichert, der Verweis muss in 2.3 entstehen, siehe [erledigt/AP-2.1.md](erledigt/AP-2.1.md) „Teil 2.1g – gebaut“; offen: mehrere Bereiche wählen,
Selbstschnitt von Kurven ungeprüft). Booleans gibt es (`GeometryKernel::boolean`).

## Haltepunkte
1. **Ein Schritt oder zwei bei „Ziehen + Ausschneiden“?** Empfehlung: **ein** Schritt `extrude` mit Wort `mode` (new | merge | subtract |
   intersect) und Ziel-Körper(n) als Eingänge; im Rezept „Ausgeschnitten 5 mm aus Quader 1“. Alternative: `extrude` (neuer Körper) +
   automatisch `combine` (zwei Einträge, unübersichtlicher).
2. **Automatischer Modus:** Empfehlung: Richtung in einen Körper hinein = Ausschneiden; aus einer Körperfläche heraus = Vereinen; auf leerer
   Ebene = Neu. Vorschlag sichtbar am Pfeil (Symbol), ein Klick ändert ihn.

**Festlegungen (Orchestrierung, 2026-11-11):** Haltepunkt 1 → ein Schritt `extrude` mit Wort `mode`, wie empfohlen. Haltepunkt 2 →
automatischer Modus wie empfohlen, Vorschlag am Pfeil, ein Klick ändert ihn.

**Übergang (Orchestrierung, 2026-11-29):** Schritt `loft` mit `sections` (Profile in Reihenfolge, je Skizze + Bereich + Punkt im
Bereich), `mode` (new/merge/subtract) und `ruled` (Vorgabe false = glatt). Keine Führungskurven in diesem Teil. Rechnung mit
`BRepOffsetAPI_ThruSections` (solid), Prüfung mit `BRepCheck_Analyzer`; mindestens zwei Profile, nicht in derselben Ebene
(`loftSamePlane`), Bereich mit Loch → `regionHole`, ungültiges Ergebnis → `loftFailed`. Namen `side[<i>]` (weitere `:2`),
`capStart`/`capEnd`. Der neue Schritt nimmt den gewählten Bereich und je einen Bereich jeder anderen Skizze in anderer Ebene, in der
Reihenfolge des Rezepts; ohne Partner bleibt die Skizze offen (`noLoftPartner`).

3. **Modus wechseln (2026-11-12):** Ein Zug auf einer Skizze, die auf einem Körper liegt, wechselt per Klick im Feld „Ziehen“ des
   rechten Bereichs reihum: neuer Körper → vereint → ausgeschnitten → neu (`DocumentModel::cycleExtrudeMode`, ein Schritt im Verlauf; das
   Vorzeichen des Abstands folgt dem Modus). Auf der Grundebene gibt es nur „neu“. Der Pfeil in der 3D-Ansicht selbst wird nicht
   zum Umschalter (er bleibt der Abstandsgriff); das Überfahren einer Fläche hebt sie wie bisher hervor. „Bis Fläche“/„durch alles“
   stehen im Schritt (Wörter `extent`); „Ganz durch den Körper“ ist ein Schalter im Feld „Ziehen“ (`setExtrudeReach`). „Bis Fläche“ wählt man im Feld „Ziehen“ aus einer Liste der ebenen, zur Skizze parallelen Flächen des Körpers
   (`extrudeReachFaces`, mit Abstand in mm; eine Fläche je Ebene), nicht per Klick in der 3D-Ansicht: deren Flächennummern gehören zum
   Körper nach dem Zug.

## Teil 2.3a – Ziehen (Kern)
**Zerlegt:** 2.3a1 (gebaut) = `GeometryKernel::extrudeRegion(curves, inside, frame, spec)`: der Bereich, der den Punkt `inside` enthält,
wird auf die Ebene `frame` gesetzt und entlang ihrer Normalen gezogen (`distance`, auch negativ, oder `symmetric`). Flächennamen
`capStart`, `capEnd`, `side[c<i>]` nach dem Index der Skizzen-Kurve (Wiederholung `side[c<i>:<k>]`); der Bereich wird über dieselbe
Zerlegung wie `sketchRegions` gefunden. Golden: Rechteck, Kreis, Ring (beide Bereiche), symmetrisch, negativ, gedrehte Ebene, Fehler.
2.3a2 (gebaut) = Verjüngung nach innen (`taperDegrees` > 0, über `LocOpe_DPrism`, Höhe dort entlang der schrägen Seite gemessen),
„durch alles“ (`throughAll` mit Körper `through`: Länge aus dessen Hüllquader + 1 mm), L-Profil-Golden. 2.3a3a (gebaut) = Verjüngung nach
außen mit scharfen Ecken: fernes Profil per `BRepOffsetAPI_MakeOffset` (`GeomAbs_Intersection`), je Draht ein gerader Loft
(`ThruSections`), Löcher abgezogen; Drähte nach Mitte und Größe zugeordnet. 2.3a3b (offen) = „bis Fläche“.

1. GAL: `NamedSolid extrude(const SketchProfile&, const ExtrudeSpec&)` mit `ExtrudeSpec { double distance; ExtrudeExtent extent (distance |
   symmetric | toFace | throughAll); double taperDegrees; std::optional<Solid> toFaceSolid…; }`. OCCT: `BRepPrimAPI_MakePrism`; Verjüngung
   über `BRepOffsetAPI_DraftAngle` oder `LocOpe_DPrism`/`BRepFeat_MakeDPrism` (testen, was gültige Körper liefert; Haltepunkt bei Problemen).
2. Flächennamen: Seiten nach der Skizzen-Kante (`side[L3]`), Deckel `capStart`, `capEnd`. Kein Name doppelt (Namens-Vertrag).
3. Golden: Rechteck 60×40, 30 mm → Volumen 72000, 6 Flächen, Namen; L-Profil; Kreis → Zylinder; Bereich mit Loch (Ring) → Rohr; Verjüngung 5°
   (Volumen nach Pyramidenstumpf-Formel); symmetrisch; durch alles.

## Teil 2.3b – Ziehen (Bedienung und Modi)
**Zerlegt:** 2.3b1 (gebaut) = Schritt `extrude` ohne Bedienung. Er liest die Skizze über das Wort `sketch` (Schritt-Id) und den
Bereich über das Wort `region` (Bereichs-Id aus den Kanten, Festlegung 52); dazu `insideU`/`insideV` (ein Punkt im Bereich, verdeckt).
Fehlt der Bereich, rechnet der Schritt nicht (Fehler am Schritt, nie geraten). Die Neuberechnung reicht die Skizzen der früheren
Schritte durch (`ExecuteInput::sketches`, `FeatureType::readsSketch`) und nimmt Skizze und Ebene in den Schlüssel des
Zwischenspeichers. Seitenflächen heißen nach den Elementen (`side[L3]`). Bereichs-Ids liegen jetzt in `features`
(`fission/features/sketch_regions.h`). Nur Modus „neu“. 2.3b2 (gebaut) = Bedienung: in der Skizze einen Bereich anklicken, dann „Ziehen“ (Knopf neben „Fertig“, Enter
oder Befehlssuche) → Skizze schließt, Schritt `extrude` mit 10 mm, neuer Körper gewählt, Werkzeug „Größe“ zeigt den Pfeil-Griff
(Ziehen oder Tippen). 2.3b3a (gebaut) = Wort `mode` (`new`, `merge`, `subtract`): bei `merge`/`subtract` genau ein
Eingangskörper, der wie bei „Vereinen“ in den neuen Körper aufgeht; Schnitt neben dem Körper = `noOverlap`; der Schritt
gibt Namen weiter (`passesOnNames`), eigene Flächen heißen `F<n>/extrude/…`; Rezept-Sätze „aufgezogen“/„ausgeschnitten“.
2.3b3b (gebaut) = Ziel-Körper automatisch: Skizze auf einer Fläche eines Körpers → `merge` mit diesem Körper; negative Distanz
(Tippen oder Ziehen) schaltet im selben Rückgängig-Schritt auf `subtract`, positive zurück auf `merge`; Skizze auf der Grundebene → `new`.
Offen für 2.3b3: Umschalten des Vorschlags per Klick am Pfeil (Symbol), Pfeil schon beim Überfahren
eines Bereichs ohne Klick (2.3b3c gebaut: `Document::dependentsOf` zählt Schritte, die die Skizze lesen; Löschen nennt sie wie
bei Körpern), Testdatei `v3/extrude.fission`, Budget der
Live-Vorschau messen.

1. Feature-Typ `extrude` (Eingang: Skizzen-Schritt per Verweis auf den Bereich, Ziel-Körper bei Modus ≠ new). Werte `distance`, `taper`, Wörter
   `extent`, `mode`.
2. Pfeil-Griff direkt auf einem Skizzenbereich (Hover zeigt ihn, UX §2.2), Ziehen = Distanz (negative = in die andere Richtung), Tippen
   ersetzt Ziehen, Modus-Vorschlag nach Haltepunkt 2. „Bis Fläche“: während des Ziehens über eine Fläche fahren rastet ein.
3. Live-Vorschau beim Ziehen (Architektur §3.3: nur dieses Feature neu, auf Basis des gecachten Vorgängers). Budget < 50 ms für einfache Profile messen.
4. Tests: Undo; Modus automatisch richtig in drei Lagen (leere Ebene, Fläche nach außen, Fläche nach innen); Skizze ändern → Körper folgt,
   eine Rundung auf einer Seitenkante bleibt (Naming-Szenario, sobald AP-2.5 da ist; bis dahin `markFace`-Testfeature aus AP-2.10).

## Teil 2.3c – Drehkörper
`revolve`: Profil + Achse (Skizzenlinie, Körperkante, Hauptachse X/Y/Z), Winkel (Standard 360°). OCCT `BRepPrimAPI_MakeRevol`. Namen
`side[L3]` (Rotationsfläche je Profilkante), `capStart/capEnd` bei < 360°. Golden: Rechteck um Achse → Zylinder/Rohr (Formel); Halbkreis →
Kugel. Profil, das die Achse kreuzt → Fehler `revolveCrossesAxis` (Meldung mit Lösung „Profil auf eine Seite der Achse legen“).

**Achse wählbar (2.3d-Achse, Stand):** Der Schritt hat das Textfeld `axis`: `auto` (Vorgabe, die Zahlen `axisU/V/Dx/Dy`, alte Dateien
rechnen unverändert), `x`/`y`/`z` (Hauptachse, nur wenn sie in der Skizzenebene liegt und die Ebene den Ursprung enthält) oder
`line:<id>` (gerade Linie der eigenen Skizze, auch Hilfslinie). Auswahl im rechten Bereich beim Schritt; Ändern ist ein Command mit
Undo. Fehlende Linie → `axisMissing`, Hauptachse quer zur Skizze → `axisOutOfPlane`, Profil schneidet die Achse → `axis`; alle mit
Meldung im Katalog. Offen: Körperkanten als Achse; Klick auf eine Linie in der Ansicht; mehr als sechs Linien im Auswahlstreifen.

## Teil 2.3d – Entlang Pfad
`sweep`: Profil (Bereich) + Pfad (Skizzenkette oder Kanten), Ausrichtung (Standard: Profil bleibt senkrecht zum Pfad – `BRepOffsetAPI_MakePipeShell`
mit Frenet bzw. fester Binormale, siehe AP-0.5 Gewinde). Golden: Kreis entlang Gerade = Zylinder; entlang Viertelkreis = Torus-Viertel (Formel).
Selbstüberschneidung → Fehler mit Erklärung.

**Stand Rechnung und Rezeptschritt:** Schritt `sweep` mit Wörtern `sketch`/`region`
(Profil, `insideU/V` wie bei `extrude`), `path` (Skizzen-Id der Pfadskizze), `pathElements` (Element-Ids, Komma-getrennt, beliebige
Reihenfolge, der Kern kettet sie) und `mode` (new/merge/subtract). Der Schritt liest zwei Skizzen: `FeatureType::readsSketches` (Cache-Schlüssel),
`Document::dependentsOf` kennt `sketch` und `path`. Kern `GeometryKernel::sweepRegion` (OCCT `BRepOffsetAPI_MakePipeShell`, Ecken auf Gehrung).
Nichts wird verschoben: Pfadanfang nicht in der Profilebene → `pathStart`; Pfad dort parallel zur Ebene → `pathParallel`; keine Kette →
`pathBroken`; Element fehlt → `pathMissing`; Körper schneidet sich (BOPAlgo-Selbstschnitt) → `pathSelfCross`; Bereich mit Loch → `regionHole`.
Namen `side[<Profilelement>]` (weitere Flächen `:2`, …), `capStart`/`capEnd` (geschlossener Pfad: keine Kappen).

**Stand Bedienung (AP-2.3f):** In der Skizze einen Bereich wählen, dann „Entlang Pfad“ (Knopf neben „Ziehen“/„Drehen“ oder
Befehlssuche: „entlang pfad“, „sweep“, „rohr“). Der Schritt nimmt die erste passende Kette der anderen Skizzen (neuer Körper, ein
Rückgängig-Schritt). Rechts beim Schritt: Liste der Pfade („Skizze 2 – 3 Linien“, geschlossene gekennzeichnet) und der Modus wie
beim Ziehen (neu/vereint/ausgeschnitten, nur bei Profil auf einem Körper). Ohne passenden Pfad bleibt die Skizze offen und ein
Hinweis sagt, was zu zeichnen ist. Welche Ketten passen, entscheidet der Kern (`features/sweep_paths`, eine Gabelung beendet eine
Kette). Tests: `[sweep]` in `tests/unit`, Fenster-Test `app_sketch_sweep`.

Offen: Profile mit Löchern (Rohr mit Wandstärke aus einem Ring), Pfad aus Körperkanten, Ausrichtung/Verdrehung als Einstellung,
Pfad per Klick in der Ansicht, Lage eines Pfads in der Liste in der Ansicht hervorheben; eine Skizze auf einer senkrechten Ebene
gibt es zurzeit nur auf einer Körperfläche; die Pfadprüfung rechnet im Oberflächen-Thread (bei vielen Ketten in den
Hintergrund legen, Regel 9).

## Teil 2.3e – Übergang
`loft`: zwei oder mehr Profile (verschiedene Skizzen/Ebenen), optional Führungskurven. `BRepOffsetAPI_ThruSections`. Golden: Quadrat → gleich großes
Quadrat versetzt = Prisma; Kreis → Kreis anderer Größe = Kegelstumpf (Formel). Ungleich viele Kanten: OCCT verkraftet das meist; testen, sonst
Fehler mit Erklärung.

**Stand Rechnung und Rezeptschritt (AP-2.3g):** Schritt `loft` mit den Wörtern `sections`
(`<Skizze>:<Bereich>:<u>:<v>`, mit `;` verbunden, `core/loft_sections`), `ruled` („true“/„false“) und `mode`. Kern
`GeometryKernel::loftRegions`; `FeatureType::readsSketches` und `Document::dependentsOf` kennen alle Skizzen. Geprüft werden
benachbarte Profile auf gleiche Ebene (`loftSamePlane`), weniger als zwei (`loftTooFew`), Loch (`regionHole`), ungültiger oder sich
selbst schneidender Körper (`loftFailed`), Bereich oder Skizze weg (`region`, `sketch`). Seitenflächen heißen nach den Elementen
des ersten Profils (`side[L3]`, `side[C1:2]`), dazu `capStart`/`capEnd`. Quadrat → Kreis wird gültig verbunden.

**Stand Bedienung:** In der Skizze einen Bereich wählen, dann „Übergang“ (Knopf neben „Entlang Pfad“ oder Befehlssuche: „übergang“,
„loft“, „trichter“). Jede andere Skizze gibt ihren ersten Bereich ohne Loch; von mehreren Skizzen in einer Ebene nur die erste. Rechts
beim Schritt: ein Schalter je Skizze („Skizze 2 – Bereich 1“, mindestens zwei bleiben an), „Gerade Kanten“ und der Modus (nur wenn eine
der Skizzen auf einem Körper liegt; Ziel ist der Körper der ersten solchen Skizze). Jede Änderung ist ein Rückgängig-Schritt. Eine
Skizze, die man hinzuschaltet, gibt ebenfalls ihren ersten Bereich ohne Loch. Tests: `[loft]` in `tests/unit`, Fenster-Test
`app_sketch_loft`.

Offen: Führungskurven, Profile mit Löchern, Punkt als Profil (Spitze), anderer Bereich einer Skizze wählbar, Reihenfolge ändern,
Profil per Klick in der Ansicht, Körperfläche als Profil; die Partnersuche rechnet die Bereiche im Oberflächen-Thread (Regel 9).

## Für jeden Teil
Regel 10 (Hinweis, Tooltip, Synonyme: „hochziehen“, „extrudieren“, „pull“, „extrude“; „drehen“, „rotationskörper“, „revolve“, „spin“; …),
Rezeptsatz (AP-1.9 `RecipeSentences.js`), Meldungskatalog-Einträge (AP-2.14), Dateiformat (neue Typen: Roundtrip + Alt-Datei).

## Abnahme
- Akzeptanzkriterien: Golden-Tests aller Modi; Skizze ändern → Körper aktualisiert, abhängige Features behalten Bezüge (Naming-Tests).
- Ablauf B Schritt 2 als UI-Test.
- So probierst du es aus: Skizze mit L-Profil, Pfeil auf dem Profil ziehen, `30` tippen → Körper. Skizze öffnen, Stärke 5 → 8: Körper folgt.
  Rechteck auf der Oberseite skizzieren, Pfeil nach unten ziehen → schneidet aus.

## Nicht tun
Keine Verjüngung bei Drehkörpern; keine Twist-Extrusion (das ist Verformen, AP-4.3).

## Folgearbeit aus AP-2.10: Namens-Szenarien nachziehen
Sobald Skizzen Verweise nutzt (`FeatureDraft::refs`, `ExecuteInput::refs`), gehören seine Szenarien in die Produkt-Suite
`tests/unit/naming/` (Vorbild: `test_scenarios.cpp`, die Szenarien des Prototyps in `tests/naming/test_scenarios.cpp` und `test_evil.cpp`
mit denselben Erwartungen) und in die Zufallsprobe (`test_random.cpp`). Der Test-Schritt `markFace` (`refs_support.h`) wird dabei durch den
echten Schritt ersetzt. Ein Schritt ohne Namens-Vertrag (alle erzeugten Flächen benennen, `ElementHistory` liefern) wird nicht aufgenommen.

## Stand 2.3h (2026-12-03): Pfeil ohne Werkzeugwahl
- In der Skizze einen Bereich anklicken: über ihm steht ein Pfeil (`RegionGripLayer.qml`, Punkt und Richtung aus `Sketch.regionGrip()`: Punkt des Bereichs und Ebenennormale, feste Länge auf dem
  Bildschirm). Drücken und ziehen (> 5 Pixel) macht aus dem Bereich sofort den Körper (`pullRegion`, wie der Knopf „Ziehen“) und der Zug läuft am Pfeil des neuen Schritts weiter
  (`HandleLayer.beginExternalDrag`, Wertblase und Tippen wie sonst). Ein Klick ohne Ziehen zieht um die üblichen 10 mm. Der Pfeil bleibt, solange er gehalten wird, auch wenn die Skizze darunter schließt.
- Anlegen und Ziehen sind zwei Verlaufseinträge (wie beim Hover-Knopf des Abrundens). Der Modus (neu/vereinen/ausschneiden) kommt wie bisher aus der Lage der Skizze; negatives Ziehen schaltet auf „ausschneiden“.
- Rezeptsatz: „durch alles“ und „bis Fläche“ nennen den getippten Abstand nicht (`RecipeSentences.qml`, schon so); der Wert steht nur noch im Feld „Ziehen“ und bleibt gespeichert.
- Test: Fenster-Test `app_region_arrow_pull` (nur CI; neue `--simulate`-Aktion `pullitem:` zum Drücken und Ziehen eines Elements mit Objektnamen).
