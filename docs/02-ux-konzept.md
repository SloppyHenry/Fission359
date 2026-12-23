# UX-Konzept

Dieses Dokument beschreibt, **wie sich Fission359 anfühlt**. Es ist verbindlich für alle UI-Arbeitspakete. Wo dieses Dokument und eine technische Bequemlichkeit kollidieren, gewinnt dieses Dokument. Ausnahmen werden per ADR begründet.

---

## 1. Bildschirmaufbau

```
┌───────────────────────────────────────────────────────────────────────────────┐
│ Fission359 — Schlüsselanhänger.fission                       ⌘K  Was suchst du?│
├───────────────────────────────────────────────────────────────────────────────┤
│ Formen   Skizze   Ändern   Kombinieren   Muster   Deko   Prüfen   Export       │
├─────────────┬─────────────────────────────────────────────────┬───────────────┤
│ REZEPT      │                                          ┌────┐ │ EIGENSCHAFTEN │
│ ① Quader    │                                          │OBEN│ │ Quader        │
│   50×20×4   │                                          └────┘ │ Breite  50 mm │
│ ② Rundung   │              3D-ANSICHT                         │ Tiefe   20 mm │
│   4 Kanten  │                                                 │ Höhe     4 mm │
│ ③ Text LENA │          ┌───────────────────────┐              │ Ecken    0 mm │
│ ④ Loch Ø5 ⚠ │          │ Ziehen Abrunden Loch …│ ← Kontext-   │ Farbe   ● ▾   │
│ ── jetzt ── │          └───────────────────────┘   leiste     │ ▸ Mehr        │
│             │                                                 │               │
│ KÖRPER      │            (Druckbett 256 × 256 mm)             │               │
│ ● Anhänger  │                                                 │               │
│ ● Schrift   │                                                 │               │
├─────────────┴─────────────────────────────────────────────────┴───────────────┤
│ Tipp: Ziehe an der Fläche, um sie zu verlängern – oder tippe einfach eine Zahl.│
└───────────────────────────────────────────────────────────────────────────────┘
```

> **Verbindliche Gestaltung (R17, 2026-10-13):** Aussehen und Anordnung legt das Design-System
> [08-gestaltung.md](08-gestaltung.md) fest, Vorlage ist das Mockup [mockups/oberflaeche.html](mockups/oberflaeche.html).
> Die Skizze oben zeigt nur die Aufteilung. Abweichend davon stehen die Werkzeuggruppen als Palette am linken
> Rand der 3D-Ansicht, das Rezept steht unter der Körperliste.

- **3D-Ansicht dominiert.** Die Seitenleisten sind schmal und einklappbar. Auf einem 13"-Laptop hat die 3D-Ansicht mindestens 65 % der Fläche, spätestens im **Fokus-Modus** (beide Seitenleisten aus, Knopf am Ansichtswürfel oder ⇧F).
- **Werkzeuggruppen oben:** höchstens 8 Gruppen mit Alltagsnamen. Ein Klick öffnet eine große, bebilderte Auswahl, keine Liste aus Mini-Icons.
- **Rezept links:** der Verlauf als lesbare Sätze (siehe Abschnitt 4). Darunter die Liste der Körper mit Sichtbarkeit und Farbe.
- **Eigenschaften rechts:** zeigt immer, *was ausgewählt ist* und *was man daran ändern kann*. Selten Gebrauchtes steckt hinter „▸ Mehr“.
- **Hinweiszeile unten:** sagt jederzeit in einem Satz, was man gerade tun kann.
- **Befehlssuche (⌘K / Strg+K):** findet Werkzeuge über Alltagswörter und Synonyme.

---

## 2. Interaktionsmodell

### 2.1 Auswahl zuerst, Werkzeug zuerst: beides geht
- **Auswahl → Aktion:** Fläche, Kante oder Körper anklicken. Eine **Kontextleiste** erscheint daneben, mit nur den Aktionen, die dafür Sinn ergeben (bei einer Fläche: Ziehen, Loch, Aushöhlen, Skizze darauf, Farbe …).
- **Werkzeug → Auswahl:** Werkzeug wählen. Die Hinweiszeile sagt, was als Nächstes anzuklicken ist. Passende Elemente leuchten beim Überfahren auf, unpassende reagieren nicht.

### 2.2 Direkte Griffe: anfassen, ohne ein Werkzeug zu suchen
| Man überfährt … | Es erscheint … | Ziehen bewirkt … |
|---|---|---|
| eine **ebene Fläche** | ein Pfeil in Normalenrichtung | Fläche herausziehen oder hineindrücken (Push/Pull) |
| eine **Skizzenfläche** | ein Pfeil | Körper hochziehen (Extrudieren); Neu, Vereinen oder Ausschneiden erkennt das Programm automatisch |
| eine **Kante** | ein kleiner Viertelkreis-Griff | Abrunden. Mit gedrückter ⌥/Alt-Taste: Abschrägen |
| einen **Körper** (ausgewählt) | Verschiebe-Pfeile, Drehringe, Eck-Quadrate | Verschieben, Drehen, gleichmäßig vergrößern |
| eine **Grundform** | Maß-Griffe an Ecken und oben (wie Tinkercad) | Maße ändern |
| eine **Bohrung** | Durchmesser- und Tiefen-Griff | Bohrung anpassen |

Während des Ziehens zeigt eine **Wertblase** am Zeiger den aktuellen Wert.

**Welche Griffe zu sehen sind, bestimmt das Werkzeug der Palette (AP-1.6, wie im Mockup):** „Verschieben“ (Standard) zeigt das
Gizmo (Pfeile X/Y/Z, Ebenen-Quadrate, Punkt in der Mitte) und die Maßbänder, deren Beschriftung man anklicken und tippen kann;
„Größe“ zeigt die Punkte auf den Flächen und Quadrate an den vier oberen Ecken eines gestrichelten Kastens um den Körper (Kanten in
Bett-Richtung; bei runden und gedrehten Körpern schweben sie daneben): Zieht man an einem Eck-Quadrat, ändern sich alle Maße im
gleichen Verhältnis, die Ecke gegenüber unten bleibt stehen, der Körper bleibt auf dem Bett; Tippen gibt die Prozentzahl ein
(AP-1.6b2); „Drehen“ die Ringe; „Wählen“ keine Griffe. In jedem Werkzeug außer „Wählen“ verschiebt man
einen Körper auch, indem man ihn selbst anfasst und zieht (wie in Tinkercad); die Pfeiltasten verschieben ihn um 1 mm (⇧: 10 mm),
Bild↑/Bild↓ heben und senken ihn. Eine Verschiebung ändert die Lage der Form im Rezept, sie ist kein eigener Rezept-Schritt
([ADR-0010](adr/0010-lage-im-rezept.md)).

**Griff-Art (Einstellung, R19):** Wie die Griffe aussehen, stellt man unter Einstellungen ▸ Griffe ein.
- **Achsen:** farbige Pfeile X/Y/Z zum Verschieben, Maßbänder entlang der Kanten (Klick oder Tippen ändert das Maß), Punkte auf den Flächen zum Strecken.
- **Klassisch:** weiße Eck-Quadrate, Hebe-Pfeil und Maßkästchen, vertraut für Tinkercad-Umsteiger.

Beide Arten lösen dieselben Commands aus und folgen denselben Regeln: Tippen ersetzt Ziehen, Maße ändern verzerrt nie, Rundungen und Löcher bleiben rund (§7). Die Wahl ändert nur die Darstellung, nie das Ergebnis. Voreingestellt ist **Achsen**.

### 2.3 Präzision ohne Reibung
- **Tippen ersetzt Ziehen.** Wer während eines Griffs eine Zahl tippt, ersetzt damit den Wert. `Enter` bestätigt, `Esc` bricht ab, `Tab` springt zum nächsten Maß (Breite → Tiefe → Höhe).
- **Formeln und Einheiten überall:** `25+3`, `40/2`, `1 in`, `2,5 cm`, `Breite/2`. **Komma und Punkt** gelten beide als Dezimaltrenner.
- **Intelligente Abstandsmaße:** Beim Verschieben zeigt das Programm automatisch die Abstände zu den nächsten Kanten an. Ein Klick auf ein Maß macht es editierbar („5 mm vom Rand“). Das ist die Verbesserung des Tinkercad-Lineals.
- **Fangen (Snapping):** Raster (fein, mit dem Zoom angepasst), Ecken, Kantenmitten, Kreismittelpunkte, Flächenmitten, Winkel in 15°-Schritten, Ausrichtungslinien. Gedrückte ⇧/Shift-Taste schaltet das Fangen vorübergehend aus. Die **Genauigkeit des Rasters** stellt man unten in der Statuszeile ein: **Auto** (nach Zoom), ein kleiner Schieberegler durch 10 / 5 / 2 / 1 / 0,5 / 0,2 / 0,1 / 0,05 / 0,02 / 0,01 mm und daneben ein Zahlenfeld für jeden anderen Wert (AP-1.6c).
- **Auf Fläche legen:** Neue Formen landen automatisch auf der Fläche unter dem Mauszeiger, die dabei zur Arbeitsebene wird (das macht Tinkercad gut).
- **Ausrichten:** mehrere Körper auswählen und mit Griffen bündig oder mittig ausrichten.

### 2.4 Vorschau ist immer live
Jede Änderung zeigt sofort das Ergebnis. Bei teuren Operationen erscheint zuerst eine schnelle Näherung (halbtransparent), dann das exakte Ergebnis. Die Oberfläche friert nie ein. Lange Berechnungen zeigen einen Fortschritt und lassen sich abbrechen.

---

## 3. Formen und Werkzeuggruppen

| Gruppe | Inhalt (Beispiele) |
|---|---|
| **Formen** | Quader, Zylinder, Kugel, Kegel, Torus, Röhre, Prisma, Pyramide, Text, Stern; „Als Loch“-Schalter bei jeder Form; **Baukästen** (Karte, Vase, Figur …) |
| **Skizze** | Linie, Rechteck, Kreis, Bogen, Langloch, Polygon, Kurve (Spline), Text; Maß, Regeln, Trimmen, Versetzen |
| **Ändern** | Ziehen, Drehen (Drehkörper), Entlang Pfad, Übergang, Abrunden, Abschrägen, Aushöhlen, Fläche verschieben, Fläche entfernen |
| **Kombinieren** | Vereinen, Ausschneiden, Überlappung behalten, Teilen, Weich verschmelzen |
| **Muster** | Reihe, Kreis, Entlang Pfad, Spiegeln, Kaleidoskop |
| **Deko** | Prägen, Gravieren, Verdrehen, Biegen, Verjüngen, Strukturen, Relief aus Bild, Generatoren |
| **Prüfen** | Messen, Schnitt, Druckcheck, Gewicht und Material |
| **Export** | Speichern als 3MF/STL/STEP, Im Slicer öffnen, Bild teilen |

**Menü „Körper“:** „Als Loch“, „Aufs Bett legen“ und „Auf Fläche legen“ stehen oben, der Rest in Untermenüs: Kombinieren, Ändern (auch Bohren, Gewinde, Text prägen und gravieren, Logo prägen, Löchermuster, Griffrillen, Oberflächenstruktur und Passung, weil sie an einer Fläche ansetzen), Muster, Verformen, Hilfen. Untermenüs lassen sich immer öffnen; ausgegraut sind nur die Einträge darin.

**Bausteine** (parametrische Fertigteile wie Box mit Deckel, Scharnier, Schnappverschluss, Aufhänger-Öse, Zahnrad, Schraubenloch) öffnen sich über eine eigene Bibliothek-Seitenleiste, ebenso die **Motiv-Bibliothek** (2D-Motive für Karten, Reliefs, Schilder).

**Baukästen** führen Schritt für Schritt zu einem eigenen Objekt (z. B. Karte: Format → Hintergrund → Motive → Text → Feinschliff → Drucken), ohne starre Vorlage. Konzept und Bedienung: [07-baukaesten.md](07-baukaesten.md).

---

## 4. Das Rezept (Verlauf)

Das Rezept ist Fusions Timeline, nur verständlich.

```
REZEPT
 ① Quader 50 × 20 × 4 mm
 ② 4 Kanten abgerundet · 4 mm
 ③ Text „LENA“ geprägt · 1,5 mm
 ④ ⚠ Loch Ø 5 mm durchgehend      ← braucht Hilfe
 ─── jetzt ───                      ← verschiebbarer Zeitmarker
 ⑤ (ausgeblendet) Fase 0,5 mm
```

- **Jeder Eintrag ist ein Satz** mit Symbol, den wichtigsten Werten und auf Wunsch einem Mini-Vorschaubild.
- **Überfahren** hebt die betroffene Geometrie hervor, **Klicken** öffnet die Bearbeitung mit denselben Griffen wie beim Erstellen.
- **Zeitmarker:** Man zieht ihn zurück, um das Modell in einem früheren Zustand zu sehen und dort etwas einzufügen.
- **Ausblenden** (statt Löschen) macht Schritte vorübergehend unwirksam.
- **Gruppen:** Mehrere Schritte lassen sich zu „Schraubenlöcher“ zusammenfassen und benennen.
- **Status:** grün = ok, gelb ⚠ = braucht Hilfe (z. B. Bezug verloren), rot = geht nicht. Ein Klick erklärt das Problem (siehe Abschnitt 9).
- **Umsortieren** per Ziehen ist erlaubt, wenn die Abhängigkeiten es zulassen. Sonst erklärt das Programm, warum nicht.

### Benannte Maße
Ein Bereich „Maße“ (ausklappbar unter dem Rezept, oder `⌘M`) zeigt eine Tabelle:

| Name | Wert | Verwendet in |
|---|---|---|
| Breite | 50 mm | ①, ④ |
| Lochabstand | Breite − 10 mm | ④ |

- In jedes Zahlenfeld kann man `Breite` schreiben, mit Autovervollständigung.
- **Schieberegler-Modus:** Maße lassen sich als Regler anzeigen. So wird jedes Modell zum Konfigurator („Mach den Anhänger breiter“).

---

## 5. Skizzieren für Einsteiger

Skizzen mit Regeln (Constraints) sind der mächtigste und zugleich abschreckendste Teil von Fusion. Unsere Antworten darauf:

1. **Skizze auf Klick:** „Skizze“ wählen und auf eine Fläche oder die Grundebene klicken. Die Ansicht dreht sich animiert senkrecht darauf.
2. **Regeln entstehen automatisch** beim Zeichnen: waagerecht, senkrecht, Endpunkt-auf-Endpunkt, tangential. Sie erscheinen als dezente Symbole und lassen sich per Klick entfernen.
3. **Maße durch Klicken und Tippen:** Linie anklicken, Zahl tippen, fertig. Es gibt keinen separaten Bemaßungsdialog.
4. **Statusfarben mit Worten:**
   - Blau = „kann sich noch bewegen“. Zieht man daran, sieht man, was noch frei ist.
   - Dunkel = „steht fest“.
   - Die Hinweiszeile sagt: „Diese Skizze kann sich noch in 2 Richtungen bewegen. Tipp: Gib der linken Linie ein Maß.“
   - **Wichtig:** Eine nicht voll bestimmte Skizze ist **kein Fehler**. Sie wird nie rot markiert.
5. **Widersprüche werden erklärt**, nicht nur markiert: „Diese zwei Regeln widersprechen sich: Linie A soll 30 mm lang sein, aber auch genauso lang wie Linie B (40 mm). [Längenmaß entfernen] [Gleich-lang-Regel entfernen]“
6. **Geschlossene Flächen werden automatisch erkannt** und schattiert. Darauf erscheint sofort der Zieh-Pfeil.
7. **Formen auch in Skizzen:** Rechteck, Kreis, Polygon und Langloch sind mit einem Klick da und nicht nur Linien.

---

## 6. Präzise Körper und freie Formen: ein Modell

Intern gibt es zwei Arten von Körpern:
- **Präzise** (B-Rep): exakte Flächen, ideal für Funktionsteile, STEP-fähig.
- **Frei** (Netz oder Feld): für weiches Verschmelzen, Verformen, Strukturen und Reliefs.

**Für Nutzer ist das ein Modell:**
- Man kann Deko-Operationen auf präzise Körper anwenden. Das Ergebnis ist dann ein freier Körper, gekennzeichnet durch ein kleines Badge „frei geformt“ mit Erklärung beim Überfahren.
- **Das Rezept bleibt trotzdem durchgängig änderbar.** Ändert man oben den Lochdurchmesser, wird das weiche Verschmelzen danach neu berechnet.
- Vorgänge, die bei freien Körpern nicht gehen (z. B. eine exakte Kante abrunden), sind nicht versteckt, sondern ausgegraut und erklärt: „Abrunden braucht exakte Kanten. Dieser Körper ist frei geformt. Tipp: Runde die Kante *vor* dem Verschmelzen ab (Schritt ③).“
- STL-, 3MF- und OBJ-Export funktionieren für alles. STEP nimmt nur präzise Körper auf: Die Export-Karte nennt vorher, welche freien Körper fehlen werden, und bietet mit einem Klick 3MF an (Festlegung 2026-12-22).

---

## 7. Tinkercad: was wir übernehmen und was wir besser machen

**Übernehmen:**
- Formen per Drag-and-drop aufs Bett ziehen, die sofort auf der Fläche darunter landen
- **„Als Loch“-Schalter** an jeder Form: wird intern zu „Ausschneiden“ im Rezept
- Weiße Maß-Griffe an Grundformen
- Sofortiges, spielerisches Gefühl; freundliche Farben

### Die vier Tinkercad-Ärgernisse aus echtem Nutzer-Feedback

Diese Punkte sind **verbindlich**. Ablauf D (Abschnitt 15) prüft sie als Regressionstest.

#### 7.1 Ausschneiden ist umständlich
**Tinkercad:** Form als „Loch“ markieren, Loch und Körper zusammen auswählen, „Gruppieren“. Vorher sieht man keine Wirkung. Danach steckt das Loch in der Gruppe, und um es zu ändern, muss man die Gruppe wieder auflösen.

**Fission359:**
- **Sofort sichtbar:** Sobald eine Form „Als Loch“ markiert ist und einen Körper berührt, ist sie live ausgeschnitten. Es gibt **keinen Gruppieren-Schritt**.
- **Klares Ziel:** Ein Etikett am Loch zeigt „schneidet aus: Anhänger“. Das Ziel ist automatisch der Körper, auf dem das Loch abgelegt wurde. Ein Klick auf das Etikett ändert das Ziel, auch auf mehrere Körper.
- **Das Loch bleibt greifbar:** Es bleibt als halbtransparente Geisterform anklickbar. Verschieben, Größe ändern und Löschen gehen jederzeit, das Ergebnis aktualisiert sich live.
- **„Durchgehend“ ist Standard** für Löcher. Man muss die Tiefe nicht raten, und das Loch geht auch dann ganz durch, wenn der Körper später dicker wird.
- **Weitere Wege führen zum gleichen Ergebnis:** auf eine Fläche skizzieren und mit dem Pfeil hineindrücken (Ziehen erkennt „Ausschneiden“ automatisch), Bohrungs-Assistent für Schrauben, Werkzeug „Ausschneiden“ für beliebige Körper.

#### 7.2 Rundungen verziehen sich beim Größe-Ändern
**Tinkercad:** Ändert man ein Objekt ungleichmäßig in der Größe, wird alles mitgestreckt. Aus einer runden Ecke wird eine Ellipse, aus einem runden Loch ein Oval.

**Fission359: „Maße ändern verzerrt nie.“**
- **Griffe ändern Maße, nicht die Skalierung.** Ein Quader mit 3-mm-Ecken wird breiter, die Ecken bleiben 3-mm-Viertelkreise. Löcher bleiben rund und behalten ihren Durchmesser.
- **Das gilt auch für fertige, kombinierte Körper.** Zieht man an einer Seitenfläche, wird der Körper **gestreckt** (Fläche verschoben bzw. „Intelligentes Strecken“: Körper an einer Ebene teilen, Mittelstück verlängern), nicht skaliert. Rundungen, Löcher und Text bleiben unverändert.
- **Echtes Verzerren gibt es nur auf ausdrücklichen Wunsch** (Ändern ▸ Mehr ▸ „Verzerren“), mit Hinweis: „Rundungen und Löcher werden dabei oval. Möchtest du stattdessen strecken?“
- **Proportionales Vergrößern** (alles gleichmäßig) bleibt einfach erreichbar: Eck-Griff (Werkzeug „Größe“) oder Prozentangabe. Der Eck-Griff ist immer gleichmäßig, es gibt keinen verzerrenden; ⇧ während eines Zugs schaltet deshalb nur das Fangen aus (Festlegung AP-1.6, 2026-10-18).

#### 7.3 Niedrige Auflösung
**Tinkercad:** Rundungen bestehen aus wenigen Segmenten, und runde Löcher werden im Druck eckig.

**Fission359: „Rund ist rund.“**
- Präzise Körper sind mathematisch exakt, ein Kreis ist ein Kreis. Es gibt **keinen „Seiten“-Regler**.
- Die Ansicht verfeinert die Darstellung automatisch beim Hineinzoomen. Auch aus der Nähe sind keine Facetten sichtbar.
- Beim Export weicht das Modell standardmäßig höchstens 0,01 mm ab, das ist feiner als jede Düse. Der Wert ist einstellbar.
- Freie Körper (Verschmelzen, Strukturen) wählen ihre Auflösung automatisch passend zu Düse und Größe. Ein Regler „Feinheit“ steckt unter ▸ Mehr.
- **Eckig nur, wenn gewollt:** „Low-Poly“ gibt es als Deko-Stil (Prisma mit n Seiten, Low-Poly-Verformer).

#### 7.4 Zu wenige Funktionen
**Tinkercad:** Es gibt keine Skizzen, keine Maße mit Bezügen, kein Abrunden beliebiger Kanten, keine Parameter, keinen Verlauf und keine Gewinde.

**Fission359:** Das ist der Kern von Phase 2 (Präzision) und Phase 4 (Spielwiese). Alles ist so verpackt, dass man beim Einstieg nichts davon sehen muss (fortschreitende Tiefe).

**Außerdem besser:** exakte Abstände statt Augenmaß, präzise Bohrungen, kein Browser, offline, schnell.

---

## 8. Was wir von Fusion übernehmen und was nicht

**Übernehmen:**
- Parametrischer Verlauf, Skizzen mit Regeln, benannte Parameter
- Push/Pull, Abrunden, Aushöhlen, Muster, Bohrungs-Assistent
- ViewCube, Schnittansicht, Messen
- STEP-Austausch

**Weglassen oder vereinfachen:**
- Komponenten/Körper/Ursprünge-Hierarchie → nur **Körper**. Gruppen gibt es optional, Baugruppen kommen später.
- Modale Dialoge mit 15 Feldern → Griffe plus schlanke Eigenschaftsleiste
- Kryptische Timeline-Fehler → erklärte Fehler mit Lösungsvorschlag
- Workspaces (Design/Render/Manufacture …) → ein Arbeitsbereich
- Cloud und Konto → lokal

---

## 9. Fehler und Hinweise

**Regeln:**
1. Geometrie-Fehler öffnen **nie** einen modalen Dialog.
2. Jede Meldung beantwortet drei Fragen: **Was ist passiert? Wo? Was kann ich tun?**
3. Wenn möglich, gibt es **Ein-Klick-Lösungen**.
4. Das Modell zeigt den letzten gültigen Zustand. Das gescheiterte Ergebnis erscheint als rote Geistergeometrie.

**Beispiele:**

> **Abrunden mit 5 mm geht hier nicht.**
> Die Kante grenzt an eine Fläche, die nur 3,2 mm breit ist. Die Rundung passt dort nicht hinein.
> [Größtmöglichen Wert verwenden (3,1 mm)] [Diese Kante weglassen] [Wert ändern]

> **Das Loch hat seinen Bezug verloren.**
> Es saß auf einer Fläche, die es nach deiner Änderung in Schritt ② nicht mehr gibt.
> [Neue Fläche wählen] (die alte Position ist als Geist eingezeichnet)

> **Die Wand ist hier nur 0,3 mm dick.**
> Dein Drucker (0,4-mm-Düse) kann Wände unter 0,8 mm nicht zuverlässig drucken.
> [Stelle zeigen] [Aushöhlen-Stärke auf 1,2 mm setzen]

Die Texte stammen aus einem **Meldungskatalog** (siehe AP-2.14). Technische Kernel-Fehler werden darin auf verständliche Ursachen abgebildet.

---

## 10. Navigation und Eingabegeräte

- **Maus (Standard):** Rechte Taste ziehen = drehen, mittlere Taste ziehen = verschieben, Rad = Zoom zum Zeiger.
- **Voreinstellungen** für Umsteiger: „wie Fusion“, „wie Tinkercad“, „wie Blender“, „wie SketchUp“. Das wird beim ersten Start abgefragt; bis dahin im Menü Ansicht. Belegung: Fusion = Mitte verschiebt, Umschalt + Mitte dreht; Tinkercad = rechts dreht, Umschalt + rechts oder Mitte verschiebt; Blender = Mitte dreht, Umschalt + Mitte verschiebt, Strg + Mitte zoomt; SketchUp = Mitte dreht, Umschalt + Mitte verschiebt. In allen Stilen: Mausrad zoomt zum Zeiger, Alt + links dreht, Umschalt + links verschiebt.
- **Trackpad (macOS):** zwei Finger = drehen, Shift + zwei Finger = verschieben, Pinch = Zoom. Smart Zoom (Doppeltipp) zentriert auf die Fläche.
- **ViewCube** oben rechts: Flächen, Kanten und Ecken sind klickbar (je Fläche 3 × 3 Felder), mit animierten Übergängen.
- **Auswahl (AP-1.4):** Fahren leuchtet, Klick wählt Fläche, Kante oder Ecke (was näher ist), **Doppelklick wählt den Körper**, Umschalt-Klick fügt hinzu oder nimmt weg, mit der linken Taste einen Rahmen ziehen wählt, was zu sehen ist; Esc wählt nichts. „Wählen: Alles | Körper | Flächen | Kanten | Ecken“ begrenzt, was reagiert.
- **Senkrecht auf eine Fläche schauen:** Fläche wählen und **L** (Ansicht ▸ Auf Fläche schauen); auf dem Trackpad Smart Zoom (Doppeltipp mit zwei Fingern). Das war bis AP-1.3 der Doppelklick auf die Fläche; der Doppelklick wählt jetzt den Körper (wie in Tinkercad).
- `F` = alles zeigen, `⇧F` = Fokus-Modus (Seitenleisten aus und wieder an), `Pos1`/`Home` = Startansicht, `1–7` = Standardansichten, `P` = Perspektive/Orthografisch.
- **3D-Maus (SpaceMouse):** später (Backlog).

### Tastenkürzel für Projekte und Tabs

Die Tabelle gilt für alle Arbeitspakete: Wer ein Kürzel braucht, nimmt das hier genannte oder trägt ein neues ein (und in die Befehlssuche, `CommandCatalog.qml`). Auf dem Mac heißt die Haupttaste ⌘, unter Linux Strg.

| Aktion | macOS | Linux |
|---|---|---|
| Neu / Öffnen / Speichern | ⌘N / ⌘O / ⌘S | Strg+N / Strg+O / Strg+S |
| Speichern unter | ⇧⌘S | Strg+⇧+S |
| Tab (Projekt) schließen | ⌘W | Strg+W |
| Nächster Tab | ⌃Tab oder ⇧⌘] | Strg+Tab oder Strg+Bild↓ |
| Voriger Tab | ⌃⇧Tab oder ⇧⌘[ | Strg+⇧+Tab oder Strg+Bild↑ |
| Rückgängig / Wiederholen | ⌘Z / ⇧⌘Z | Strg+Z / Strg+⇧+Z (auch Strg+Y) |
| Befehlssuche | ⌘K | Strg+K |
| Ansichten, Fokus, Löschen usw. | siehe oben (F, ⇧F, 1–6, P, Entf) | gleich |

---

## 11. Lernen im Programm

- **Erster Start:** Sprache, Drucker auswählen (bestimmt die Druckbettgröße), Maus-Stil, dann „Bist du neu hier? [Mission starten] [Einfach loslegen]“.
- **Startbildschirm „Was möchtest du bauen?“:** Kacheln für Karte, Vase/Gefäß, Figur, Christbaumschmuck, Schild, Halterung, Box, Ersatzteil und Leer. Jede Kachel startet den passenden **Baukasten** oder bietet passende Missionen und Bausteine an. Es gibt keine starren Fertig-Vorlagen.
- **Missionen:** geführte Mini-Projekte von 3 bis 10 Minuten. Schritte werden durch Hervorhebung erklärt. Das Programm **prüft den echten Modellzustand** („Super, der Quader ist 50 mm breit!“), statt nur „Weiter“-Klicks zu zählen.
- **Lotse:** Eine Karte unten in der 3D-Ansicht zeigt den nächsten Missionsschritt. Er lässt sich jederzeit ein- und ausschalten (an der Karte oder unter Einstellungen). Er blendet nur Hilfe ein und aus, nie Werkzeuge oder Felder; es gibt also keinen getrennten Anfänger- und Profimodus (Design-Prinzip 8).
  Abläufe und Abweichungen: [Bauanleitung AP-5.1](arbeitspakete/anleitungen/AP-5.1.md).
  1. Dein erster Schlüsselanhänger
  2. Ein Stern für den Weihnachtsbaum
  3. Eine Wandhalterung, die hält
  4. Box mit Deckel, die passt
  5. Ausstechform aus einer Zeichnung
- **Tooltip-Karten:** Nach 0,8 s über einem Werkzeug erscheint eine Karte mit einer 3–5-Sekunden-Animation, einem Satz Erklärung und dem Tastenkürzel.
- **„Zeig mir wie“-Knopf** in der Eigenschaftsleiste spielt eine kurze Animation zum aktiven Werkzeug ab.
- **Befehlssuche mit Synonymen:** „runde ecken“ → Abrunden, „bohren“/„schraube“ → Bohrung, „hohl“ → Aushöhlen, „spiegeln“, „namen“ → Text.

---

## 12. Sprache: Glossar

UI-Texte verwenden ausschließlich die Begriffe in der mittleren Spalte. Englische UI-Begriffe in Klammern sind für die englische Übersetzung.

| Fachbegriff (Fusion) | Fission359 (DE) | Fission359 (EN) | Kurz-Erklärung im Tooltip |
|---|---|---|---|
| Extrude / Press Pull | Ziehen | Pull | Fläche oder Skizze in die Höhe ziehen |
| Revolve | Drehkörper | Spin | Profil um eine Achse drehen (Vasen, Knöpfe) |
| Sweep | Entlang Pfad | Along Path | Profil an einer Linie entlangführen |
| Loft | Übergang | Blend Between | Weicher Übergang zwischen zwei Formen |
| Fillet | Abrunden | Round | Kanten rund machen |
| Chamfer | Abschrägen (Fase) | Bevel | Kanten schräg abschneiden |
| Shell | Aushöhlen | Hollow | Innen hohl machen, Wandstärke behalten |
| Join | Vereinen | Merge | Zu einem Körper verbinden |
| Cut | Ausschneiden | Subtract | Eine Form aus einer anderen herausschneiden |
| Intersect | Überlappung behalten | Keep Overlap | Nur das, was beide gemeinsam haben |
| Split Body | Teilen | Split | Körper an einer Fläche zerteilen |
| Pattern | Muster | Repeat | Etwas mehrfach anordnen |
| Mirror | Spiegeln | Mirror | Spiegelbildlich kopieren |
| Sketch | Skizze | Sketch | 2D-Zeichnung als Grundlage |
| Mesh body | frei geformt | free-form | Körper aus vielen kleinen Dreiecken, ohne exakte Kanten (AP-4.1) |
| Profile / Region | Bereich | Area | Geschlossene Fläche in einer Skizze, aus der ein Körper werden kann |
| Constraint | Regel | Rule | z. B. „parallel“, „gleich lang“ |
| Dimension | Maß | Measure | Länge, Abstand oder Winkel festlegen |
| Fully Constrained | steht fest | locked | Die Skizze kann sich nicht mehr bewegen |
| Timeline | Rezept | Recipe | Alle Schritte nacheinander, jederzeit änderbar |
| User Parameter | Benanntes Maß | Named Measure | Ein Maß mit Namen, nutzbar in Formeln |
| Configuration, Design Table | Variante | Variant | Ein Satz von Werten für die benannten Maße, z. B. Klein und Groß |
| Body | Körper | Body | Ein festes Teil |
| Construction Plane | Hilfsebene | Helper Plane | Unsichtbare Fläche zum Zeichnen, Teilen und Spiegeln |
| Neutral Plane | Neutrale Ebene | Neutral Plane | Fläche, an der eine Schräge ihr Maß behält |
| Offset | Versetzen | Offset | Parallel verschieben |
| Draft | Schräge | Taper Face | Fläche leicht neigen |
| Clearance | Spiel | Play / Gap | Luft zwischen Teilen, damit sie passen |
| Fit | Passung | Fit | Wie zwei Teile zusammensitzen: locker, Steckpassung, Presspassung, Drehpassung (AP-3.3) |
| Emboss / Deboss | Prägen / Gravieren | Emboss / Engrave | Erhaben / vertieft |
| – | Logo | Logo | Die gefüllten Flächen einer SVG-Datei, geprägt oder graviert (AP-4.4) |
| Smooth Boolean | Weich verschmelzen | Melt Together | Formen fließen weich ineinander |
| Heightmap | Relief | Relief | Ein Bild als Höhen: helle Stellen stehen hervor |
| Lithophane | Lithophanie | Lithophane | Ein Foto als dünne Platte oder Lampenschirm, das gegen Licht sichtbar wird |
| Perforation | Löchermuster | Hole pattern | Viele gleichmäßige Löcher in einer ebenen Fläche: Zellen, Waben, Kreise oder Rauten (AP-4.7) |
| Displacement / Texture | Oberflächenstruktur | Surface structure | Holz, Leder, Hammerschlag oder kleine Wellen, in eine Fläche gedrückt; der Körper wird frei geformt (AP-4.7) |
| Web | Steg | Bar | Das Material zwischen zwei Löchern eines Löchermusters |
| Knurling | Griffrillen (Rändel) | Grip grooves | Rillen rund um einen Zapfen oder Knopf, gerade oder gekreuzt (AP-4.7) |
| Deform | Verformen | Deform | Einen Körper als Ganzes verdrehen, biegen, verjüngen …; das Ergebnis ist eine freie Form |
| Twist | Verdrehen | Twist | Von unten nach oben immer weiter drehen (gedrehte Vase) |
| Bend | Biegen | Bend | Entlang eines Bogens krümmen (gebogenes Namensschild) |
| Taper | Verjüngen | Taper | Ein Ende schmaler oder breiter machen |
| Wave / Noise | Wellen / Aufrauen | Waves / Roughen | Gleichmäßige Wellen bzw. unregelmäßige Buckel auf der Oberfläche |
| Spherize | Kugelig | Round out | Zu einer Kugel hin aufblasen |
| Low-poly / Decimate | Low-Poly | Low-poly | Wenige flache Facetten als bewusster Stil |
| Non-uniform scale | Verzerren | Distort | Je Richtung anders strecken; Rundungen und Löcher werden oval, deshalb mit Rückfrage |
| – | Baukasten | Kit | Schritt für Schritt zum eigenen Objekt (Karte, Vase, Figur) |
| – | Motiv | Motif | 2D-Bild zum Prägen, Gravieren oder Durchbrechen |
| – | Griffe: Achsen | Handles: Axes | Farbige Pfeile und Maßbänder am ausgewählten Körper |
| – | Griffe: Klassisch | Handles: Classic | Eck-Quadrate und Maßkästchen, wie in Tinkercad |
| – | Akzentfarbe | Accent colour | Die Farbe für Knöpfe und Markierungen, frei wählbar |
| – | Mission | Mission | Kurze Aufgabe am echten Modell; der Lotse prüft, ob es geklappt hat |
| – | Lotse | Guide | Zeigt in Missionen den nächsten Schritt, ein- und ausschaltbar |
| – | Fokus | Focus | Blendet die Seitenleisten aus, die 3D-Ansicht wird groß |
| – | Generator | Generator | Macht aus wenigen Reglern etwas Fertiges (Zierstern, Zahnrad, Box mit Deckel, Vase, Christbaumkugel, Schneeflocke, Ausstechform); „Überrasch mich“ würfelt die Werte |
| – | Ausstechform (Schneide, Rand) | Cookie cutter (blade, rim) | Dünne Wand mit Rand um einen Bereich; die Zeichnung ist so groß wie das Plätzchen |
| Pitch Circle | Teilkreis | Pitch circle | Modul × Zähne; die Achsen zweier Zahnräder stehen je einen halben Teilkreis auseinander |
| – | Streuen | Scatter | Ein Motiv zufällig über eine Fläche verteilen |
| Appearance | Material | Material | Woraus ein Filament ist (PLA matt, Silk, PETG …); bestimmt, wie Körper in seiner Farbe aussehen |
| – | Teilen | Share | Ein Bild oder einen Drehteller der sichtbaren Körper als Datei speichern (nichts wird hochgeladen) |
| Wireframe | Dreiecke zeigen | Show triangles | Zeigt in der Ansicht das Netz, das beim Export in die Datei kommt |
| – | Drehteller | Turntable | Kurzes animiertes Bild (GIF), in dem sich die Körper einmal drehen |
| Undo / Redo | Rückgängig / Wiederholen | Undo / Redo | Letzte Änderung zurücknehmen bzw. wieder herstellen |
| – | Letzte Aktionen | Recent actions | Was du in dieser Sitzung gemacht hast; ein Klick geht zu diesem Stand zurück (nicht das Rezept, das bleibt in der Datei) |

---

## 13. Visuelle Gestaltung

- **Ruhig, freundlich, modern.** Viel Weißraum, eine Akzentfarbe, abgerundete Ecken, klare Typografie (IBM Plex). Einzelheiten: [08-gestaltung.md](08-gestaltung.md).
- **Akzentfarbe wählbar (R18):** Standard ist Blau. Unter Einstellungen ▸ Aussehen gibt es Vorschläge und eine eigene Farbe. Alle Akzenttöne (Knöpfe, Markierungen, Auswahl) werden daraus abgeleitet, Schrift darauf hält WCAG AA (4,5 : 1). Rot, Gelb und Grün sind Hinweisfarben („geht nicht“, „braucht Hilfe“, „passt“); ähnelt die gewählte Farbe einer davon, erscheint ein Hinweis.
- **Modelle sehen aus wie gedruckt:** matte Kunststoff-Optik, weiche Umgebungsverdeckung (Ambient Occlusion), sanfter Schatten auf dem Druckbett, feine dunkle Kantenlinien.
- **Standardfarben der Körper:** freundliche, gut unterscheidbare Töne, auch für Farbenblinde geeignet.
- **Hell- und Dunkelmodus**, folgt dem System.
- **Animationen 150–250 ms** für Kamera, Panels und Griffe. Sie sind abschaltbar („Bewegung reduzieren“ des Systems wird respektiert).
- **Druckbett** mit Raster und Abmessung des gewählten Druckers. Der Ursprung liegt sichtbar in der Mitte.

---

## 14. Barrierefreiheit

- Vollständig per Tastatur bedienbar (Fokus sichtbar, Tab-Reihenfolge)
- UI-Skalierung 80–200 %; Mindest-Schriftgröße 12 px bei 100 % (Design-System, [08-gestaltung.md](08-gestaltung.md) §3), mit der Skalierung bis 200 % entsprechend größer
- Kontraste nach WCAG AA; Status nie nur über Farbe (immer auch Symbol oder Text)
- Screenreader-Beschriftungen für alle Bedienelemente (Qt Accessibility)

---

## 15. Beispielabläufe (Referenz für Tests)

Diese drei Abläufe sind **Abnahmeszenarien**. Sie müssen sich wie hier beschrieben durchklicken lassen.

### A) Schlüsselanhänger (Ziel: ≤ 10 min für Neulinge)
1. Startbildschirm → „Leer“. Das Druckbett des gewählten Druckers ist sichtbar.
2. Formen → Quader aufs Bett ziehen → `50` Tab `20` Tab `4` Enter.
3. Kontextleiste am Quader → „Alle senkrechten Kanten runden“ → `4`.
4. Formen → Text → auf die Oberseite klicken → `LENA` tippen. Der Text sitzt mittig. Höhe `1,5`, Schrift wählen.
5. Formen → Zylinder → „Als Loch“ → an den linken Rand ziehen. Die Abstandsmaße erscheinen: `5` mm vom Rand, Ø `5`.
6. Text-Körper auswählen → Farbe Rot.
7. Prüfen → Druckcheck: alles grün.
8. Export → „Im Slicer öffnen“. Der Slicer öffnet sich mit zwei Farben, als 3MF.

### B) Wandhalterung (Ziel: ≤ 20 min für Tinkercad-Umsteiger)
1. Skizze auf der Grundebene → L-Profil mit Rechteck-Werkzeug und Linien → Maße 60 × 40, Stärke 5.
2. Fläche ziehen → `30` mm.
3. Innenkante → Rundungsgriff → `6` mm (für Stabilität; Tooltip: „Innenrundungen machen Teile stabiler“).
4. Rückseite anklicken → „Loch“ → Bohrungs-Assistent: „Senkkopfschraube 4 mm (Holz)“. Senkung und Durchmesser kommen automatisch.
5. Muster → Reihe → 2 Löcher, Abstand `30`.
6. Druckcheck → Hinweis: „Für mehr Festigkeit auf die Seite legen.“ [Ausrichten]
7. Maße → `Breite` von 30 auf 40 ändern. Alles passt sich an, die Löcher bleiben mittig.

### C) Weihnachtsstern (Ziel: Spaß, ≤ 10 min)
1. Deko → Generatoren → Stern → Zacken `8`, Außen-Ø `70`, Innen-Ø `35`, Höhe `6`, „Spitzen zulaufend“ an.
2. Formen → Kugel in die Mitte, Ø `20` → Kombinieren → **Weich verschmelzen** → Weichheit per Regler.
3. Bausteine → Aufhänger-Öse → an eine Zacke ziehen. Sie rastet an der Spitze ein.
4. Deko → Gravieren → Text `2026`, auf die Kugel (gekrümmt).
5. Zweite Farbe für die Gravur → Export 3MF.
6. Rezept: Zacken von 8 auf 6 ändern. Alles wird neu berechnet, die Öse sitzt wieder an einer Spitze.

### D) Tinkercad-Fallen (Regressionstest, automatisiert)
Prüft die Zusagen aus Abschnitt 7.1–7.3. Läuft ab Phase 1 in der CI, die Schritte 4 und 5 ab Phase 2.
1. Quader 40 × 40 × 10 mm mit Eckenradius 5 mm → Breite am Griff auf 80 mm ziehen → **Ecken messen: weiterhin Kreisbögen R 5 mm** (keine Ellipsen).
2. Zylinder Ø 6 mm „Als Loch“ auf den Quader legen → **ist sofort ausgeschnitten, ohne Gruppieren**. Das Etikett zeigt „schneidet aus: Quader“.
3. Geister-Loch anklicken und um 10 mm verschieben → Ergebnis aktualisiert sich live. Ein Undo-Schritt.
4. Quaderhöhe auf 20 mm ändern → **das durchgehende Loch geht weiterhin ganz durch**.
5. Den kombinierten Körper an der rechten Seitenfläche um 20 mm breiter ziehen → **das Loch bleibt rund (Ø 6 mm)** und behält seinen Abstand zur linken Kante.
6. Export STL „Normal“ → **Abweichung der Lochkante vom idealen Kreis ≤ 0,01 mm** (automatisch gemessen).
7. Ändern ▸ Mehr ▸ Verzerren → Hinweis „Rundungen und Löcher werden oval …“ erscheint, bevor etwas passiert.
