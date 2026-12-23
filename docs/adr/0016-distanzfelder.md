# ADR-0016: Weich verschmelzen über eigene Distanzfelder

- **Status:** angenommen
- **Datum:** 2026-12-22
- **Arbeitspaket:** AP-4.2 (S0)

## Kontext
Formen sollen weich ineinander fließen (UX §6). Dafür braucht es Distanzfelder aus Grundformen und Netzen und daraus wieder ein geschlossenes Netz.
Vorgabe: Kugel + Stern (Ablauf C) in unter 2 s, auch im Browser lauffähig (ADR-0014).

## Optionen
1. **Eigenes Feld, Netz über Manifold `LevelSet`.** Keine neue Abhängigkeit, wenig Code. Gemessen 6,3–7,4 s für Ablauf C, Ziel verfehlt.
2. **Eigenes Feld, eigene Extraktion**, Manifold baut und prüft den Körper. Keine neue Abhängigkeit, gemessen 1,6 s als ungeschliffener Prototyp,
   rund 250 Zeilen eigener Code.
3. **OpenVDB.** TBB ist Pflicht, das vcpkg-Paket bringt viele weitere Bibliotheken mit. Nicht gemessen.

## Entscheidung
1. Felder rechnet das Projekt selbst: Formeln für Grundformen, sonst nächstes Dreieck über einen Suchbaum und Vorzeichen über die Winding Number.
2. Geglättet wird mit der quadratischen Glättung; an einer rechtwinkligen Kante beginnt der Übergang genau im Abstand „Weichheit“.
3. **Option 2:** Das Netz entsteht durch eigenes Marching Tetrahedra auf demselben raumzentrierten Gitter wie bei `LevelSet`. Je Gitterkante zwischen innen und
   außen gibt es genau einen Eckpunkt; „0“ zählt als außen. So ist das Netz durch seine Bauart geschlossen, ohne nachträgliche Reparatur.
4. Manifold baut und prüft den Körper. Lehnt es ab, ist das ein Fehler, nie ein stiller Ersatzweg. `LevelSet` dient nur im Test als Vergleich.
5. **Zellgröße** `h = max(Größe/256, min(Weichheit/3, Düse/2))`, bei Weichheit 0 zählt nur die Düse; Vorschau `4·h`, „Feinheit“ multipliziert `h`. „Größe“ ist
   die längste Seite des Hüllquaders, der den Übergang schon enthält (ein Viertel der Weichheit je weiterem Körper); dazu kommen 1,5 Zellen Rand statt der
   zunächst geplanten `2·Weichheit`, denn weiter kann das Ergebnis nicht reichen.
6. **Grenzen:** 40 Millionen Feldwerte (160 MB) und 3 Millionen Dreiecke. Darüber wird gröber gerechnet und das gemeldet (`FieldBody::coarser`).

7. **Nachtrag (Teil b): Nur der Übergang kommt aus dem Feld.** Manifold kombiniert die Körper scharf; aus dem Feld entsteht nur der Körper, den die Weichheit
   dazugibt (vereinen) oder wegnimmt (abziehen, überlappen). Er taucht am Auslauf unter die Oberfläche ab, damit keine Krümel entstehen. Punkt 5 und die
   Grenzen gelten für das Gitter dieses Übergangs. Damit gelten die zwei folgenden Punkte zu Kanten und dünnen Stellen nur noch innerhalb des Übergangs.

## Konsequenzen
- Das Ergebnis hängt nicht von der Zahl der Kerne ab, TBB ist nicht nötig.
- Einzelheiten kleiner als eine Zelle gehen verloren, scharfe Kanten werden um bis zu eine Zelle abgeschnitten.
- Stellen dünner als eine Zelle (Sternspitzen) können kleine Löcher bekommen, bei `LevelSet` seltener. Das Netz bleibt geschlossen; Zahlen im Bericht.
- Das Netz hat mehr Dreiecke als bei `LevelSet`, weil Gitterpunkte nicht auf die Fläche gezogen werden (das kann mehrdeutige Stellen erzeugen).
- **Offen:** Messung von Ablauf C auf dem Referenzrechner (M1).
- Revisionskriterium: Ablauf C braucht auf dem Referenzrechner mehr als 2 s.

## Belege
[Spike-Bericht](../spikes/weich-verschmelzen.md)
