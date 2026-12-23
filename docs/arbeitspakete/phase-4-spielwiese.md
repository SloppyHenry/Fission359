# Phase 4 – Spielwiese (Deko und Freiform)

**Ziel:** Das, was Fusion nicht kann: verspielte, organische Formen, Muster, Texte auf Rundungen, Reliefs aus Bildern und Generatoren, die in Sekunden etwas Schönes erzeugen. Alles bleibt im Rezept änderbar und lässt sich mit präzisen Teilen kombinieren.

**Meilenstein M4 (Demo):** Ablauf C „Weihnachtsstern“ aus dem [UX-Konzept](../02-ux-konzept.md#c-weihnachtsstern-ziel-spaß--10-min), inkl. nachträglicher Änderung der Zackenanzahl.

---

### AP-4.1 Freie Körper als vollwertige Körper
**Status:** erledigt (2026-12-23, PR #204 und #208); offen: Nachweis mit echten STL-Dateien · **Größe:** L · **Abhängigkeiten:** AP-1.7, AP-1.10
**Bauanleitung:** [anleitungen/AP-4.1.md](anleitungen/AP-4.1.md)

**Umfang:**
- Netz-Körper (Manifold) im Feature-Graph: Import (STL/3MF/OBJ), Transformieren, Booleans mit präzisen Körpern (automatische Tessellierung), Farbe, Export
- Netz-Reparatur beim Import (Löcher schließen, Normalen, Selbstüberschneidungen) mit Bericht
- Badge „frei geformt“ + Erklärung; ausgegraute Werkzeuge mit Begründung (siehe [UX §6](../02-ux-konzept.md#6-präzise-körper-und-freie-formen-ein-modell))
- Typischer Remix-Anwendungsfall: STL von Printables importieren, Loch hinzufügen, Namen gravieren

**Akzeptanzkriterien:**
- [ ] 20 reale STL-Dateien (inkl. kaputter) werden importiert, repariert oder verständlich abgelehnt (Teil c3: Katalog mit 20 selbst berechneten Dateien, davon 8 kaputt, geprüft; echte Modelle aus dem Netz noch nicht)
- [x] Boolean aus präzisem und freiem Körper funktioniert und ist im Rezept änderbar (Teil b2)

---

### AP-4.2 Weich verschmelzen („Knete“)
**Status:** erledigt (2026-12-23, PR #208); offen: Zeit auf dem Referenzrechner · **Größe:** XL · **Abhängigkeiten:** AP-4.1
**Bauanleitung:** [anleitungen/AP-4.2.md](anleitungen/AP-4.2.md)

> Beginnt mit einem Spike: SDF aus Netzen per eigenem BVH + Winding Number **vs.** OpenVDB. Entscheidung per ADR.
> Entschieden: eigener Weg, [ADR-0016](../adr/0016-distanzfelder.md).

**Umfang:**
- Smooth Union, Smooth Subtract, Smooth Intersect mit Regler „Weichheit“ (mm)
- Auflösung automatisch nach Größe, Weichheit und **Düsendurchmesser des Druckerprofils** (Ziel: keine sichtbaren Facetten im Druck), mit Regler „Feinheit“ unter ▸ Mehr; Vorschau grob, Ergebnis fein
- Präzise Eingänge werden über SDF verrechnet, Ergebnis ist frei
- Bonus: „Aufblasen/Schrumpfen“ (Offset im Feld), „Glätten“

**Akzeptanzkriterien:**
- [ ] Kugel + Stern (Ablauf C) verschmilzt in < 2 s in Normalqualität
- [x] Ergebnis ist immer wasserdicht und druckbar

**Vermerk (2026-12-23):**
- Schritt `smoothCombine`: weich vereinen, abziehen, überlappen mit Regler und Pfeil „Weichheit“, „Feinheit“ unter ▸ Mehr, grobe Vorschau beim Ziehen. Menü „Körper ▸ Kombinieren“, Palette „Kombinieren“, Befehlssuche.
- 600 zufällige Kombinationen sind wasserdicht. In 41 davon hängt die Zahl der Teile oder Durchgänge an dünnen Stellen von der Rechenfeinheit ab; dann steht ein Hinweis am Schritt.
- Weiter geltende Festlegungen: siehe Bauanleitung, „Festlegungen für Teil b und c“.
- Offen: die Zeit auf dem Referenzrechner messen; „Aufblasen/Schrumpfen“ und „Glätten“ als Werkzeug (Bonus).

---

### AP-4.3 Verformen
**Status:** erledigt (2026-12-23, PR #208) · **Größe:** M · **Abhängigkeiten:** AP-4.1
**Bauanleitung:** [anleitungen/AP-4.3.md](anleitungen/AP-4.3.md)

**Umfang:**
- Verdrehen (Twist), Biegen (Bend), Verjüngen (Taper), Wellen/Rauschen (Noise), Kugelig (Spherize)
- **Low-Poly** als bewusster Deko-Stil (Facetten-Anzahl wählbar). Das ist der einzige Weg zu sichtbaren Facetten ([UX §7.3](../02-ux-konzept.md#73-niedrige-auflösung))
- Griffe für Stärke und Achse; automatische Netzverfeinerung für glatte Ergebnisse
- Typische Nutzung: gedrehte Vase, gebogenes Namensschild

**Akzeptanzkriterien:**
- [x] Verdrehte Vase aus Polygon-Prisma in 3 Klicks

**Vermerk (2026-12-22):**
- Schritt `deform` mit acht Arten: Verdrehen, Biegen, Verjüngen, Wellen, Aufrauen, Kugelig, Low-Poly, Verzerren. Menü „Körper ▸ Verformen“, Palette „Deko“, Befehlssuche. Eingang präzise oder frei, Ergebnis immer frei.
- Die Verfeinerung (`geo/refine.h`) ist eigenständig und für AP-4.7d gedacht.
- Weiter geltende Festlegungen: siehe Bauanleitung, „Festlegungen aus dem Bau“.
- Offen: Biegerichtung und Biegestück haben nur Zahlenfelder, keinen eigenen Griff.

---

### AP-4.4 Text und Logos: Prägen und Gravieren
**Status:** teilweise (Teile a bis e erledigt 2026-12-23, f offen) · **Größe:** L · **Abhängigkeiten:** AP-1.5, AP-4.1
**Bauanleitung:** [anleitungen/AP-4.4.md](anleitungen/AP-4.4.md)

**Umfang:**
- Text auf Pfad und Kreisbogen (Skizze), Zeilen, Ausrichtung, Laufweite, Fett/Kursiv (je nach Schrift)
- **Prägen/Gravieren auf ebene Flächen präzise** (B-Rep), **auf gekrümmte Flächen** (Zylinder präzise via Abwicklung, beliebige Flächen über Netz-Projektion)
- Logos aus SVG ebenso
- Mitgelieferte freie Schriften (OFL) mit guter Druckbarkeit, darunter eine Schrift mit Stegen für Schablonen

**Akzeptanzkriterien:**
- [x] „2026“ auf einer Kugel graviert (Ablauf C) und auf einem Becher (Zylinder) präzise geprägt

**Abschlussvermerk Teile a bis e (2026-12-23):**
- Text-Layout als reine Rechnung (Zeilen, Ausrichtung, Laufweite, Zeilenabstand, Biegung, Pfad); Schritt `emboss` für ebene Flächen, Ergebnis bleibt präzise.
- Bedienung: Deko-Leiste und Körper ▸ Ändern, Wörter/Schrift/Ausrichtung im rechten Bereich, Griffe für Höhe, Größe, Lage und Drehung; durch die Fläche gezogen
  wechseln Prägen und Gravieren. Zu großer Text und zu tiefe Gravur bieten einen passenden Wert mit einem Klick.
- Weiter geltende Festlegungen: siehe Bauanleitung, „Festlegungen aus dem Bau“.
- Rundungen (Teil c): Außenseiten von Zylindern und Lochwände, der Text läuft herum und liegt glatt an; das Ergebnis bleibt präzise.
- Logos (Teil e): „Logo prägen“ hebt die gefüllten Flächen einer SVG-Datei an, auf ebenen Flächen und Zylindern; Größe = Breite, Seitenverhältnis fest. Was
  geschlossen wurde, sich kreuzt oder fehlt, steht als Hinweis am Schritt.
- Beliebige Flächen (Teil d): Kugel, Kegel, Freiform und freie Körper; der Körper wird dabei frei geformt. Verändert sich ein freier Körper unter dem Text, bittet der
  Schritt um Hilfe, statt den Text woanders aufzulegen.
- Offen: Teil f (weitere Schriften); Text auf einem Skizzen-Pfad hat noch keine Bedienung.

---

### AP-4.5 SVG-, DXF- und Bild-Import für Konturen (Ausstechformen)
**Status:** erledigt (Teile a–c 2026-12-04, Teil d 2026-12-23); offen: Vergleich mit potrace · **Größe:** M · **Abhängigkeiten:** AP-2.1
**Bauanleitung:** [anleitungen/AP-4.5.md](anleitungen/AP-4.5.md)

**Umfang:**
- SVG/DXF → Skizze (Kurven bleiben Kurven), Skalierung auf Zielmaß beim Import
- **Bild nachzeichnen** (Schwarz-Weiß-Zeichnung → Kontur): potrace (GPL-2.0-or-later, kompatibel zur Projektlizenz) einbinden oder eigene Implementierung (Schwellwert, Marching Squares, Kurvenglättung). Entscheidung nach Qualitätsvergleich
- **Ausstechform-Generator:** Kontur → Schneide (dünn, hoch) + Griffkante (breit, flach), Wandstärke aus dem Profil

**Akzeptanzkriterien:**
- [x] Kinderzeichnung (Foto) → Ausstechform in < 2 min

---

### AP-4.6 Relief und Lithophanie
**Status:** erledigt (2026-12-23, PR #207 und #208); offen: Foto-Vergleich der Vorschau mit einem Druck · **Größe:** M · **Abhängigkeiten:** AP-4.1
**Bauanleitung:** [anleitungen/AP-4.6.md](anleitungen/AP-4.6.md)

**Umfang:**
- Bild → Höhenkarte → Relief (eben); Lithophanie (eben, gebogen, Zylinder/Lampenschirm, Kugel) mit Min-/Max-Dicke, Rahmen, Vorschau „gegen Licht“
- Auf Flächen eines Körpers aufbringen (z. B. Relief auf Box-Deckel)

**Akzeptanzkriterien:**
- [ ] Lithophanie-Vorschau entspricht qualitativ dem Druck (Foto-Vergleich im Abschlussvermerk)

---

### AP-4.7 Muster und Oberflächenstrukturen
**Status:** in Arbeit (Teile a bis d erledigt 2026-12-22; e offen) · **Größe:** L · **Abhängigkeiten:** AP-4.1, AP-2.8
**Bauanleitung:** [anleitungen/AP-4.7.md](anleitungen/AP-4.7.md)

**Umfang:**
- Durchbruch-Muster in Flächen: **Voronoi**, **Waben**, Kreise, Rauten; Randabstand, Stegbreite (≥ Mindestwand)
- Oberflächenstrukturen (Displacement): **Rändel** (funktional für Griffe), Holz, Leder, Hammerschlag, Wellen; Tiefe und Skalierung
- Lattice/Gitterfüllung für leichte Teile (▸ Mehr)

**Akzeptanzkriterien:**
- [x] Voronoi-Deckel und Rändel-Drehknopf druckbar (Druckcheck grün)

---

### AP-4.8 Generatoren („Zauberformen“)
**Status:** in Arbeit (Teile a Gerüst, b Stern, c Zahnrad, d Box mit Deckel, e Vase, g Christbaumkugel, h Schneeflocke 2026-12-22; f geht im Baukasten „Namens- und Türschild“ auf, AP-5.8; i offen) · **Größe:** L · **Abhängigkeiten:** AP-2.9
**Bauanleitung:** [anleitungen/AP-4.8.md](anleitungen/AP-4.8.md)

**Umfang:**
- Generator = parametrisches Feature mit Konfigurator-Panel und Live-Vorschau-Galerie
- Erste Generatoren: **Stern**, **Schneeflocke** (zufällig mit Seed + symmetrisch), **Christbaumkugel** (mit Aufhänger, teilbar in zwei Hälften), **Vase** (Profilkurve + Drehung + Muster; Vasenmodus-tauglich), **Namensschild**, **Zahnrad** (Evolvente, Modul, Zähne; funktional!), **Kette/Glieder**, **Box mit Deckel**
- Würfeln-Knopf („Überrasch mich“) für Zufallsvarianten

**Akzeptanzkriterien:**
- [ ] Jeder Generator liefert druckbare Ergebnisse für den gesamten Parameterbereich (Property-Tests)

---

### AP-4.9 Kaleidoskop-Modus
**Status:** erledigt (2026-12-22; Teile a und b 2026-12-04, c bis e 2026-12-22) · **Größe:** M · **Abhängigkeiten:** AP-2.8, AP-2.1
**Bauanleitung:** [anleitungen/AP-4.9.md](anleitungen/AP-4.9.md)

**Umfang:**
- Radiale Symmetrie (n-fach, optional gespiegelt) als **Live-Modus**: Man zeichnet oder modelliert in einem Segment, alle anderen Segmente aktualisieren sich in Echtzeit
- Funktioniert in Skizzen (Schneeflocken, Mandalas) und mit Körpern

**Akzeptanzkriterien:**
- [ ] Eine eigene Schneeflocke in < 3 min von Hand

---

### AP-4.10 Freiform-Modellieren (Subdivision) *(optional)*
**Status:** zurückgestellt · **Größe:** XL · **Abhängigkeiten:** AP-4.1

**Umfang:**
- Subdivision-Modellieren (wie Fusion „Form“ / T-Splines, vereinfacht): Grundkörper, Flächen ziehen, Kanten schärfen, Symmetrie; OpenSubdiv für Auswertung
- Ergebnis als freier Körper; später ggf. Umwandlung in präzise Flächen (NURBS)

> Erst nach Nutzerfeedback zu Phase 4 entscheiden, ob das gebraucht wird oder ob „Weich verschmelzen“ und „Verformen“ ausreichen.


---

## Reihenfolge und Zerlegung (Stand 2026-12-03)
Alle Bauanleitungen `anleitungen/AP-4.1.md` bis `AP-4.9.md` sind in Teilpakete zerlegt (Abschnitt „Zerlegung“) und enthalten die Festlegungen zu den früheren Haltepunkten
(Abschnitt „Festlegungen“). Empfohlene Reihenfolge:
1. **AP-4.1** (Teile a–d): alles Weitere der Phase baut darauf auf.
2. Parallel möglich, sobald 4.1b steht: **AP-4.2 S0** (Spike), **AP-4.3a/b** (Verformer), **AP-4.6a**, **AP-4.5a–c** (ohne 4.1; nur AP-2.1), **AP-4.9a–c** (ohne 4.1; nur AP-2.8).
3. Danach **AP-4.2a–c**, **AP-4.3c/d**, **AP-4.4**, **AP-4.7** (c ohne Netze), **AP-4.5d**, **AP-4.6b–d**.
4. **AP-4.8** zuletzt (braucht AP-2.9, 4.3, 3.3, 4.4); Meilenstein M4 (Ablauf C) nach 4.1, 4.2, 4.3a, 4.4d und dem Stern-Generator.
Nie mehr als drei Bau-Sitzungen gleichzeitig; keine zwei an denselben Dateien (4.1b und 4.1c berühren verschiedene Schichten, 4.2a und 4.3a beide `src/geometry/mesh`: nacheinander).
