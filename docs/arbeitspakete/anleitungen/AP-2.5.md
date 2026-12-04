# AP-2.5 Abrunden und Abschrägen

**Größe:** L · **Phasendatei:** AP-2.5

## Ziel
Kanten abrunden (konstanter Radius; variabler Radius unter „▸ Mehr“) und abschrägen (Abstand; Abstand + Winkel; zwei Abstände). Direkt in der
Ansicht: Über eine Kante fahren zeigt einen kleinen Viertelkreis-Griff; Ziehen rundet, mit ⌥ schrägt es ab. Tangential verbundene Kanten
werden mitgenommen; „alle Kanten einer Fläche“ und „alle senkrechten Kanten“ gehen mit einem Klick. Geht ein Radius nicht, nennt das Programm
den **größtmöglichen** und bietet ihn mit einem Klick an.

## Voraussetzungen
AP-2.10 a–c (Kanten-Verweise), AP-2.14 (Meldungen mit Zahlen; sonst die Meldung hier provisorisch und in 2.14 nachziehen).

## Vorher lesen
- `docs/02-ux-konzept.md` §2.2 (Kante → Viertelkreis-Griff, ⌥ = Abschrägen), §9 (Beispiel „Abrunden mit 5 mm geht hier nicht“), §15 A Schritt 3,
  B Schritt 3
- `docs/spikes/kernel-robustheit.md` (Abrunden: Fehlschlag sauber, Maximalradius per Intervallhalbierung), `tests/geometry/test_fillets.cpp`
- AP-2.10-Anleitung (Verweise auf Kanten)

## Haltepunkte
1. **Kontextleiste Ablauf A:** „Alle senkrechten Kanten runden“ an einem Quader. Empfehlung: Eintrag in der Kontextleiste bei gewähltem
   Körper, wenn er senkrechte Kanten hat. Bestätigen.
2. **Quader mit Eckenradius vs. Abrunden:** Beim Quader gibt es schon `cornerRadius` (senkrechte Kanten). Empfehlung: „Alle senkrechten
   Kanten runden“ auf einem frischen Quader setzt `cornerRadius` (einfacher, bleibt Grundform); auf anderen Körpern ein `fillet`-Schritt.

## Schritte
1. GAL: `NamedSolid fillet(const NamedSolid&, const std::vector<std::string>& edges, const FilletSpec&)` (`FilletSpec { radius; optional
   endRadius für variabel }`) und `chamfer(…, ChamferSpec { mode; d1; d2; angle })`. OCCT `BRepFilletAPI_MakeFillet`/`MakeChamfer`.
   Kantennamen → OCCT-Kanten über die Namensschicht (AP-2.10). Neue Flächen heißen `F<n>/fillet/round[<kantenname>]`.
   Fehlschlag → `GeometryErrorCode::filletTooLarge` (neu).
2. **Größtmöglicher Radius:** im Feature-Typ bei Fehlschlag Intervallhalbierung zwischen 0 und gewünschtem Radius (≤ 20 Versuche, im
   Hintergrund, abbrechbar), Ergebnis in `FeatureIssue::numbers["maxRadius"]` auf 0,1 mm abgerundet (sicher machbar), Aktion „Größtmöglichen
   Wert verwenden (3,1 mm)“. Cache: gleiche Eingabe → gleiches Maximum.
3. **Kettenauswahl:** GAL `std::vector<std::string> tangentChain(const NamedSolid&, edge)` (Nachbarkanten mit G1-Übergang), „Kanten einer
   Fläche“, „senkrechte Kanten“ (Richtung parallel zu Z in Körper-Koordinaten).
4. Feature-Typen `fillet`, `chamfer`: Eingang ein Körper, `refs["edges"]` (Kantenverweise), Werte `radius` bzw. `distance`/`angle`/`distance2`.
   Ergebnis: neuer Körper (wie `combine`: Eingang wird verbraucht, Ergebnis übernimmt Name/Farbe; Haltepunkt, wenn das anders gelöst werden
   soll – Muster aus ADR-0011 übernehmen).
5. Griff: Viertelkreis an der Kante beim Hover (Renderer, `HandleGraphics`), Ziehen = Radius (Bildschirm-Abstand senkrecht zur Kante),
   Tippen ersetzt Ziehen, ⌥ beim Ziehen = Abschrägen. Mehrere gewählte Kanten = ein Schritt. Regel 10.
6. Bestehender Schritt: Klick im Rezept → Griffe an allen seinen Kanten; Kanten hinzufügen/entfernen per ⇧-Klick.

## Stand 2026-11-04
Haltepunkte vom Maintainer bestätigt (Kontextleisten-Eintrag „Senkrechte Kanten abrunden“; frischer Quader setzt `cornerRadius`).
Gebaut:
- GAL: `GeometryKernel::blendEdges` (`BlendSpec`: Abrunden, Abschrägen mit einem oder zwei Abständen) und `tangentChain`; neuer `GeometryErrorCode::blendTooLarge` (landet als `kernelRejected` mit `subject` = Wert beim Schritt). OCCT in `src/geometry/occt/src/blends.cpp`. Neue Flächen heißen `F<n>/fillet/round[<Kantenname>]` bzw. `F<n>/chamfer/bevel[…]`, Eckflächen `…#corner<k>`; alte Flächen behalten ihre Namen.
- Schritt-Typen `fillet` (Wert `radius`) und `chamfer` (`distance`, unter „Mehr“ `distance2`) in `src/features/src/blend.cpp`: ein Körper, Kanten aus dem Verweis `edges`, Ergebnis wie `combine` (Name/Farbe des Körpers bleiben). Tangentiale Kanten nimmt OCCT selbst mit (`tangentChain` zeigt sie).
- **Größtmöglicher Wert:** bei Fehlschlag Intervallhalbierung (≤ 20 Versuche, abbrechbar), auf 0,1 mm abgerundet und gegengeprüft, als `numbers["maxValue"]` mit `given`, `where` (Kantenmitte) und `elements`. Die Meldung und der Knopf „Größtmöglichen Wert verwenden“ kommen aus AP-2.14; die Karte an der Stelle zeichnet `ProblemPlaceLayer.qml`.
- `DocumentModel::blendEdges`, `roundVerticalEdges`, `edgesOf` (Kette, Kanten einer Fläche, senkrechte Kanten); Menü „Körper“, Kontextleiste (gewählte Kanten: Abrunden/Abschrägen; Körper mit senkrechten Kanten: „Senkrechte Kanten abrunden“), Befehlssuche mit Synonymen, Rezeptsatz, Verlaufstext.
- Tests: `tests/unit/geometry/test_blends.cpp`, `tests/unit/features/test_blend.cpp`, `tests/unit/ui/test_blend_edges.cpp`.

Griff in der Ansicht (Stand Teil 1): Nach „Abrunden“/„Abschrägen“ sitzt am ersten Rand ein Viertelkreis-Griff, Ziehen ändert den Wert
(Werkzeug „Größe“ wird gewählt). Dazu der **Hover-Griff** (`EdgeGripLayer.qml`): bei Filter „Kante“ erscheint über der Kante unter dem
Zeiger ein Viertelkreis-Knopf (bleibt 0,7 s); Klick rundet die Kante ab, ⌥-Klick schrägt sie ab, danach zieht man am Griff des Schritts.

## Stand 2026-11-30 (Teil 2)
Gebaut:
- **20 Fälle** über `GeometryKernel::blendEdges` in `tests/unit/geometry/test_blend_cases.cpp`: B1–B8 aus dem Spike (AP-0.5 hat in dieser
  Gruppe nur acht) und B9–B20 als weitere typische Fälle (Rand von Zylinder und Loch, Fuß eines Zapfens, Innenkanten einer Tasche, zwei
  Abstände, zweite Rundung, sehr kleiner und großer Radius).
- **Namens-Szenarien** mit den echten Schritten in `tests/unit/naming/test_blend_scenarios.cpp` (Maße, Verschieben, Drehen, Schritt davor,
  zerschnittene und weggeschnittene Kante → „braucht Hilfe“, Zufallsfolge), geprüft gegen die Geometrie. `markFace` bleibt nur als
  Stellvertreter für Verweise auf Flächen.
- **Fase mit Winkel:** Wert `angle` (Grad, unter „Mehr“, 0 = ungenutzt), `BlendSpec::angle`, `AddDA`. Der Abstand und der Winkel gelten an
  derselben Fläche wie bei zwei Abständen. Winkel außerhalb [0, 90) oder zusammen mit `distance2` > 0 ist ein Fehler mit eigener Meldung
  (nichts wird still weggelassen). Ältere Dateien ohne den Wert rechnen wie zuvor.
- **Maximum gemerkt:** je Schritt-Typ die letzten acht Antworten (Körper, Kanten, `distance2`, `angle`); eine neue zu große Eingabe fragt
  den Kernel nur noch einmal.
- **Kanten ändern:** Schritt im Rezept gewählt, ⇧-Klick (oder Strg/⌘-Klick) auf eine Kante nimmt sie dazu, auf den Streifen einer Rundung
  oder eine Kante daneben nimmt sie heraus (`DocumentModel::editBlendEdges`, Rezept-/Verlaufstext `editEdges`, ein Undo-Schritt). Die
  letzte Kante bleibt. Nicht beim Messen, beim Neu-Wählen und in der Skizze. Klicks, die nichts mit dem Schritt zu tun haben, wählen wie
  sonst.
- **Anker folgt:** Der Griff steht an der ersten Kante, wie sie jetzt ist (`FeatureState::refs`); `anchorX…anchorDz` bleiben unverändert in
  der Datei und gelten nur als Rückfall.
- Fenster-Test `app_fillet_edit_edges` (neue Simulations-Aktionen `clickmm:` / `shiftclickmm:`); er läuft erst in der CI.

Offen:
- Fenster-Test des Hover-Knopfs.
- Setzt sich eine Rundung entlang tangentialer Nachbarkanten fort, heißen die dortigen Streifen nicht nach einer Kante des Schritts
  (`…#corner<k>`); ein ⇧-Klick auf sie nimmt nichts heraus (nur der Streifen der gewählten Kante tut das).
- ⇧-Klick tut nichts, solange der Schritt „braucht Hilfe“ meldet (dann zuerst „Neu wählen“).
- Ausgrauen mit Erklärung für freie Körper (UX §6) gibt es erst mit den freien Körpern.

## Tests
- Golden: Quader 20³, eine Kante R 2 → Volumen = 8000 − (4 − π)·20 (Formel für Viertelkreis-Streifen), Flächen +1; vier senkrechte Kanten;
  Kette tangentialer Kanten; Abschrägung 1 mm (Volumen − 0,5·20).
- **20 typische Fälle aus AP-0.5** (`test_fillets.cpp`) über die GAL: stabil (Akzeptanzkriterium 2).
- Zu großer Radius → Fehler mit `maxRadius`; Aktion setzt ihn, Ergebnis gültig (Akzeptanzkriterium 1).
- Naming: Quader höher → Rundung bleibt an derselben Kante (AP-2.10-Suite).

## Abnahme
So probierst du es aus: Quader; über eine Kante fahren → Viertelkreis; ziehen → Rundung, `4` tippen. ⌥ ziehen → Fase. Kante 50 mm runden →
Meldung mit „Größtmöglichen Wert verwenden“.

## Nicht tun
Keine Rundung auf freien Körpern (UX §6: ausgegraut mit Erklärung „Runde die Kante vor dem Verschmelzen ab“).

## Folgearbeit aus AP-2.10: Namens-Szenarien nachziehen
Sobald Abrunden Verweise nutzt (`FeatureDraft::refs`, `ExecuteInput::refs`), gehören seine Szenarien in die Produkt-Suite
`tests/unit/naming/` (Vorbild: `test_scenarios.cpp`, die Szenarien des Prototyps in `tests/naming/test_scenarios.cpp` und `test_evil.cpp`
mit denselben Erwartungen) und in die Zufallsprobe (`test_random.cpp`). Der Test-Schritt `markFace` (`refs_support.h`) wird dabei durch den
echten Schritt ersetzt. Ein Schritt ohne Namens-Vertrag (alle erzeugten Flächen benennen, `ElementHistory` liefern) wird nicht aufgenommen.

## Stand Teil 3 (2026-12-03): variabler Radius
- `BlendSpec::endSize` (0 = gleichbleibend): `BRepFilletAPI_MakeFillet::Add(R1, R2, Kante)`, der Radius ändert sich gleichmäßig vom Anfang zum Ende jeder Kante
  (Anfang = Richtung der Kante im Körper). Nur für Rundungen; mit Abschrägen ist es ein Eingabefehler (`invalidInput`).
- Schritt `fillet`: Wert `endRadius` (unter „Mehr“, Standard 0 = ein Radius). Ältere Dateien ohne den Wert rechnen wie zuvor. Negativ → „außerhalb des Bereichs“ mit eigener Meldung.
  Die Suche nach dem größtmöglichen Wert skaliert beide Radien im selben Verhältnis (`maxValue` ist der Anfangsradius); der gemerkte Wert gilt je End-Radius.
- Tests: Golden (Würfel, Kante 20 mm, Radius 1 → 4: Volumen = 8000 − (1 − π/4)·L·(a² + ab + b²)/3, Toleranz 0,5 %), gleiche Enden = konstant, Abschrägen mit End-Radius
  abgelehnt, Schritt mit Verweis: Rundung bleibt an der Kante, wenn der Körper wächst; negativer Wert.
- **Noch offen:** Griff für den End-Radius in der Ansicht (heute nur das Zahlenfeld unter „Mehr“).

## Stand Teil 4 (2026-12-03): Ziehen aus dem Hover-Knopf
- Knopf drücken und mehr als 5 Pixel ziehen: der Schritt wird angelegt (wie beim Klick, ⌥ = Abschrägen) und der Zug geht ohne Loslassen am Griff des neuen Schritts weiter
  (`HandleLayer.beginExternalDrag/moveExternalDrag/endExternalDrag`, derselbe Griff-Zug samt Wertblase und Tippen statt Ziehen). Der Knopf bleibt, solange er gehalten wird
  (`engaged`), und wartet auf den Griff des neuen Schritts (`handlesChanged`). Ohne Ziehen bleibt ein Klick ein Klick.
- **Zwei Undo-Schritte:** Anlegen („Kante abgerundet“) und das Ändern des Werts durch den Zug sind zwei Einträge im Verlauf; ein Rückgängig nimmt zuerst den Zug zurück. Eine gemeinsame Transaktion
  wäre ein Umbau von `DocumentModel::blendEdges` und `beginChange`; bei Bedarf eigenes Paket.
- Test-Steuerung: neue Aktionen `filter:edge`, `hovermm:x,y,z` und `knob:dx,dy,schritte` in `--simulate`; Fenster-Test `app_edge_grip_drag` (läuft erst in der CI): Zeiger auf der linken oberen
  Kante, Knopf ziehen, Radius größer als 3.
