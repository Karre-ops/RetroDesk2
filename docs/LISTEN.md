# Listen-Steuerelemente: TABELLE, BAUM, LEISTE (API 2.6)

Drei Standardklassen für alle Programme, in `RDLISTE.MOD` (`src/ctl/RDLISTE.C`). Das Modul ist verwerfbar und wird erst
geladen, wenn ein Programm eine der Klassen mit `CreateWindow` anlegt. Es liegt auf der Netzdiskette; fehlt es oder
reicht der Speicher nicht, liefert `CreateWindow` 0. Konstanten und Strukturen: `sdk/RD2.H`. Beispiel: `apps/test/LISTTEST.C`.
Die Symbole der Dateitypen kommen aus `RDSYMB.MOD` (Netzdiskette, Bilder in `src/ctl/SYMBOLE.TXT`), auf bunten Schirmen farbig.
Fehlt es, zeichnen die Listen nur Ordner, Blatt und Programm. Für RD2/32-Programme nicht erprobt (die Strukturen enthalten 16-Bit-Zeiger).

Meldungen kommen wie bei den anderen Steuerelementen als `M_COMMAND` (p1 = ID, p2 = `MAKELONG(HWND, N_*)`). Tasten, die ein
Element nicht braucht (Tab, Esc, F-Tasten, Alt+...), gehen als `M_KEY` an die Eltern, in Dialogen auch die Eingabetaste.

## TABELLE (`CL_TABELLE`)
Die Zeilen bleiben im Programm. Die Tabelle fragt nur die sichtbaren ab: `M_ZEILE` mit `TABZEILE FAR *`, das Programm trägt
`symbol` (`SYM_*`) und `text` ein, Spalten durch Tabulator getrennt. Davor und danach kommt `M_ZEILEN` (p2 = 1/0), damit
Speicherblöcke nur einmal gesperrt werden müssen. Während dieser Nachrichten die Tabelle nicht verändern.

```c
wt = CreateWindow(CL_TABELLE, "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | TAS_SYMBOL, x, y, b, h, hw, 3, inst);
static const TABSPALTE sp[2] = { { "Name", 0, 0, 0 }, { "Größe", 10, 24, TA_RECHTS } };
SendMessage(wt, TA_SPALTEN, 2, (DWORD)(const TABSPALTE FAR *)sp);
SendMessage(wt, TA_ANZAHL, n, 0);                 /* n Zeilen, Cursor auf Zeile 0 */
```

- Spalte 0 bekommt den Platz, der übrig bleibt; `ab` blendet eine Spalte aus, wenn die Tabelle schmaler ist.
- Auswahl: ein Bit je Zeile in der Tabelle (`TA_NEXTWAHL`, `TA_GETBITS`). Wer umordnet, holt die Bits vorher und setzt
  sie danach mit `TA_SETBITS`. `TAS_EINZELN`: nur eine Zeile wählbar.
- Meldungen: `N_SELECT`, `N_DBLCLK` (auch Eingabe), `N_RCLICK` (Ort: `C_GETPOS`), `N_KOPF` (Spalte: `TA_KOPF`), `N_FOKUS`,
  `N_ZIEHEN` (markierte Zeilen werden gezogen: jetzt `DragFiles` rufen). Ein Druck auf eine von mehreren markierten Zeilen hebt die
  Auswahl erst beim Loslassen auf.
- Ziel beim Ziehen: `M_ZIEHT` mit `TA_ZIEHT` weiterreichen, es liefert die Zeile unter dem Zeiger und rollt am Rand (`docs/ZIEHEN.md`).
- Symbole: `SYM_*` nennt `FileType(name, attr, 0, 0)` gleich für jede Datei. Eigene Symbole von RD2-Programmen lädt
  `TA_SYMBOL` (p1 = Platz 0 bis 63, p2 = Pfad der Programmdatei), in der Zeile heißen sie `SYM_EIGEN` + Platz. Danach `TA_NEU`.
  Laden liest die Datei, also erst nach dem Zeichnen und einzeln, wenn keine Nachricht wartet (Beispiel: `symnach()` in `RDDATEI.C`).
- Getippter Buchstabe: `M_SUCHE` an das Programm; wer 0 liefert, überlässt die Suche der Tabelle (langsam bei vielen Zeilen).
- Grenzen: 65534 Zeilen, 8 Spalten, 126 Zeichen je Zeile.

## BAUM (`CL_BAUM`)
Die Knoten stehen im Steuerelement (`BA_ADD` mit `BAUMKNOTEN`), höchstens 1200. Ihre Nummer ist der Platz in der Anzeige und
ändert sich beim Einhängen und Zuklappen: nicht aufheben. Aufgeklappt ist ein Knoten genau dann, wenn er Kinder hat.
- `N_AUF`: Knoten `BA_HIT` soll aufklappen. Das Programm hängt die Kinder ein oder setzt `BF_LEER` (kein Kästchen mehr).
- `N_ZU`: Die Kinder sind schon weg. Lag die Auswahl darunter, steht sie jetzt auf dem Knoten.
- `N_SELECT` Tastatur, `N_CLICKED` Maus, `N_ENTER`, `N_RCLICK`, `N_FOKUS`, `N_ZIEHEN` (Knoten `BA_HIT` wird gezogen;
  gewählt wird erst beim Loslassen der Maustaste, ein gezogener Knoten bleibt also ungewählt).
- Ziel beim Ziehen: `BA_ZIEHT`, wie `TA_ZIEHT`; nach einer Sekunde auf einem zugeklappten Ordner kommt `N_AUF`.
- Viele Änderungen zwischen `C_ZEICHNEN` 0 und 1. Vier Bits (`BF_NUTZER`) gehören dem Programm. Fenstertext = Überschrift.

## LEISTE (`CL_LEISTE`)
`LE_KNOEPFE` mit `LEISTENKNOPF` (ID, Symbol; Symbol 0 = Lücke). Ein Klick kommt als `M_COMMAND` mit der ID des Knopfs, also wie
der gleiche Menüpunkt. `LE_AKTIV` schaltet einen Knopf ab, `LE_HOEHE` liefert die passende Höhe. `C_SETTEXT` zeigt rechts
daneben ein Textfeld, ein Klick hinein meldet die ID der Leiste.

Test: `test/listen.sh`, dazu `test/rddatei.sh`.
