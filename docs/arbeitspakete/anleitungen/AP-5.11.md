# AP-5.11 Baukasten „Vasen und Gefäße“

**Größe:** M · **Phasendatei:** AP-5.11

## Ziel
Der Vasen-Baukasten nach `docs/07-baukaesten.md` (Baukasten 2): ① Zweck und Größe · ② Silhouette · ③ Querschnitt · ④ Struktur · ⑤ Rand und Boden ·
⑥ Drucken. Zweck-Voreinstellungen (Blumenvase wasserdicht, Deko, Windlicht, Stiftebecher, Übertopf, Schale). Profilkurve direkt in der 3D-Ansicht mit
Griffen, Überhänge live markiert. Querschnitt-Übergang unten → oben, Motive als umlaufendes Relief. **Vasenmodus-Prüfung** und passende Export-Hinweise.

## Voraussetzungen
AP-5.8, AP-4.8 (Vasen-Generator), AP-4.3 (Verdrehen), AP-4.7 (Strukturen), AP-4.4/4.6 (Relief).

## Vorher lesen
`docs/07-baukaesten.md` Baukasten 2 (Pflichtumfang); AP-4.8 (Vasen-Generator, Vasenmodus-Prüfung).

## Haltepunkte
1. **Windlicht-Sicherheit:** Hinweis „Nur mit LED-Teelicht bei PLA“ fest im Schritt ① (Text bestätigen); Mindestabstand zur Flamme als Wert.
2. **Wasserdicht-Hinweise:** Text mit Empfehlungen (Wandlinien, Temperatur) bestätigen; keine Garantie formulieren.

## Festlegungen
1. **Profil:** keine freie Kurve. Bauch und Hals haben je eine Breite und eine Höhe (`bellyHeight`, `neckHeight`, ganze Prozent der Vasenhöhe, Vorgabe 40/78, mindestens
   15 Punkte Abstand), beide als Griff am Rand der Vase und eintippbar.
2. **Überhang:** Die Grenzen aus Festlegung 12 (AP-4.8) gelten für jede Lage von Bauch und Hals: Zwischen zwei Breiten ist die Wand höchstens 1,5 × 0,45 steil, also 34°.
   Statt roter Markierung bleibt der Griff stehen und ein Satz daneben sagt, warum.
3. **Querschnitt oben** (`topOwn`, `topCorners`, `topFluting`): Beide Umrisse werden an denselben Strahlen aus der Mitte geteilt und je Strahl überblendet. Ein Umriss kann
   sich so nie selbst durchdringen; rund bleibt am runden Ende ein echter Kreis. Zu schräge Übergänge werden mit Meldung abgelehnt.
4. **Boden** folgt der Wand, außer „Boden anders als die Wand“ ist an (`floorOwn`, `floor`). **Rand:** `waves` (0 = glatt) und `lip` (mm nach außen); der Rand-Ø gilt mit Lippe.
   Der gewellte Rand schwingt nach innen und außen, nicht auf und ab: So bleibt je Schicht ein Umriss, und der Vasenmodus geht.
5. **Dateiformat 14.** Ältere Vasen bekommen die Vorgaben und bleiben gleich (Volumen und Fläche im Test).
6. **Lippe:** Sie biegt sich so sanft, dass Lippe, Wand, Drehung und Querschnitt-Übergang zusammen höchstens 0,9 mm je mm nach außen laufen (42°).
7. **Glatte Übergänge** zwischen zwei Freiformflächen (Knick unter 2,5°) zeichnet die Ansicht nicht als Linie; anklickbar bleiben sie.
8. **Baukasten-Format:** Ein Schritt kann `note` (fester Hinweis) und `check: "vaseMode"` (Vasenmodus-Prüfung) haben.
9. **Vasenmodus-Prüfung** (`analysis::checkVaseMode`): je Höhe ein Umriss, kein Hohlraum, kein flaches Dach unterhalb des oberen Endes. Passt das Ergebnis, nennt der
   Export die Einstellung im Slicer.
10. **Windlicht:** engste Stelle innen mindestens 42 mm. Der LED-Hinweis gilt für jeden Kunststoff, deshalb gibt es kein Maß für den Abstand zu einer Flamme.
11. **Vorschau-Tempo:** Nach einem Schritt prüft das Rezept nur Anzahlen und Gültigkeit (`GeometryKernel::inspect`), nicht Volumen und Fläche.

## Offene Reste
- Durchbrüche und Oberflächenstruktur: Die Schritte arbeiten nur auf ebenen bzw. zylindrischen Flächen, und ein Baukasten kann keine Fläche benennen.
- Motive als umlaufendes Relief (nach AP-5.9b), Low-Poly, Untersetzer, Füße, Gravur unter dem Boden, frei gezogene Kurve.
- Probedrucke: gedrehte Sternvase im Vasenmodus (Foto), Blumenvase 24 Stunden mit Wasser.

## Schritte
1. `resources/kits/vases.json` mit allen Optionen; Zweck setzt Standards (Wand, Boden, Vasenmodus an/aus, Ablaufloch).
2. Profil-Griffe in der Ansicht: Stützpunkte der Silhouette als Punkte am Rand der Vase ziehen; Überhang > 45° am Profil rot markiert (Steigung je Abschnitt).
3. Querschnitt-Übergang: Loft zwischen unterem und oberem Querschnitt bzw. Interpolation im Generator.
4. Vasenmodus-Prüfung (aus AP-4.8): eine Wand, keine Inseln je Schicht, keine waagerechten Dächer → Ergebnis mit Erklärung; Export-Hinweis „Im Slicer
   Spiralmodus/Vasenmodus einschalten“.

## Tests
Jede Kombination Zweck × Silhouette druckbar (Property-Test); gedrehte Sternvase besteht die Vasenmodus-Prüfung.

## Abnahme
Gedrehte Sternvase im Vasenmodus gedruckt (Foto); Blumenvase 24 h dicht.

## Nicht tun
Keine Versprechen zur Lebensmittelechtheit.
