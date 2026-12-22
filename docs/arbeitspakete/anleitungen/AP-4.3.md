# AP-4.3 Verformen

**Größe:** M · **Phasendatei:** AP-4.3

## Ziel
Verdrehen, Biegen, Verjüngen, Wellen/Rauschen, Kugelig; dazu **Low-Poly** als bewusster Deko-Stil (der einzige Weg zu sichtbaren Facetten, UX §7.3).
Griffe für Stärke und Achse, automatische Netzverfeinerung für glatte Ergebnisse. Eine verdrehte Vase aus einem Polygon-Prisma entsteht in 3 Klicks.

## Voraussetzungen
AP-4.1 (Ergebnis ist frei).

## Vorher lesen
`docs/02-ux-konzept.md` §7.2 (Verzerren nur ausdrücklich, mit Hinweis – Ablauf D Schritt 7), §7.3; AP-4.1-Anleitung.

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe |
|---|---|---|
| **a** | Verformer als reine Funktionen (`twist`, `bend`, `taper`, `noise`, `spherize`) + adaptive Verfeinerung; Golden (Volumen, wasserdicht) | M |
| **b** | Low-Poly (Vereinfachung auf N Facetten) | S |
| **c** | Feature `deform`, Griffe (Achse, Ring/Pfeil), Tippen, Regel 10, Rezeptsatz; Test „verdrehte Vase in 3 Klicks“ | M |
| **d** | „Verzerren“ (ungleichmäßig) mit Warnkarte, Ablauf D Schritt 7 als Test | S |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** „Verzerren“ gehört hierher (AP-2.4 baut nur das gleichmäßige Strecken `stretch`). Warnung als Karte, nicht modal: nichts ändert sich bis zur Bestätigung.
2. **Verfeinerung:** Zielkantenlänge `L = max(Düse/2, Weg der Verformung / 200)`; Kanten länger als `L` werden geteilt (längste zuerst, Obergrenze 2 Mio. Dreiecke, dann Hinweis).
3. **Verdrehen** nimmt Grad je mm **oder** Gesamtwinkel (Umschalter, der Wert bleibt eintippbar); Standardachse Z, Achse wählbar (X, Y, Z oder Skizzenlinie wie beim Drehkörper).
4. Low-Poly: Quadric-Vereinfachung, Ziel „Facetten“ = Zahl ebener Dreiecksgruppen; Wert 4–500.
5. Eingang präziser Körper: Export-Qualität-Netz (0,01 mm), Ergebnis immer neuer freier Körper; kein Verformen an Ort und Stelle.

## Festlegungen aus dem Bau (2026-12-22)
1. **Verfeinerung:** Eine Kante länger als `L` wird nur geteilt, wenn sie von ihrem verformten Verlauf sichtbar abweicht. Ebene Stellen, die eben bleiben, behalten große Dreiecke; das Ergebnis ist gleich glatt und viel kleiner.
2. **Ort im Code:** Verformer, Verfeinerung und Low-Poly liegen in `src/geometry/gal` (`geo/deform.h`, `geo/refine.h`, `geo/low_poly.h`), weil sie nur Dreiecke kennen und `src/features` den Kern allein über diese Schicht anspricht.
3. **Selbstdurchdringung:** Jedes Ergebnis wird darauf geprüft; ein Treffer ist ein Fehler mit Meldung, nie ein stilles Ergebnis. Biegen nennt den größten möglichen Winkel.
4. **Grenzen:** Verdrehen bis 3600° in jede Richtung. Braucht ein Körper mehr Facetten als verlangt (Löcher, getrennte Teile), entsteht der gröbste mögliche mit Hinweis.
5. **Verzerren** beginnt bei 100 %: Auch die Bestätigung ändert die Form noch nicht, erst ein Griff oder eine Zahl.
6. **Ring:** Ein Winkelgriff kann ein ganzer Ring sein (`turns`), über mehrere Umdrehungen; er rastet alle 15° ein.

## Haltepunkte
1. **„Verzerren“** (ungleichmäßiges Skalieren, UX §7.2 / Ablauf D Schritt 7) hier als Verformer mit Warnung „Rundungen und Löcher werden dabei oval.
   Möchtest du stattdessen strecken?“ – bestätigen, dass es hierher gehört (wenn nicht schon in AP-2.4 gebaut).

## Schritte
1. Verformer als reine Funktionen auf Netzpunkten (`src/geometry/mesh/src/deform.cpp`): `twist(axis, degreesPerMm | totalDegrees)`, `bend(axis,
   angle, region)`, `taper(axis, factor)`, `noise(amplitude, scale, seed)`, `spherize(amount)`, `stretchNonUniform` (Verzerren). Vor dem Verformen
   **adaptiv verfeinern** (Kanten länger als Ziel-Länge teilen, Ziel aus Düse und Stärke der Verformung), damit Ergebnisse glatt sind.
2. Low-Poly: Netz vereinfachen auf N Facetten (Quadric-Vereinfachung, eigene einfache Umsetzung oder Manifold-Funktion falls vorhanden) – Wert
   „Facetten“.
3. Feature-Typ `deform` (Wort `kind`, Werte je Art, Achse als Wort/Verweis), Ergebnis frei. Präzise Eingänge werden mit Export-Qualität tesselliert.
4. Griffe: Achse als Linie mit Pfeil; Stärke als Ring (Verdrehen) bzw. Pfeil; Tippen ersetzt Ziehen. Regel 10.
5. Verzerren: Warnhinweis **bevor** etwas passiert (Ablauf D Schritt 7 als Test: Hinweis erscheint, nichts geändert bis zur Bestätigung –
   nicht modal: Karte mit [Trotzdem verzerren] [Stattdessen strecken]).

## Tests
Verdrehen eines Prismas: Volumen bleibt (Verdrehen ist volumenerhaltend, Toleranz 0,5 %), wasserdicht; Verjüngen Faktor 0,5 → Volumen nach Formel
(Pyramidenstumpf-ähnlich); Low-Poly N=20 → genau ≤ 20 Facetten-Gruppen; Ablauf D Schritt 7.

## Abnahme
So probierst du es aus: Prisma 6 Seiten, Verformen ▸ Verdrehen, Ring ziehen auf 90° → gedrehte Vase. Kugel ▸ Low-Poly 30.

## Nicht tun
Kein Verformen präziser Körper „in place“ (Ergebnis ist immer ein neuer freier Körper).
