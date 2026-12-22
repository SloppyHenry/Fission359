# AP-4.7 Muster und Oberflächenstrukturen

**Größe:** L · **Phasendatei:** AP-4.7

## Ziel
**Durchbruch-Muster** in Flächen (Voronoi, Waben, Kreise, Rauten) mit Randabstand und Stegbreite (≥ Mindestwand). **Oberflächenstrukturen**
(Rändel für Griffe, Holz, Leder, Hammerschlag, Wellen) mit Tiefe und Maßstab. Gitterfüllung (Lattice) für leichte Teile unter ▸ Mehr. Voronoi-Deckel
und Rändel-Drehknopf sind druckbar (Druckcheck grün).

## Voraussetzungen
AP-4.1, AP-2.8, AP-3.2 (Prüfung), AP-3.1 (Mindestwand).

## Vorher lesen
AP-2.8 (Muster), AP-4.6 (Höhenfeld-Technik), `docs/02-ux-konzept.md` §3 (Deko).

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | 2D-Mustergeneratoren (Voronoi mit Seed und Lloyd, Waben, Kreise, Rauten), rein, deterministisch | M |
| **b** | `perforate` auf ebenen Flächen (präzise), Fehler „Steg zu dünn“ mit Lösung, Galerie und Würfel-Knopf | M |
| **c** | Rändel präzise als Nutenmuster auf Zylindern | S |
| **d** | `texture` (Displacement): Holz, Leder, Hammerschlag, Wellen, Netz verfeinern (nach AP-4.3a) | M |
| **e** | Lattice/Gyroid unter ▸ Mehr (nach AP-4.2a) | M |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** ebene Durchbrüche und Rändel auf Zylindern präzise (B-Rep), alles Gekrümmte und Displacement als Netz (Ergebnis frei).
2. Voronoi: Seed und Lloyd-Schritte (3) fest, damit gleiche Werte gleiche Muster liefern; Zellen um die halbe Stegbreite geschrumpft, Ecken mit Radius ≥ Steg/2 gerundet.
3. **Mindeststeg** = Mindestwand des Profils (nie darunter), Rand ≥ Mindestwand; unterschreitet der Wert, bietet die Meldung „Steg auf 0,8 mm setzen“ an.
4. Rändel: Nutenzahl und Tiefe als Werte (gerade/diamant), Tiefe ≤ 0,3 × Radius; Diamant als zwei gekreuzte Nutenscharen.
5. Lattice: nur Gyroid und kubisch; Gyroid als Feld, Schale ≥ 2 × Düse, Auflösung wie AP-4.2.

### Teil d (2026-12-22)
1. Schritt `texture`: Eingang Körper und Flächen-Verweis, Wort `textureStyle` (wood, leather, hammered, waves), Werte Tiefe, Maßstab (`structureSize`), Richtung (Holz und Wellen) und Zufallszahl. Ergebnis frei, das wird vorher gesagt.
2. Höhenfunktionen rein und ohne Kernel, eigener Zufallsgenerator: gleiche Zahl, gleiches Ergebnis auf jedem Rechner und bei jeder Kernzahl.
3. Netz nur auf der gewählten Fläche verfeinern (`geo/refine.h`), Punkte entlang der Normale verschieben. Zum Rand läuft die Tiefe auf 0 aus; Kanten und Nachbarflächen bleiben.
4. Nur nach innen, höchstens die halbe örtliche Wandstärke, sonst Meldung mit einem Klick. Zu viele Dreiecke: Meldung mit dem kleinsten Punktabstand, der geht. Nie still vergröbern.
5. Ebene Flächen und Zylinder. Andere gekrümmte Flächen ausgegraut mit Grund.
6. Kacheln in der Gruppe der Muster und Rillen, Menü Körper ▸ Ändern, Befehlssuche, Griffe für Tiefe und Maßstab, Würfel-Knopf.
7. Kein neues Dateiformat (11), Testdatei `v11/texture.fission`.
8. Im Hintergrund und abbrechbar, Ziel unter 2 s für 60 × 60 mm.

## Abschlussvermerk Teile a, b, c (2026-12-22)
- **a Generatoren** (`geo/pattern2d.h`, ohne Kernel): Zellen (Voronoi), Waben, Kreise, Rauten. Jede Öffnung ist ein konvexer Kern plus Eckradius (halber Steg), Ecken und Kreise bleiben echte Bögen. Stege und Rand gelten durch die Konstruktion. Eigener Zufallsgenerator: gleiche Zahl, gleiches Muster auf jedem Rechner.
- **b Schritt `perforate`:** Werte Zellgröße, Steg, Rand, Tiefe, Zufallszahl; Wörter `pattern` und `cutThrough` (durch die Wand / bis zu einer Tiefe). Auslöser: Deko-Galerie, Menü, Befehlssuche; der Würfel-Knopf speichert eine neue Zufallszahl (ein Undo-Schritt).
- Der Mindeststeg (Wert `minWeb`, nicht sichtbar) ist die Mindestwand des Druckers beim Anlegen; ein späterer Druckerwechsel ändert ihn nicht. Meldungen mit einem Klick: Steg, Rand oder Zellgröße auf den kleinsten Wert setzen.
- „Durch die Wand“ öffnet nur die Wand hinter der Fläche, nicht die Gegenseite eines hohlen Körpers. Höchstens 1000 Öffnungen, sonst Meldung mit der kleinsten Zellgröße, die geht.
- **c Schritt `knurl`** („Griffrillen“, Wort `knurlStyle` gerade/diamant): 90-Grad-Rillen auf der vollen Außenseite eines Zylinders, 3 bis 500, höchstens 0,3 × Radius und 0,4 × Rillenabstand tief. Diamant: gerade Zahl von Reihen, darum rund 30° zur Achse statt genau; von Kreuzung zu Kreuzung ist die Rille gerade.
- **Tempo:** Der allgemeine Schnitt des Kernels brauchte 7,7 s (202 Zellen) und 60 s (36 × 36 Rillen). Beide Schritte setzen die Flächen im Normalfall direkt zusammen (`shell_edit.h`): 1,9 s und 0,5 s, jedes Ergebnis wird geprüft. Berührt eine Öffnung etwas anderes oder ist die runde Fläche unterbrochen (Querbohrung), schneidet der Kernel.
- Dateiformat unverändert. Freie Körper: ausgegraut mit Begründung.
- **Deko-Leiste** (gemeinsam mit AP-4.3, `DecorateFlyout.qml`): Gruppen von Kacheln unter Überschriften. Eine weitere Gruppe ist ein Eintrag in `decorateGroups` (`Main.qml`) und ein Fall in `onDecorateRequested`. Ausgegraute Kacheln nennen den Grund in der Karte und beim Klick in der Hinweiszeile.
- Offen: Gekreuzte Rillen auf einer unterbrochenen runden Fläche rechnen im Hintergrund weiter bis zu einer Minute (abbrechbar).

## Abschlussvermerk Teil d (2026-12-22)
- **Höhenfunktionen** (`geo/surface_texture.h`): Holz, Leder, Hammerschlag, Wellen, auf ein Millionstel gerundet. Rund um einen Zylinder ohne Naht: das Raster wird dafür leicht gestreckt oder gedreht. Wellen sind regelmäßig und haben keine Zufallszahl.
- **Schritt `texture`** auf ebenen Flächen, Zylinder-Außenseiten und Lochwänden. Die Wandstärke wird an jedem Punkt gemessen (Strahl ins Material); bei einem Zapfen zählt höchstens der Radius. Die Struktur beginnt am Rand innerhalb des halben Maßstabs (1 bis 5 mm).
- Der Maßstab braucht mindestens vier Punktabstände. Beim Ziehen rechnet eine gröbere Fassung mit höchstens 60 000 Dreiecken; das Ergebnis danach ist fein.
- **Verfeinern** (`refineMesh`, auch für „Verformen“): Mit jeder Kante wird auch die längste Kante ihres Dreiecks geteilt. Vorher konnte eine kürzere Kante neben einer längeren endlos halbiert werden.
- „Kleine Wellen“ heißt die Struktur in der Oberfläche, weil „Wellen“ schon eine Verformung ist.
- Zeiten für 60 × 60 mm in der Voreinstellung (Linux, ein Kern): Wellen 0,2 s, Holz und Hammerschlag 0,4 s, Leder 1,3 s.
- Offen: Zylinderwände bekommen zu viele Dreiecke. Die Wand beginnt als hohe, schmale Streifen, und beim Halbieren bleiben die Dreiecke schmal. Zapfen mit Radius 10 und Höhe 30: Leder 662 000 Dreiecke in 5,5 s, die ebene Fläche von 60 × 60 mm nur 210 000. Diagonalen innerhalb einer Ebene umlegen half nicht und war viel langsamer. Nächster Ansatz: die Streifen vor dem Verfeinern quer teilen.
- Offen: Kugel, Kegel und Freiform-Flächen. Je Körper nur eine Fläche, weil der Körper danach frei ist; mehrere Flächen in einem Schritt wären der Ausweg. Teil e (Gitter).

## Haltepunkte
1. **Durchbrüche präzise oder als Netz?** Empfehlung: Auf **ebenen** Flächen präzise (2D-Muster als Skizzen-Profile, Ausschneiden; Rändel auf Zylinder
   präzise als Muster von Nuten); alles Gekrümmte und alle Displacement-Strukturen als Netz (Ergebnis frei).

## Schritte
1. 2D-Muster-Generatoren (rein, `src/geometry/gal/pattern2d.*` oder `src/features`): Voronoi (Punkte mit Seed + Lloyd-Relaxation, Zellen schrumpfen um
   Stegbreite/2), Waben, Kreise, Rauten; beschnitten auf die Fläche minus Randabstand. Ergebnis: Profile (Polygone mit gerundeten Ecken).
2. Feature-Typ `perforate` (Eingang Körper + Flächen-Verweis, Wort `pattern`, Werte Zellgröße, Steg, Rand, Seed): Profile durch die Wand ausschneiden
   (präzise, AP-1.7). Steg < Mindestwand → Fehler mit Lösung „Steg auf 0,8 mm setzen“.
3. Feature-Typ `texture` (Displacement): Rändel (diamant/gerade, präzise auf Zylinder als Nuten-Muster), Holz/Leder/Hammerschlag/Wellen als prozedurale
   Höhenfunktion → Netz verfeinern, Punkte entlang Normale verschieben (AP-4.3 Verfeinerung). Ergebnis frei.
4. Lattice (▸ Mehr): Innenraum mit Gitter (kubisch/Gyroid) füllen – Gyroid als implizite Funktion im Feld (AP-4.2) innerhalb einer Schale.
5. Bedienung: Deko ▸ Muster/Struktur, Fläche anklicken, Galerie mit Vorschau-Kacheln, Regler, Würfel-Knopf für neuen Seed. Regel 10.

## Tests
Voronoi: alle Stege ≥ Vorgabe (Messung minimaler Abstand zwischen Zellen), deterministisch bei gleichem Seed; Rändel-Knopf Volumen plausibel, gültig;
Druckcheck grün für beide Akzeptanz-Teile (automatisch).

## Abnahme
So probierst du es aus: Box-Deckel ▸ Muster ▸ Voronoi, Steg 1,2 → Durchbrüche; Würfeln → neues Muster. Zylinder ▸ Rändel → griffiger Knopf.

## Nicht tun
Keine Strukturen aus Bildern (das ist Relief, AP-4.6).
