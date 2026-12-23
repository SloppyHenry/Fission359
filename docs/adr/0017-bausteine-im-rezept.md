# ADR-0017: Bausteine im Rezept

- **Status:** angenommen
- **Datum:** 2026-12-23
- **Arbeitspaket:** AP-5.3 (Teile a bis d)

## Kontext
Ein Baustein ist ein Fertigteil mit wenigen freigegebenen Maßen, das an einem Körper sitzt und ihm folgt (Aufhänger-Öse an einer
Sternspitze). Er soll sich nach dem Einfügen ganz ändern lassen (Regel 3) und nie von selbst an eine andere Stelle springen (Regel 6).

## Optionen
1. **Ein einziger Schritt mit eingebettetem Rezept.** · Kompakt. · Innen nicht frei änderbar, zweite Sorte Rezept, eigener Rechenweg.
2. **Eine Gruppe gewöhnlicher Schritte plus ein Schritt `dock`.** · Alles bleibt änderbar, kein neuer Rechenweg. · Das Rezept wird
   länger; Gruppen müssen es ordnen.

## Entscheidung
**Option 2.**
- **Einfügen** (`core::insertPart`) kopiert Schritte, Maße und Dateien des Bausteins mit neuen Ids und freien Namen, setzt `dock` dahinter
  und schließt mit einem normalen Kombinieren-Schritt (vereinen oder ausschneiden). Ohne Ziel entfallen beide: Der Baustein steht für sich.
  Alles zusammen ist ein Undo-Schritt.
- **Gruppen** (`Document::groups`): Id, Name, Schritt-Ids, Herkunft (Kennung und Fassung des Bausteins). Sie ordnen nur und ändern nie ein
  Ergebnis. Ein Schritt ist in höchstens einer Gruppe; eine Gruppe ohne Schritte verschwindet. Dateiformat 12.
- **`dock`** hat zwei Eingänge: den Baustein und den Zielkörper, der nur angesehen wird. Der Verweis (Fläche, Kante oder Spitze) folgt
  ADR-0003. Versatz (`away`, `along`, `across`) und Drehung (`turn`) sind eintippbar.
- **Lage:** Der Andockpunkt eines Bausteins ist sein Ursprung, +Z zeigt vom Ziel weg, +X läuft längs der Kante oder Spitze.
- **Spitzen** haben Namen aus der Form (`tip[i]`, Stern und Stern-Generator), keine Suche in der Geometrie. Spitze i ist die i-te Spitze,
  auch wenn sich die Zahl ändert. Gibt es sie nicht mehr: „braucht Hilfe“ mit „An die nächste Spitze setzen“, nie von selbst.
- **Freie Körper** haben keine Elemente, auf die man sicher verweisen kann (ADR-0015). Dort dockt nichts an; die Hinweiszeile sagt, warum.
- **Der Zielkörper bleibt, was er war:** Name, Farben, Sichtbarkeit und „als Loch“ gehen auf das Ergebnis über; das Loch ohne den Baustein
  schneidet dann nicht mehr daneben. Ein Loch, das schon schneidet, ist kein Andockziel.
- **`.fissionpart`** ist der Container von `.fission` mit `part.json`: Kennung, Fassung, Namen und Beschreibung je Sprache, freigegebene Maße
  mit Grenzen, Andockpunkte mit Startwerten, Verwendung (vereinen, ausschneiden, getrennt), Autor, Lizenz. Das Vorschaubild liegt als
  `preview.png` darin.

- **Spiel** (Ergänzung zu Teil c): Ein Maß mit `fit: "clearance"` startet mit dem Spiel des Druckerprofils statt mit einer festen Zahl. Es
  bleibt danach stehen, wie jedes Maß; ein anderes Druckerprofil ändert fertige Teile nicht von selbst.

- **Eigene Bausteine** (Ergänzung zu Teil d): Ein Baustein aus einem Körper ist ein eigenes kleines Dokument mit genau dessen Schritten und
  einem Verschiebe-/Drehschritt am Ende, der die gewählte Seite auf den Ursprung legt. Das Format bleibt Fassung 1; Lizenz und Autor
  dürfen leer sein.

## Konsequenzen
- Ein eingefügter Baustein hängt nicht mehr an seiner Datei: Eine neue Fassung ändert alte Projekte nicht.
- Mitgelieferte Bausteine schreibt der versteckte Test „write the parts of the library“; so sind sie nachvollziehbar und prüfbar.
- **Revisionskriterium:** Werden Bausteine mit mehr als etwa 30 Schritten üblich, wird das Rezept trotz Gruppen zu lang; dann Option 1 neu
  bewerten.
