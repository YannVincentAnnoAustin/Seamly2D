# Macro, backen, frei modellieren, Schnitt-Mappe: Konzept

Stand 21.12.2026, abgestimmt mit Yann im Projekt-Thread „Neues Bedienkonzept für Schnittentwurf“.
Baut auf dem Teil „freie Punkte nach dem Backen“ auf (`2026-12-20-free-points-after-bake-design.md`,
Branch `claude/project-thread-k74p7p`).

## Warum

Yann ist Designer, kein Konstrukteur am Bildschirm. Er will nicht mehr Punkt für Punkt konstruieren. Sein Ablauf:

1. Grundschnitt per **Macro** einfügen (seine parametrischen Grundschnitte, eigener Maßsatz).
2. Der Block kommt **schon gebacken**: keine Formeln, keine Abhängigkeiten mehr.
3. **Frei modellieren** mit Werkzeugen wie am Tisch: Abnäher verlegen, Mehrweite auf- und zudrehen, Teile raustracen.
4. Jeder Entwurfsblock ist ein **Schritt**. Die Schritte gehen als **Schnitt-Mappe** zu Illustrator, eine Zeichenfläche
   pro Schritt, mit farbig gefüllter Drehfläche und Scherenlinie.

Nach dem Macro braucht er keine Formeln und Maße mehr: „ab dann wird nur noch modifiziert, und das funktioniert eh
nur per visuelles Ändern des Schnittes mit Hand.“

## Ziele

### 1. Macro-Fenster
- Neues Fenster „Macro“ (Menü und Werkzeugleiste). Links stehen die Grundschnitte aus einem festen Ordner, einstellbar
  in den Einstellungen. Vorschlag: `…/Techpack/Seamly_Grundschnitte`.
- Rechts stehen die Werte, mit denen gerechnet wird. Yanns Grundschnitte haben keine eigenen Inkremente; ihre
  Variablen (Maße und Konstruktionsmaße wie `@Konstr_…` mit den Zugaben) stehen in der Maßdatei. Das Fenster zeigt
  deshalb die Werte des gewählten Maßsatzes und, falls ein Grundschnitt Inkremente hat, auch diese. Yann kann Werte
  vor dem Einfügen ändern. Weder die Grundschnitt-Datei noch die Maßdatei werden dabei verändert.
- Maßsatz: einen vorhandenen auswählen oder eine .smis/.vit-Datei hochladen (über einen Dateidialog). **Ohne Auswahl
  gilt der Maßsatz, mit dem der Grundschnitt schon verknüpft ist** (bei der Bluse `DA_Gr38_PK7_0,7.smis`, also
  Größe 38). Eine eigene Größe-38-Datei im Programm gibt es nicht. Fehlt die verknüpfte Datei, fragt das Fenster nach
  einem Maßsatz.
- „Einfügen“ rechnet den Grundschnitt mit diesem Maßsatz und diesen Variablen aus und legt in der offenen Datei einen
  **neuen Entwurfsblock** an. Der Block ist sofort gebacken und frei (siehe 2). Die Maßdatei der offenen Datei wird
  dabei nicht geändert. So passen mehrere Blöcke mit verschiedenen Maßsätzen in eine Datei.
- Hat der Grundschnitt Schnittteile, kommen sie mit, bezogen auf die neuen freien Objekte.

### 2. Backen = alles frei
- Nach dem Backen (und nach dem Macro) besteht der Block nur aus freien Objekten:
  - Punkte werden `single`-Punkte mit x/y. Id, Name und Beschriftung bleiben gleich.
  - Linien, die ein Werkzeug gezeichnet hat, werden eigene Linienobjekte zwischen den freien Punkten.
  - Kurven werden Splines mit freien End- und Knotenpunkten und Zahlenwerten für Winkel und Länge.
  - Bögen behalten Mittelpunkt (frei), Radius und Winkel als Zahlen.
  - Ergebnisse von Drehen, Verschieben und Spiegeln werden selbstständige Kopien.
- Hilfslinien bleiben zunächst sichtbar. Yann kann sie ausblenden oder löschen, weil nichts mehr an ihnen hängt.
- Ein Rückgängig-Schritt macht das ganze Backen rückgängig.
- Das „Backen“ von heute (Formeln durch Zahlen ersetzen) bleibt als erster Teil davon erhalten. „Unabhängig machen“
  für einzelne Punkte (Teil vom 20.12.) bleibt auch.

### 3. Werkzeug „Schneiden und Drehen“ (Abnäher verlegen, Mehrweite auf- und zudrehen)
Ablauf beim Abnäher verlegen (Drehpunktmethode, so wie Yann es von Hand macht):
1. Werkzeug wählen.
2. Drehpunkt anklicken, zum Beispiel die Abnäherspitze.
3. Die Stelle an der Kante anklicken, an der aufgeschnitten wird, zum Beispiel Äe. Das Programm zieht die Schnittlinie
   von dort zum Drehpunkt. Liegt die Stelle auf einer Kurve, wird die Kurve dort in zwei Kurven geteilt.
4. Den Teil anklicken, der sich drehen soll. Das Programm findet die Fläche zwischen der Schnittlinie und dem nächsten
   Schenkel bzw. der nächsten Schnittlinie.
5. Drehen:
   - Standard bei einem Abnäher: Ein Klick schließt den alten Abnäher ganz.
   - Mit der Maus ziehen dreht frei. Bei „genau zu“ rastet es kurz ein, mit ⌥ ohne Einrasten.
   - Wert eintippen: in cm Öffnung oder in Prozent vom alten Abnäher.
   - **Überdrehen ist erlaubt** (mehr als 100 %, Kanten überlappen). Es gibt keine Warnung.
- Mehrweite auf- und zudrehen ist dasselbe Werkzeug ohne alten Abnäher. Man schneidet, wählt den Drehpunkt und dreht
  um einen Betrag in cm oder Grad auf oder zu.
- Gedreht werden die freien Punkte der Fläche. Kurven-Winkel drehen mit.
- Jede Drehung wird für die Mappe gemerkt (siehe 6).

### 4. Raustracen im Entwurf
- In eine geschlossene Fläche klicken oder ihre Kanten der Reihe nach anklicken. Das Programm legt eine freie Kopie der
  Umrisslinie daneben in den Entwurf. Das Original bleibt.
- Die Kopie lässt sich sofort weiter modellieren. Per Rechtsklick „Als Schnittteil anlegen“ wird sie zum Schnittteil.
- Das ist Yanns zweiter Weg zum Abnäher verlegen, „wenn es an mancher Stelle besser funktioniert“.

### 5. Schritte
- Jeder Entwurfsblock ist ein Schritt. Links gibt es eine schlichte Liste „Schritte“ mit Nummer und Name. Klick zeigt
  den Block. Umbenennen, Reihenfolge ändern, duplizieren und löschen gehen in der Liste. In Seamly gibt es keine
  Farben und keine Mappen-Formatierung.
- Schalter „Neuen Schritt automatisch anlegen“, **standardmäßig aus**. Aus: „Schneiden und Drehen“ arbeitet im offenen
  Block, Yann legt neue Schritte selbst an. An: Vor dem Drehen wird der Block kopiert und die Drehung in der Kopie
  gemacht.
- Die Reihenfolge der Schritte ist die Reihenfolge der Entwurfsblöcke in der Datei.

### 6. Schnitt-Mappe an Illustrator
- Beim Senden an Illustrator gibt es die Wahl „Schnitt-Mappe“: eine Zeichenfläche pro Schritt (Block), in der
  Reihenfolge der Schritte. Das Verteilen der Zeichenflächen wie beim heutigen Senden.
- Auf jeder Seite (Vorbild: Entwurf https://claude.ai/artifact/EsTKJgQUsbU6yZdsgwFFzB, von Yann für gut befunden):
  - Schnitt nach dem Schritt schwarz,
  - gedrehte Fläche gelb gefüllt,
  - Schnittlinie rot gestrichelt mit Scherensymbol,
  - alte Lage grau gestrichelt,
  - Drehpfeil und Drehpunkt,
  - Titel „Schritt N“ und der Name des Blocks.
- Jedes Element liegt auf einer eigenen Ebene, damit Yann in Illustrator nachbessern kann. Feinheiten macht er selbst.
- Zusätzlich kann Yann von Hand markieren, ohne zu drehen: Rechtsklick auf eine Fläche „Für Mappe einfärben“, auf
  eine Linie „Als Scherenlinie markieren“.

## Nicht-Ziele
- Kein Rückweg vom gebackenen Block zu Formeln. Wer zurück will, nimmt Rückgängig oder den Grundschnitt neu aus dem
  Macro.
- Kein neuer Pfad- oder Formtyp wie in Illustrator (Weg B, abgelehnt).
- Keine Farben und keine Mappen-Formatierung in Seamly selbst.
- Kein Bearbeiten der Grundschnitt-Dateien im Macro-Fenster.

## Anti-Ziele (das wäre ein Fehlschlag, auch wenn es technisch läuft)
- Eine bestehende Datei lädt anders oder geht kaputt.
- Neue Dateien öffnen sich nicht mehr im Original-Seamly 2026.12.14.
- Ein Grundschnitt in `Seamly_Grundschnitte` wird durch das Macro verändert.
- Nach dem Backen hängt noch etwas an etwas anderem, sodass ein Ziehen oder Drehen andere Teile mitnimmt.

## Rahmen
- **Kein neues Dateiformat.** Alles nutzt vorhandene Bausteine: `single`-Punkte, Linien, Splines, Bögen, Gruppen,
  Entwurfsblöcke. Mappen-Angaben (Drehfläche, Schnittlinie, alte Lage, Drehpunkt) werden als **benannte Gruppen** im
  Block gespeichert, zum Beispiel „Mappe: Drehfläche“ oder „Mappe: Schere“. Die alte Lage wird als eigene Linien
  gespeichert, die in Seamly ausgeblendet sind.
- macOS, Apple-Chip. Tasten: ⌥ = `Qt::AltModifier`, ⌘ = `Qt::ControlModifier`.
- Alle Teile kommen zusammen in einem macOS-Build über GitHub Actions, mit Download-Link.
- Alle neuen Texte auf Deutsch (`share/translations/seamly2d_de_DE.ts`).

## Wege (gewählt: A)
- **A, gewählt:** Mit vorhandenen Seamly-Bausteinen bauen. Dateien bleiben überall ladbar, das Risiko ist gering.
  Kurven werden beim Schneiden geteilt.
- **B:** Neue freie Form mit Ankerpunkten wie in Illustrator. Fühlt sich am meisten wie Illustrator an, ist aber viel
  mehr Arbeit, braucht ein neues Dateiformat und öffnet sich nur im eigenen Seamly. Abgelehnt.
- **C:** Seamlys Drehwerkzeug nutzen. Das erzeugt abhängige Kopien und widerspricht damit dem Ziel. Abgelehnt.

## Reihenfolge (ein gemeinsamer Build am Ende)
1. Backen = alles frei (Grundlage für alles andere).
2. Schneiden und Drehen, mit Mappen-Gruppen.
3. Schrittliste und Schalter.
4. Schnitt-Mappe an Illustrator.
5. Raustracen und „Als Schnittteil anlegen“.
6. Macro-Fenster.

Yann möchte **einen Build am Ende** statt einem pro Teil (21.12., 13:22), weil Bauen und Herunterladen lange dauern.
Gebaut wird trotzdem in dieser Reihenfolge, jeder Teil mit eigenen Tests. Yann kann die Reihenfolge ändern. Das Macro steht hinten, weil es auf „alles frei“ aufbaut und bis dahin der heutige
Ablauf (Grundschnitt öffnen, Block duplizieren, backen) dasselbe Ergebnis gibt.

## Meine Entscheidungen (von Yann zu prüfen)
- Fester Ordner für Grundschnitte, einstellbar, Vorschlag `Seamly_Grundschnitte`.
- Bögen bleiben Bögen (Mittelpunkt frei, Zahlenwerte) und werden nicht in Splines umgewandelt.
- Hilfslinien bleiben nach dem Backen sichtbar, bis Yann sie ausblendet oder löscht.
- Mappen-Elemente auf eigenen Illustrator-Ebenen.
- Die Reihenfolge der Teile wie oben.

## Dem Bauenden überlassen
- Wie die Fläche in Schritt 4 von „Schneiden und Drehen“ gefunden wird (geschlossener Umriss aus Linien und Kurven
  des Blocks, Seite der Schnittlinie).
- Wie ein Grundschnitt aus einer anderen Datei mit anderem Maßsatz ausgerechnet wird. Zum Beispiel: die Datei im
  Hintergrund mit dem gewählten Maßsatz laden, backen, frei machen und den Block mit neuen Ids übernehmen.
- Genaue Texte, Symbole und Tastenkürzel.
