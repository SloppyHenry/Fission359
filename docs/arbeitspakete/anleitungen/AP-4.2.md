# AP-4.2 Weich verschmelzen („Knete“)

**Größe:** XL, Spike + Teile a–c · **Phasendatei:** AP-4.2

## Ziel
Formen fließen weich ineinander: weich vereinen, weich abziehen, weich überlappen, mit Regler „Weichheit“ (mm). Die Auflösung wählt das Programm nach
Größe, Weichheit und **Düse** (keine sichtbaren Facetten im Druck), Regler „Feinheit“ unter ▸ Mehr; Vorschau grob, Ergebnis fein. Präzise Eingänge
werden über ein Distanzfeld verrechnet, das Ergebnis ist frei. Kugel + Stern (Ablauf C) verschmilzt in < 2 s; das Ergebnis ist immer wasserdicht.

## Voraussetzungen
AP-4.1 (freie Körper).

## Vorher lesen
`docs/02-ux-konzept.md` §6, §7.3, §12 („Weich verschmelzen / Melt Together“), §15 C; `docs/03-architektur.md` §4 („SDF für Deko“: BVH + Winding Number
oder OpenVDB, Entscheidung im Spike), §8.

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe |
|---|---|---|
| **S0** | Spike und ADR (kein Produktionscode): Messung A gegen B, Bericht `docs/spikes/weich-verschmelzen.md` | M |
| **a1** | `geo::Field` aus Grundformen (analytisch) + smoothUnion/Subtract/Intersect, Offset, eigene Netz-Extraktion (ADR-0016); Golden gegen analytische Werte | M |
| **a2** | Feld aus Netz (BVH + Winding Number), Auflösungsformel, parallel und abbrechbar | L |
| **b** | Feature `smoothCombine`, Vorschau grob / Ergebnis fein, Regler, Regel 10, Rezeptsatz | M |
| **c** | Qualität: Property-Test (50 Zufallskombinationen wasserdicht), Zeit-Test Ablauf C, Druckcheck-Anbindung | S |

## Festlegungen (2026-12-03)
1. **Entscheidung des Maintainers entfällt** (autonomer Ausbau): Die Orchestrierung entscheidet nach dem Spike per ADR. Vorab-Empfehlung **A (eigener BVH + Winding Number, analytische Felder
   für Grundformen)**; B (OpenVDB) nur, wenn A das Zeitbudget (Ablauf C < 2 s, Release, M1) trotz Parallelisierung verfehlt **und** die Paketgröße des Browsers (ADR-0014) es zulässt;
   die Browser-Version muss A auf jeden Fall tragen (kein TBB-Zwang).
2. **Auflösung:** Zellgröße `h = max(Größe/256, min(Weichheit/3, Düse/2))`, Vorschau mit `4·h`, der Regler „Feinheit“ multipliziert `h` (0,5–2). Gitter nur im Hüllquader plus `2·Weichheit`
   (gebaut: Hüllquader einschließlich Übergang plus 1,5 Zellen, siehe ADR-0016).
3. **Glättung:** polynomielle Glättung (quadratisch) mit Radius = Weichheit in mm; Weichheit 0 ist erlaubt und wirkt wie der harte Boolean.
4. Vorschau-Rückmeldung ist Pflicht (Regel 9): während des Ziehens grobe Vorschau mit Aufschrift „Vorschau“, fein im Hintergrund, ein neuer Zug bricht den alten ab.
5. Ergebnis ist `MeshBody` (AP-4.1), Badge „frei geformt“; Namen der Eingänge gehen verloren (Bereiche nur nach Herkunft).

## Spike (zuerst, eigener PR, kein Produktionscode)
Ziel: belastbare Entscheidung per ADR. Vergleich zweier Wege, Signierte Distanzfelder (SDF) aus Netzen zu berechnen:
- **A: eigener BVH + Generalized Winding Number** (Vorzeichen innen/außen robust auch bei leicht kaputten Netzen) + Abtastung auf Gitter, Netz über
  Manifold `LevelSet` (oder Dual Contouring). Ergebnis: `LevelSet` ist zu langsam, gebaut ist eine eigene Extraktion (ADR-0016).
- **B: OpenVDB** (Apache-2.0 seit Version 12; Lizenz GPL-3-kompatibel, aber großes Paket mit TBB/Boost-Abhängigkeiten – Paketgröße und Bauzeit messen).
Messen (Kugel + Stern Ablauf C, Figur aus 6 Teilen, 1 Mio. Dreiecke Eingang): Zeit je Auflösung, Speicher, Qualität (Abweichung vom analytischen SDF
bei Grundformen), Robustheit bei kaputtem Netz, Paketgröße. Bericht in `docs/spikes/weich-verschmelzen.md`, ADR mit Empfehlung, **Entscheidung durch den
Maintainer** abwarten. Analytische SDFs für Grundformen (Kugel, Quader mit Rundung, Zylinder, Torus …) direkt aus den Werten berechnen (exakt und
schnell) statt aus dem Netz – im Spike zeigen, wie viel das bringt.

## Teil 4.2a – Feld-Kern
`geo::Field` (implizite Form) in `src/geometry/mesh`: aus Netz (nach Spike), aus Grundform (analytisch), Operationen smoothUnion/Subtract/Intersect
(polynomielle Glättung mit Radius k in mm), Offset („Aufblasen/Schrumpfen“), Glätten. Zu Netz: Auflösung = min(k/3, Düse/2, Größe/256)… Formel im
ADR festlegen; Gitter nur im Hüllquader + Rand. Parallel, abbrechbar.

## Stand nach a1 und a2 (2026-12-22)
- `geo/field.h`: Felder aus Grundformen (Formeln, außer Text) und Netzen, weich vereinen/abziehen/überlappen, Offset, `fieldCell` (Auflösung), `sampleField` und
  `fieldSurface` (parallel, abbrechbar). `MeshKernel::fromField` macht daraus einen geprüften `MeshBody`.
- „Glätten“ ist nicht gebaut (weder im Feld noch als Werkzeug).

**Für Teil b zu beachten:**
- `FieldBody::coarser` heißt: Es wurde gröber gerechnet als gewünscht. Dann einen Hinweis zeigen wie beim Relief.
- Dünne Stellen und scharfe Kanten leiden, wenn das ganze Ergebnis aus dem Feld kommt. Gelöst in Teil b: Nur der Übergang kommt aus dem Feld.
- Das Netz ist dichter als nötig. Vereinfachen auf 0,002 mm verkleinerte es im Spike auf etwa ein Fünftel.

## Festlegungen für Teil b und c (2026-12-22)
1. **Nur der Übergang kommt aus dem Feld.** Die Körper werden scharf mit Manifold kombiniert. Was die Weichheit dazugibt oder wegnimmt, ist ein eigener
   geschlossener Körper E aus dem Feld, der in die Eingänge hineinreicht: vereinen = A ∪ B ∪ E, abziehen = (A − B) − E, überlappen = (A ∩ B) − E
   (`geo/melt.h`). Außerhalb des Übergangs bleiben Kanten scharf und dünne Stellen ganz.
2. **Am Auslauf taucht E unter die Oberfläche ab**, statt dort zu enden. Sonst verhaken sich die Dreiecke, und es entstehen Krümel und Schlitze.
3. Das Gitter liegt nur dort, wo der Übergang wirkt. Am Ende wird auf 0,002 mm vereinfacht.
4. „Feinheit“ über 1 vergröbert nur bezogen auf die Düse, nie über ein Drittel der Weichheit hinaus; gröber franst der Übergang aus.
   Krümel (eigene Teile oder Hohlräume unter dem Volumen einer Rasterzelle) werden entfernt. Weicht die Zahl der Teile oder Durchgänge vom scharfen
   Ergebnis ab, wird mit halber Zellgröße und mit 5 % kleinerer und größerer Weichheit nachgerechnet; stimmen nicht alle Rechnungen überein, sagt der Schritt das
   (`transitionUnsure`). Zwei Zellgrößen allein genügen nicht: Bei einer Haut dünner als eine Zelle stimmen sie manchmal zufällig überein.
5. **Schritt `smoothCombine`:** zwei oder mehr Körper, Wort `mode` (`union`, `subtract`, `intersect`), Werte `softness` und `fineness`, dazu verborgen `nozzle`
   (die Düse beim Anlegen, damit dieselbe Datei überall denselben Körper ergibt). Beim Abziehen ist der zuerst gewählte Körper das Ziel. Weichheit 0
   kombiniert scharf. Vorgabe: 10 % der längsten Seite des kleinsten Körpers, 1 bis 10 mm, auf 0,5 gerundet.
6. Präzise und freie Eingänge sind erlaubt, das Ergebnis ist frei. Unveränderte Grundformen rechnen mit ihrer Formel (`FeatureType::field`), sonst zählt das Netz.
7. Ein Werkzeug „Weich verschmelzen“ statt dreier; Abziehen und Überlappen schaltet man im rechten Panel um. Keine neue Formatnummer (11 ist unveröffentlicht).

8. Gleich nach dem Verschmelzen scrollt das rechte Panel zum Regler und folgt ihm, bis jemand scrollt oder ihn anfasst: Die „Eckdaten“ darüber erscheinen erst
   mit dem Ergebnis und schöben ihn sonst aus einem kleinen Fenster.

## Teil 4.2b – Feature
`smoothCombine`: Eingänge Körper, Wort `mode`, Werte `softness` (mm), `fineness` (▸ Mehr, Faktor). Vorschau beim Ziehen am Regler mit grober Auflösung
(sichtbar „Vorschau“), danach fein im Hintergrund. Ergebnis frei (Badge). Regel 10 („verschmelzen“, „knete“, „weich“, „melt“, „blend“, „smooth“).

## Teil 4.2c – Qualität und Druckbarkeit
Ergebnis immer manifold (Manifold-Konstruktion prüft) und ohne Selbstüberschneidung; Druckcheck läuft (AP-3.2). Property-Test: 50 zufällige
Kombinationen von Grundformen → immer wasserdicht. Zeit-Test Ablauf C < 2 s (Release, Referenzrechner M1; CI mit großzügiger Grenze).

## Abnahme
So probierst du es aus: Stern + Kugel in der Mitte, beide wählen ▸ Kombinieren ▸ Weich verschmelzen, Regler ziehen → Übergang wird weicher; Zacken im
Rezept 8 → 6 → neu verschmolzen.

## Nicht tun
Keine neue Bibliothek ohne Spike-Entscheidung. Kein Verschmelzen ohne Vorschau-Rückmeldung (UI darf nie hängen, Regel 9).
