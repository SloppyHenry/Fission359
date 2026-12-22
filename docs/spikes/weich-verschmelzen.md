# Spike AP-4.2 S0: Weich verschmelzen über Distanzfelder

**Stand:** 2026-12-22 · **Entscheidung:** [ADR-0016](../adr/0016-distanzfelder.md) (angenommen)

## Kurzfassung
1. **Das Feld ist schnell genug.** Kugel + Stern (Ablauf C), 256 Zellen: 0,05–0,08 s aus Formeln, 0,15 s aus Netzen (8 Kerne).
2. **Manifolds `LevelSet` ist der Engpass.** Vom fertigen Feld zum Netz braucht es dort weitere 6,3–7,4 s. Das Ziel (< 2 s) wird damit um mehr
   als das Dreifache verfehlt.
3. **Eine eigene Extraktion** auf demselben Gitter braucht im Messprogramm zusammen 1,6 s (0,08 Feld + 1,09 Extraktion, ein Kern, nicht optimiert
   + 0,41 Aufbau in Manifold). Dreieckszahl und Volumen sind praktisch gleich.
4. OpenVDB löst diesen Engpass nur mit einer großen Abhängigkeit (TBB) und wurde nicht gebaut.

## Messbedingungen
Linux x86_64, GCC 13, Release, 8 Kerne im Container, **gemeinsam genutzter Rechner** (Last 12 bis 14 während der Messung). Die Zeiten sind daher
eher zu hoch und schwanken; belastbar sind die Verhältnisse. Auf dem Referenzrechner (M1) wurde nicht gemessen. Bei „Feld“ und „ganz“ der beste
von drei Läufen, bei der Aufteilung ein Lauf. Manifold 3.5.4 ohne `MANIFOLD_PAR` (so baut es das Projekt), `LevelSet` rechnet also auf einem Kern.

## Weg A: Zeit je Auflösung
Zellen = längste Seite / Zellgröße. „Ganz“ = Feld, `LevelSet` und fertiger Körper.

| Fall | Zellen | Feld, 1 Kern | Feld, 8 Kerne | ganz mit `LevelSet` | Dreiecke |
|---|---|---|---|---|---|
| Kugel + Stern, Formeln | 64 | 4 ms | 2 ms | 0,11 s | 22 000 |
| | 128 | 18 ms | 4 ms | 0,88 s | 86 000 |
| | 256 | 107 ms | 52 ms | **6,3 s** | 346 000 |
| Kugel + Stern, Netze | 256 | 1,1 s | 0,15 s | 6,8 s | 345 000 |
| Figur aus 6 Kugeln, Formeln | 256 | 0,13 s | 0,08 s | 10,6 s | 437 000 |
| Figur aus 6 Kugeln, Netze | 256 | 6,1 s | 1,0 s | 14,0 s | 437 000 |
| 1,06 Mio. Dreiecke + Kugel | 256 | 9,1 s | 1,3 s | 25,5 s | 776 000 |

Der Suchbaum für 1,06 Mio. Dreiecke entsteht in 0,6 s. **Formeln statt Netzen** machen das Feld bei Kugel + Stern rund 10-mal schneller
(ein Kern), bei der Figur rund 50-mal.

## Wohin die Zeit geht (Kugel + Stern, Formeln)

| Zellen | Feld | `LevelSet` ganz | davon Werte abfragen | eigene Extraktion | Aufbau in Manifold | Vereinfachen auf 0,002 mm |
|---|---|---|---|---|---|---|
| 64 | 3 ms | 128 ms | 19 ms | 29 ms | 29 ms | 17 ms → 10 900 Dreiecke |
| 128 | 10 ms | 1072 ms | 186 ms | 155 ms | 91 ms | 82 ms → 28 600 |
| 256 | 84 ms | 7412 ms | 1855 ms | 1089 ms | 414 ms | 339 ms → 76 600 |

- `LevelSet` geht über alle Gitterpunkte statt nur über die an der Oberfläche. Seine Punkttabelle startet klein; wird sie voll, durchläuft es das
  ganze Gitter noch einmal (Quelltext `src/sdf.cpp`, Version 3.5.4). Welcher Anteil genau darauf entfällt, ist nicht gemessen.
- Volumen bei 256 Zellen: 14136,38 mm³ (`LevelSet`), 14136,13 mm³ (eigene Extraktion). Manifold nahm das eigene Netz in allen drei Auflösungen als
  geschlossen an.
- Messprogramm: `spikes/smooth-combine/extraction.cpp`.

## Gebaute Extraktion (nach der Entscheidung)
- Kugel + Stern, 256 Zellen, ganzer Weg über `MeshKernel::fromField`: **1,59 s** (ein Lauf, derselbe geteilte Rechner, 8 Kerne), 979 000 Dreiecke. Das liegt
  unter 2 s, aber ohne viel Reserve; die Messung auf dem Referenzrechner steht aus.
- Es sind fast dreimal so viele Dreiecke wie bei `LevelSet`, weil keine Gitterpunkte auf die Fläche gezogen werden.

## Grenze: Stellen, die dünner als eine Zelle sind
Das Netz ist auch dort geschlossen, kann aber **kleine Löcher** haben: Zwei Gitterpunkte liegen innen, der Punkt dazwischen außen. Betroffen sind vor allem die
Spitzen des Sterns. Löcher bei Kugel + Stern je Zellgröße (richtig wäre 0):

| Zelle in mm | 0,24 | 0,25 | 0,26 | 0,27 | 0,273 | 0,28 | 0,29 | 0,30 | 0,31 | 0,32 | 0,33 | 0,35 | 0,4 | 0,6 | 0,9 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eigene Extraktion | 96 | 0 | 88 | 0 | 0 | 0 | 0 | 76 | 0 | 68 | 0 | 0 | 56 | 36 | 24 |
| `LevelSet` | – | – | – | – | – | – | 0 | 0 | 0 | 68 | 0 | 0 | 0 | 36 | 0 |

(– = nicht gemessen.) `LevelSet` kennt das Problem auch, aber seltener. Ob es auftritt, hängt davon ab, wie das Gitter zur Spitze liegt; 0,273 mm ist die
Normalqualität genau dieses Beispiels, eine andere Größe des Sterns kann treffen. Abhilfe: Anleitung AP-4.2, „Für Teil b zu beachten“.

## Speicher (gerechnet, nicht gemessen)
`LevelSet` legt eine Tabelle mit 8 Byte je Platz an und rundet zwei der drei Richtungen auf Zweierpotenzen auf. Das sind bei Kugel + Stern mit
256 Zellen etwa 270 MB, bei einem Würfel mit 256 Zellen über 1 GB. Die eigenen Feldwerte brauchen 4 Byte je Punkt ohne Aufrunden: 45 MB bzw. 140 MB.

## Genauigkeit
- **Formeln gegen den präzisen Kern:** Bei 13 Grundformen liegen alle Eckpunkte des Export-Netzes auf 0,000001 mm genau auf der Fläche der Formel.
- **Feld aus dem Netz gegen die Formel:** höchstens 0,012 mm Unterschied; das ist die Abweichung des Export-Netzes selbst.
- **Netz aus dem Feld (`LevelSet`), Kugel mit 10 mm Radius:** höchstens 0,003 mm bei 0,4-mm-Zellen, 0,0007 mm bei 0,2 mm.
- **Scharfe Kanten** werden um bis zu eine Zelle abgeschnitten. Beim achsparallelen Messwürfel war davon nichts zu sehen, weil er genau auf dem
  Gitter lag; das ist nicht der Regelfall.

## Kaputtes Netz
Kugel, bei der jedes fünfzigste Dreieck fehlt: Bei 4000 Prüfpunkten war innen/außen überall richtig (Punkte näher als 0,5 mm an der Fläche nicht
gewertet). Das Ergebnis war geschlossen, das Volumen auf 2 % genau.

## Weg B: OpenVDB (nicht gemessen, nur laut Dokumentation)

| Punkt | Weg A | OpenVDB |
|---|---|---|
| Lizenz | eigener Code | Apache-2.0 seit Version 12 (davor MPL-2.0) [1] |
| Pflicht-Abhängigkeiten | keine | TBB [2]; das vcpkg-Paket 12.0.1 zieht dazu Blosc, Imath, OpenEXR und neun Boost-Teile [3] |
| Netz mit Lücken | Winding Number | Feld mit Vorzeichen verlangt eine geschlossene Oberfläche [4] |
| Browser | Threads des Projekts reichen | TBB müsste mit in den Browser; ob das trägt, ist nicht geprüft |

Zeit, Speicher, Bauzeit und Paketgröße von OpenVDB sind **nicht gemessen**.

[1] openvdb.org, „Release Notes“, Version 12.0.0 · [2] openvdb.org, „Dependencies“ · [3] vcpkg, `ports/openvdb/vcpkg.json` ·
[4] openvdb.org, `MeshToVolume.h`
