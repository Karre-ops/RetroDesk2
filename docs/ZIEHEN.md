# Dateien mit der Maus ziehen: DragFiles, M_ZIEHT (API 2.6)

Eine Funktion für alle Programme, in `RDZIEH.MOD` (`src/ctl/RDZIEH.C`, Netzdiskette). RDCTL lädt das Modul nur für das Ziehen.
Fehlt es, liefert `DragFiles` 0 und `LastError` `RD_ERR_NOTFOUND`.

## Bedienung
- Nach 5 Punkten Weg mit gedrückter Taste geht es los. Loslassen legt ab, Esc oder die rechte Taste bricht ab.
- Gleiches Laufwerk verschiebt, sonst wird kopiert. Strg kopiert immer, Umschalt verschiebt immer. Der FTP-Server zählt als
  anderes Laufwerk, innerhalb des Servers wird verschoben (kopieren kann er nicht).
- Der Zeiger zeigt, was geschähe: Pfeil mit Blatt (verschieben), mit Plus (kopieren), durchgestrichener Kreis (geht nicht).
- Strg im selben Ordner legt eine Kopie unter neuem Namen an. Ein Ordner lässt sich nicht in sich selbst ziehen.
- Am Rand eines Fensters rollt die Liste, im Baum klappt ein Ordner nach einer Sekunde auf.

| | Quelle | Ziel |
|---|---|---|
| Schreibtisch | Ordnerfenster | Ordnerfenster, Ordner darin, `..`, Laufwerk, Laufwerksleiste, Müll |
| Dateimanager | Liste, Ordner im Baum | Liste, Ordner darin, Baum, Server |
| PAPIERK | - | Müll (fragt nach) |
| RDEDIT | - | öffnet die Datei |
| RDZIP | - | packt dazu, ohne Archiv öffnet es ein `.ZIP` |

## Animation
`RD2.INI [System] Ziehen=`: 0 nur Hand und Pfeil, 1 Zeiger mit Zeichen, 2 dazu der Umriss mit der Zahl der Objekte, 3 dazu das Symbol
selbst. Ohne Eintrag nach CPU: bis 80186 1, 286 2, ab 386 3. Ab Stufe 1 wird das Ziel umgekehrt dargestellt. Beim Abbruch gleitet das
Bild in Stufe 2 und 3 in etwa 0,2 s zurück.

## Quelle
```c
static ZIEHEN z;
z.groesse = sizeof z; z.liste = p;                /* "C:\\TEXTE\\" 0 "A.TXT" 0 "B.TXT" 0 0 */
z.attr = 0; z.symbol = 0;                         /* Attribute des ersten Namens; eigenes Symbol mit inst und symbol */
switch (a = DragFiles(hw, &z)) {
case FJ_COPY: case FJ_MOVE: case FJ_TRASH: ...    /* selbst ausführen, Ordner in z.ziel (FileJob) */
case ZI_UEBER: case 0: ...                        /* das Ziel macht es bzw. nichts */
}
```
Aufrufen bei `N_ZIEHEN` (TABELLE, BAUM) oder aus `M_MOUSEMOVE`. Die Funktion kehrt erst beim Loslassen zurück, solange laufen
Zeichnen, Zeitgeber und andere Programme weiter. Danach prüfen, ob das eigene Fenster noch da ist.

## Ziel
Das Hauptfenster unter dem Zeiger bekommt `M_ZIEHT` (p2 = `ZIEHEN FAR *`) und antwortet:
- `ZI_NEIN`: hierher nicht (auch `DefWindowProc`).
- `ZI_ZIEL`: Ordner in `ziel` eingetragen, die Quelle kopiert oder verschiebt. Der Normalfall.
- `ZI_SELBST`: Das Ziel arbeitet und bekommt beim Loslassen `M_DROPFILES` (p1 = Art, p2 = `HMEM` mit `FALLDATEN`, danach `MemFree`).
- `ZI_NIMMT`: wie `ZI_SELBST`, aber die Dateien verschwinden dabei (p1 = `FJ_TRASH`, Zeiger „verschieben“). So macht es das Fenster
  des Mülls. In Dialogen ist die Antwort der Rückgabewert der Dialogprozedur.
- `ZI_MUELL`: Die Quelle legt in den Müll, immer mit Nachfrage.

`fenster`, `x`, `y` nennen das Steuerelement und den Punkt darin. `feld` hebt ein Rechteck hervor. Wer rollen oder aufklappen will,
setzt `tu`. RD2 nimmt dann erst das Bild vom Schirm und schickt `M_ZIEHT` mit `phase` `ZP_TU`. Für TABELLE und BAUM erledigen das
`TA_ZIEHT` und `BA_ZIEHT`. Ob kopiert oder verschoben wird, entscheidet RD2, nicht das Ziel.

Steht in `liste` ein Ordner mit `/`, liegen die Dateien auf einem FTP-Server. Annehmen darf sie nur, wer `ZI_ZIEL` mit einem Ordner auf
einem Laufwerk antwortet, denn die Verbindung hat nur die Quelle. Umgekehrt antwortet der Dateimanager für seine Serverordner
fremden Programmen mit `ZI_SELBST` und sendet selbst.

## Technik
- `SendMessage` an ein Fenster eines anderen Programms stellt nur ein und liefert 0. Die Frage steht deshalb in einem gemeinsamen
  Block, `DispatchMessage` trägt die Antwort ein. Antwortet ein Programm nicht, geht das Ziehen weiter, dort lässt sich nichts ablegen.
- Ein unsichtbares Fenster über den ganzen Schirm hält die Maus fest, so gilt die Zeigerform überall.
- Stufe 3 in Farbe (4 und 8 Bit je Punkt): In bunte Bitmaps kann RDGDI nicht zeichnen. Das Symbol entsteht deshalb einmal auf dem
  Schirm, dort wo es gleich erscheint, auf Schwarz und auf Weiß. Gleiche Punkte sind deckend. Danach setzt das Modul die Punkte selbst zusammen.
- `CursorSet(CUR_BLOCK, hmem)` nimmt eine Zeigerform aus dem Speicher (66 Bytes wie `RT_CURSOR`), RD2 gibt den Block frei.
- Nachrichten ohne Fenster, die unterwegs kommen, stellt das Modul zurück (bis 8) und reiht sie danach wieder ein.
- Grenze: Zeichnet ein anderes Programm von sich aus unter das Bild (z. B. die Uhr), kann ein Rest stehen bleiben, wie beim
  Verschieben eines Fensters.

Test: `test/ziehen.sh`, dazu `test/desk3.sh`.
