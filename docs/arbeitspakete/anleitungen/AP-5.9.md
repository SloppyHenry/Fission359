# AP-5.9 Motiv-Bibliothek

**Größe:** L · **Phasendatei:** AP-5.9

## Ziel
2D-Motive (SVG mit benannten Ebenen + Metadaten: Kategorie, Schlagwörter DE/EN, Autor, Quelle, Lizenz, Mindestgröße) in einer Bibliotheks-Leiste mit
Suche, Kategorien, Favoriten; eigene Motive importieren. Platzieren per Ziehen auf ebene und gekrümmte Flächen: erhaben, vertieft, durchbrochen,
aufgesetzt; Höhe und Farbe je Ebene; proportional skalieren, drehen, spiegeln. **Streuen** (Dichte, Größe, Drehung, Abstand, Seed, Rand). Jedes Motiv
ist bei seiner Mindestgröße druckbar (automatischer Test); jede Datei hat vollständige Lizenzangaben (CI). Start: ≥ 150 Motive, ≥ 50 Winter/Weihnachten.

## Voraussetzungen
AP-4.4 (Prägen/Gravieren auf Flächen), AP-4.5 (SVG-Import), AP-3.4 (Farben).

## Vorher lesen
`docs/07-baukaesten.md` „Motiv-Bibliothek“, `docs/03-architektur.md` §8 (Inhalte nur selbst erstellt, CC0, CC-BY-4.0, OFL; Metadaten + CI-Skript).

## Zuschnitt
| Teil | Inhalt | Stand |
|---|---|---|
| **5.9a** | Motivformat, Erzeugung, Prüfskript, Druckbarkeits- und Präge-Test, Einleser `io/motif.h`, 210 Motive als Ressource `:/fission/motifs` | erledigt |
| **5.9b** | Bibliotheks-Leiste (Suche, Kategorien, Favoriten), Platzieren mit Höhe und Farbe je Ebene, eigene Motive einlesen, Hinweis unter der Mindestgröße | offen |
| **5.9c** | Streuen | offen |

## Festlegungen
1. **Herkunft:** Die mitgelieferten Motive sind selbst gezeichnet (`scripts/tools/make_motifs.py`), Lizenz CC0-1.0, Autor „Fission359 contributors“,
   Quelle „own work“. Nichts aus fremden Sammlungen, keine geschützten Figuren oder Logos. Beiträge von Hand sind erlaubt: CC0-1.0 oder CC-BY-4.0,
   mit eigenem Autor; das Skript lässt sie stehen.
2. **Format:** eine SVG je Motiv, `resources/motifs/<kategorie>/<id>.svg`, Angaben im SVG selbst (unten). `resources/motifs/index.json` entsteht daraus
   (`make_motifs.py --index`), nie von Hand.
3. **Streng statt nachsichtig:** `readMotif` nimmt nur dieses Format und gibt sonst einen Grund, nie ein halbes Motiv. Eigene Bilder der Leute kommen
   über den Logo-Import (`svg_logo.h`) herein und werden in 5.9b in Ebenen übersetzt.

### Festlegungen 5.9b
4. **Ein Schritt `motif`**, ein Undo-Schritt. Die SVG steckt im Projekt; es hängt nie an der Bibliothek. Kein neues Dateiformat (13).
5. **Arten** (Wort `mode`): `raised` erhaben (Vorgabe), `engraved` vertieft, `through` durchbrochen, `body` eigener Körper. Auf dem Druckbett oder
   ohne Fläche entsteht immer ein eigener Körper.
6. **Höhe je Ebene** ab der Fläche (`layer1` … `layer12`, 0 = Vorgabe). Erhaben: unterste 0,6 mm, jede Ebene auf einer anderen 0,4 mm höher, Ebenen
   nebeneinander gleich hoch. Vertieft: spiegelbildlich, die unterste am tiefsten, die oberste 0,6 mm. Eigener Körper: 2 mm, dann je 0,6 mm.
   Durchbrochen: die gemeinsame Silhouette geht durch die Wand hinter der Fläche; fallen Stücke heraus, Hinweis mit Anzahl und Ort.
7. **Farbe je Ebene:** ein Eintrag der Flächenfarben je Ebene, dessen Name auf `/*` endet (`F3/motif/layer2/*`): Er gilt für alle Flächen, deren Name
   so beginnt, ein Eintrag für eine einzelne Fläche geht vor (`core::paintedFaces`). So stimmen die Farben ohne Rechnung und bleiben bei jeder Größe.
   Namen: `layer<n>/top|floor|side<k>`; `wall<k>` (äußere Wand einer Vertiefung), `bottom<k>`, `cut<k>/side<m>` tragen die Farbe des Körpers.
8. **Fläche:** eben und Zylinder präzise (B-Rep), Kugel, Kegel, Freiform und freie Körper als Netz (AP-4.4d). Passt es nicht, dieselbe Meldung mit
   passender Größe wie bei Text und Logo. Fläche nicht sicher zuzuordnen → „braucht Hilfe“.
9. **Größe nur proportional:** ein Wert `width`, dazu Drehung und Spiegeln.
10. **Unter der Mindestbreite** nur ein Hinweis mit der Zahl und „Auf … mm vergrößern“.
11. **Tempo:** unter 1 s für 90 % der Motive auf ebener Fläche (`library motifs: how long each takes`, von Hand starten).
12. **Eigene Motive:** SVG über den Logo-Import, je Farbe eine Ebene, neben den eigenen Bausteinen gespeichert (`services/part_store.h`). Autor
    freiwillig, Vorgabe „eigenes Werk“.

**Offene Reste 5.9b:** Auf Kugel, Kegel, Freiform und freien Körpern bleibt das Motiv einfarbig, weil Netze keine benannten Flächen haben; der Schritt
sagt es („Auf dieser Fläche bleibt das Motiv einfarbig.“). Oberfläche (Leiste, Platzieren, rechte Seite) und eigene Motive.
Volumen: Die Anzeige rechnet mit der Vorgabe des Kernels; runde Umrisse auf Zylindern zählen dort bis etwa 1 % der Prägung falsch, am ganzen Körper rund
0,001 %. Die Prüfung „ein Teil ging verloren“ rechnet deshalb mit `exactVolume`, sonst lehnte sie kleine runde Motive ab.

**Ebenen schneiden** (`logo_ink.cpp`): Der Kernel verliert manchmal ohne Meldung eine Linie oder Fläche, vor allem wo Umrisse aufeinander liegen. Jeder
Schnitt wird deshalb im Raster mit der Zeichnung verglichen; stimmt keiner, schneiden die Ebenen nacheinander.

### Format
```xml
<svg xmlns="http://www.w3.org/2000/svg" width="30mm" height="38.283mm" viewBox="0 0 30 38.283">
<!-- SPDX-FileCopyrightText: … --> <!-- SPDX-License-Identifier: CC0-1.0 -->
<title>Bell</title>
<metadata>
<f:motif xmlns:f="urn:fission359:motif:1" id="bell" category="christmas" min-width="20" author="…" source="own work" license="CC0-1.0">
<f:name de="Glocke" en="Bell"/>
<f:keywords de="Weihnachtsglocke, läuten, Schleife" en="christmas bell, ring, bow"/>
<f:layer id="bell" de="Glocke" en="Bell"/> …
</f:motif>
</metadata>
<g id="bell" fill="#dba62f"><path d="M…Z"/></g> …
</svg>
```
- Maße in Millimetern bei der empfohlenen Größe; `min-width` ist die kleinste druckbare Breite des Motivs.
- Eine Ebene ist ein `<g id fill>` mit genau einem `<path d>`, unterste zuerst, in der Reihenfolge der Metadaten. Pfade nur aus M, L, C, Z, absolut, alle
  Umrisse geschlossen, Füllregel „nonzero“. Nichts anderes ist erlaubt.
- Jedes Stück einer Ebene liegt **ganz auf** einer unteren oder **ganz daneben**. Das Erzeugungsskript schneidet die untere frei, wo ein Stück über ihre
  Kante ragen würde; das Bild bleibt gleich.
- Kategorien: `christmas winter easter birthday love nature animals sky ornaments symbols patterns`. Muster füllen ihre Kachel bis an den Rand, was an
  einer Kante endet, geht gegenüber weiter.
- Weiß ist `#f4f2e8`: Reines Weiß hielte der Logo-Import für Papier.

### Druckbarkeit: was zählt als zu dünn?
Gemessen wird bei der Mindestbreite das Bild von oben, für jede sichtbare Ebene und für die Lücken einzeln. „Dick genug“ ist, wo eine Scheibe von 0,8 mm
(2 × Düse 0,4) hineinpasst. Was übrig bleibt, sind Ecken und dünne Stellen. Zu dünn ist ein Rest, wenn er
- nirgends an etwas Dickes grenzt (**zu feine Linie oder zu feiner Punkt**),
- zwei dicke Teile verbindet (**Engstelle**) oder
- weiter als 5 % der längeren Seite über das Dicke hinausragt (**zu lange Spitze**).

Eine Ecke läuft immer zu null aus; das ist kein Steg. Der Drucker rundet sie ab, das Motiv bleibt dasselbe, solange der verlorene Teil klein ist. Deshalb
die 5 %: Ein Sternzacken darf spitz sein, eine Nadel nicht. `strokeWidth` aus AP-4.4 taugt hier nicht: Es mittelt (Fläche durch Umriss) und übersieht
die eine dünne Stelle. Der Test nennt bei einem Fehler die Stelle und die Breite, die passt; sie gehört in `scripts/tools/motifs/sizes.py`.

### Ein Motiv dazu
1. In `scripts/tools/motifs/<kategorie>.py` zeichnen (Formen in `curves.py`, etwa 100 breit, y nach oben), `python3 scripts/tools/make_motifs.py`.
2. `python3 scripts/tools/motif_sheet.py <kategorie>` schreibt einen Kontaktbogen nach `build/motifs/`: ansehen. Auf den ersten Blick erkennbar?
3. `python3 scripts/tools/check_motifs.py`, dann die Tests `library motifs`: Mindestbreite eintragen, neu erzeugen.

## Schritte
### 5.9b
1. Leiste wie Bausteine (AP-5.3): Suche über Namen und Schlagwörter beider Sprachen, Kategorien, Favoriten (Einstellungen). Daten aus
   `:/fission/motifs/index.json`, die SVG erst beim Zeigen lesen.
2. Platzieren: Feature `motif` (Asset-Verweis, Fläche, Lage (u,v,Winkel,Größe,Spiegel), Art, Höhe und Farbe je Ebene) über die Wege aus AP-4.4 (eben und
   Zylinder präzise, sonst Netz). Griffe: Ziehen (Lage), Ecke (Größe proportional, Regel 11), Ring (Drehung).
3. Kleiner als die Mindestbreite → Hinweis mit Zahl, nicht verbieten.
4. Eigene SVGs einlesen (Lizenzfeld Pflicht: „eigenes Werk“). CC-BY-Motive: Namensnennung in den Motiv-Infos und im Über-Dialog.
### 5.9c
Feature `scatter` (Motiv, Fläche, Dichte, Größenbereich, Drehung, Mindestabstand, Seed, Rand): Poisson-Disk-Verteilung, deterministisch.

## Abnahme
Kriterien 1–2 (Tests). So probierst du es aus: Platte, Bibliothek ▸ Weihnachten ▸ Tannenbaum auf die Platte ziehen → erhaben; Ebene „Kugeln“ rot;
Schneeflocken streuen.

## Nicht tun
Keine Motive aus dem Netz ohne Lizenzprüfung. Kein „nur nicht-kommerziell“.
