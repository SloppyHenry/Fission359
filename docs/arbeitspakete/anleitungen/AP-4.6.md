# AP-4.6 Relief und Lithophanie

**Größe:** M · **Phasendatei:** AP-4.6

## Ziel
Ein Bild wird zur Höhenkarte und damit zum **Relief** (eben) oder zur **Lithophanie** (eben, gebogen, Zylinder/Lampenschirm, Kugel) mit Min-/Max-Dicke,
Rahmen und einer Vorschau „gegen Licht“, die qualitativ dem Druck entspricht. Reliefs lassen sich auf Flächen eines Körpers aufbringen (z. B. Deckel).

## Voraussetzungen
AP-4.1 (Ergebnis frei).

## Vorher lesen
`docs/03-architektur.md` §7 (Bilder in `assets/`); AP-4.1, AP-4.4 (Projektion auf Flächen).

## Zerlegung (2026-12-03)
| Teil | Inhalt | Größe | Stand |
|---|---|---|---|
| **a** | `heightmap` eben: Bild → Höhenkarte → geschlossenes Gitternetz mit Rahmen; Dicken-Tests | M | gebaut |
| **b** | Lithophanie gebogen, Zylinder, Kugelkappe (Abwicklung) | M | gebaut |
| **c** | Vorschau „gegen Licht“ im Renderer | S | gebaut |
| **d** | Relief auf eine ebene Fläche eines Körpers aufbringen (Kombination mit AP-4.1) | S | gebaut |

## Festlegungen (2026-12-03)
1. **Haltepunkt 1 bestätigt:** Punktabstand = Düse/2, Obergrenze 2 Mio. Dreiecke (dann gröber mit Hinweis).
2. **Dicken:** Lithophanie Standard min 0,8 mm, max 3,2 mm (Vielfache der Düse, auf ganze Schichten des Profils gerundet); dunkel = dick. Relief: min 0, max frei.
3. **Vorschau:** Durchlicht `exp(−k·Dicke)` mit `k` so, dass 0,8 mm ≈ 85 % und 3,2 mm ≈ 10 % Licht (Annahme für weißes PLA); der Foto-Vergleich im Abschlussvermerk ist eine
   Handprüfung des Maintainers, kein Merge-Hindernis.
4. Bild kommt als Asset (stb_image, Graustufen nach Luminanz Rec. 709), Vorverarbeitung (Kontrast, Gamma) als Regler mit Vorschau.
5. Keine Farb-Lithophanie; Kugel nur als Kappe (nicht Vollkugel) in diesem AP.

## Festlegungen aus Teil a und b (2026-12-22)
1. **Breite** (`width`) ist die ganze Breite samt Rahmen, gemessen entlang der glatten Rückseite; die Höhe folgt aus dem Seitenverhältnis des Bilds.
   Der Zylinder hat keine eigene Breite: Das Bild läuft einmal herum (2π · `radius`), der Rahmen liegt nur oben und unten.
2. **Radius** ist die glatte Innenseite, das Relief wächst nach außen. Gebogen und Zylinder stehen aufrecht (Bild nach vorn), eben liegt es mit
   dem Bild nach oben, die Kugel ist eine Kappe bis höchstens zur Halbkugel. Ist der Radius beim Wechsel der Form zu klein, wird er im selben
   Schritt des Verlaufs passend gesetzt.
3. **Hell oder dunkel dick:** Wort `invert` (`true` = dunkel ist dick, Standard der Lithophanie). Wort `use` (`relief`, `lithophane`) unterscheidet
   die beiden im Rezept; Teil c kann daran die Vorschau festmachen.
4. **Punktabstand** steht als Wert `pointSpacing` im Schritt (unter „Mehr“) und wird beim Anlegen aus der Düse gesetzt. Ein späterer
   Druckerwechsel ändert bestehende Reliefs deshalb nicht.
5. **Mindestdicke 0:** Stellen ohne Dicke gehören nicht zum Körper. Ein ganz leeres Ergebnis meldet `pictureEmpty`.
6. **Gröberes Gitter** ist kein Fehler: Der Schritt bleibt in Ordnung und trägt einen Hinweis (`FeatureState::hint`, `detailReduced`).
7. **Beim Ziehen** rechnen Schritte mit `FeatureType::draftable()` grob (Relief: höchstens 60 000 Dreiecke), nach dem Loslassen wieder voll.
   Ein laufender Entwurf wird fertig gerechnet, bevor der nächste beginnt. Vom Verlauf der Ergebnisse bleiben höchstens 24 mit Netzen im Speicher.
8. **Bild:** Die Originaldatei kommt unverändert ins Dokument. Bilder über 2400 px, gedrehte Fotos und andere Bildarten werden als PNG abgelegt.

## Festlegungen aus Teil c und d (2026-12-22)
1. **Kurve:** Ein einziges `k` trifft 85 % und 10 % nicht zugleich. Es gilt `Licht = min(1; 1,7348 · exp(−0,8917 · Dicke in mm))`: genau 85 % bei 0,8 mm
   und 10 % bei 3,2 mm, unter etwa 0,62 mm volles Licht. Die Kurve steht in `body.frag`; am Bildschirm mit Gamma 2,2 und warmem Ton der Filamentfarbe.
2. **Dicke = Material entlang des Blicks bis zum ersten Austritt.** Ein zusätzlicher Durchgang zeichnet nur die abgewandten Seiten der Lithophanien in
   ein Tiefenbild; Abstand zur Vorderseite = Dicke. Das gilt für jede Form (beim Zylinder zählt nur die vordere Wand, die Lampe steht innen), auch nach
   Löchern und Kombinationen, und braucht in WebGL 2 nur ein Tiefenbild, keine Fließkomma-Farbbilder. Dicken je Netzpunkt gingen beim Kombinieren verloren.
3. **Schalter** „Gegen Licht“ steht neben der Auswahlleiste und im Menü Ansicht, nur wenn ein aktiver Schritt `heightmap` mit `use` = `lithophane` da ist. Er
   gehört zur Ansicht: nicht gespeichert, kein Schritt im Verlauf, Export und geteilte Bilder bleiben gleich.
4. **Relief auf einer Fläche** ist derselbe Schritt `heightmap` mit einem Körper als Eingang und der Referenz `face`. Neue Werte `u`, `v`, `turn` (0) und das
   Wort `side` (`raised`, `engraved`); ohne Eingang haben sie keine Wirkung, alte Dateien sehen gleich aus. `x`, `y`, `z` und die Drehungen fehlen im Schritt: Seine
   Lage kommt von der Fläche und folgt ihr, wenn der Körper davor sich ändert oder bewegt.
5. **Erhaben oder vertieft:** Hell steht in beiden Fällen höher. Vertieft liegt das Hellste bündig mit der Fläche, das Dunkelste um `maxThickness` tiefer;
   `minThickness` und `frameWidth` zählen dann nicht.
6. **Rand:** Das Relief wird mit der Säule über der Fläche samt ihren Löchern geschnitten. Liegt es ganz daneben, meldet der Schritt `reliefOffFace`.
   Beide Netze überlappen um 0,005 mm, damit sie sicher verschmelzen.
7. **Anfang:** Mitte der Fläche, aufrecht gedreht (in Vierteln), 80 % der Fläche breit, 1 mm hoch.

## Haltepunkte
1. **Auflösung:** Empfehlung: Punktabstand = Düse/2 (0,2 mm bei 0,4-Düse), Bild wird entsprechend skaliert; Höchstzahl Dreiecke 2 Mio. (sonst
   Hinweis und gröber). Bestätigen.

## Schritte
1. Feature-Typ `heightmap` (Asset = Bild, Werte Breite, minDicke, maxDicke, Rahmenbreite, Wort `shape` flat|curved|cylinder|sphere, Krümmungsradius,
   Wort `invert`; Lithophanie = dunkel dick). Netz direkt als Gitter erzeugen (geschlossen: Rückseite + Rand), Ergebnis frei.
2. Auf Fläche aufbringen: Höhenfeld auf eine ebene Fläche eines Körpers (präzise Fläche → Netz-Kombination, AP-4.1).
3. Vorschau „gegen Licht“: Renderer-Darstellung mit Hintergrundlicht (Durchlicht ~ exp(−k·Dicke)); Schalter in der Ansicht.
4. Bedienung: Bild ziehen ins Fenster oder Deko ▸ Relief; Karte mit Reglern; Regel 10.

## Tests
Graustufen-Verlauf → Dicken linear zwischen min und max (Messung an Gitterpunkten); Zylinder-Lithophanie geschlossen und wasserdicht; Volumen
plausibel; Dreieck-Grenze greift.

## Abnahme
Kriterium (Vorschau vs. Druck) mit einem Foto. So probierst du es aus: Foto ▸ Lithophanie ▸ Zylinder Ø 80 → Lampenschirm, „gegen Licht“
zeigt das Bild.

## Nicht tun
Keine Farb-Lithophanien (mehrfarbig) in diesem AP.
