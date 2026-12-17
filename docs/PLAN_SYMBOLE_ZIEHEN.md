# Plan: Dateisymbole und Ziehen mit der Maus (Stufe 2b, vor Stufe 3)

**Umgesetzt am 17.12.2026.** Beides ist Teil von RD2 (API 2.6) und gilt für Schreibtisch und Dateimanager gleich. Dieser Text ist
der ursprüngliche Plan und bleibt als Begründung stehen, „heute“ meint den Stand davor. Wie es jetzt ist, steht in `docs/LISTEN.md`
(Symbole) und `docs/ZIEHEN.md` (Ziehen).

Anders als geplant: `RDZIEH.MOD` hat knapp 10 KB statt 3 und liegt auf der Netzdiskette. `RDBILD` gibt es nicht, deshalb ist es kein Ziel.
PAPIERK ist als Ziel dazugekommen. Zeichnet ein anderes Programm unter das wandernde Bild, kann ein Rest bleiben.

Offen: Feld für `Ziehen=` in den Optionen, Prüfung auf echter Hardware, `test/ziehen.sh` für ein Ziel, das beim Ziehen geschlossen wird.

## Ausgangslage
- Schreibtisch: zieht nur zwischen eigenen Fenstern (`SHELL.C`, `fallen()`), der Zeiger wird zur Hand. Programme zeigen ihr
  eigenes Symbol (`IconDrawFile`), alle anderen Dateien dasselbe Dokument. Die Listenansicht hat keine Symbole.
- Dateimanager: kein Ziehen, drei feste Symbole (Ordner, Programm, Datei), 16 x 12 bzw. 16 x 8 Punkte (CGA).
- `M_DROPFILES` steht in `RD2.H`, niemand benutzt es. `IconDrawFile` merkt sich nur 8 Symbole.

## Teil A: Symbole

**A1 Dateitypen an einer Stelle.** Die Tabelle Endung -> Programm steht heute in `SHELL.C` (`starten()`). Sie zieht nach
`RDKX.MOD` (dort sind 1,2 KB frei) und bekommt je Typ ein Symbol. Neue Funktion `FileType(name, FILETYP FAR *)`: Art, Symbol,
Programm. Eigene Zuordnungen in `RD2.INI [Dateitypen]`, z. B. `MOD=MUSIK.EXE`.

| Typ | Endungen |
|---|---|
| Text | TXT INI DOC NFO DIZ LOG |
| Bild | BMP PCX GIF JPG |
| Archiv | ZIP RDP |
| Klang | WAV IMF DRO |
| Hilfe, System | HLP / SYS MOD DRV COM-Treiber INF |
| DOS-Programm, Stapeldatei | EXE COM / BAT |
| übrige | Dokument wie heute |

**A2 Symbole zeichnen.** Neues Modul `RDSYMB.MOD` (verwerfbar, Netzdiskette) mit `FileIcon(dc, x, y, pfad, attr, groesse)`:
groß 32 x 32, klein 16 x 16, CGA 32 x 16 und 16 x 8. Fehlt das Modul, bleibt alles wie heute.
- Kleine Symbole: für die Typen und die RD2-Programme eigens gezeichnet, für fremde Programme halbiert.
- Farbig auf bunten Schirmen, sonst schwarz-weiß, wie bei den großen Symbolen.

**A3 Tempo.** Ein Programmsymbol kostet mehrere Diskettenzugriffe. Deshalb:
- Die Liste zeichnet sofort das allgemeine Programmsymbol. Die echten kommen einzeln nach, nur für sichtbare Zeilen und nur,
  wenn gerade keine Taste und keine Maus wartet.
- Merken im Speicher nach Pfad, Datum und Größe der Datei (64 kleine Symbole, 2 bis 8 KB), bei Speichermangel weniger.
- Auf Disketten nur mit Schalter (Menü Ansicht > „Programmsymbole von Diskette“), sonst läuft bei jedem Blättern das Laufwerk.
- Server: nur nach Endung, es wird nichts geladen.

**A4 Einbau.** `TABELLE` und `BAUM` bekommen neben `SYM_*` eigene Symbole über eine Nachricht `M_SYMBOL` an das Programm.
Danach Dateimanager, Symbolansicht und Listenansicht des Schreibtischs umstellen.

**Stand 17.12.2026:** Teil A ist umgesetzt. Abweichungen: `FileType` liefert direkt `SYM_*` und das Programm statt einer Struktur.
Statt `M_SYMBOL` gibt es `TA_SYMBOL`, die Tabelle hält die Bilder selbst. Die Listenansicht des Schreibtischs zeigt Typsymbole,
keine eigenen Programmsymbole (sonst liefe beim Zeichnen das Laufwerk).

## Teil B: Ziehen
Umgesetzt am 17.12.2026, der heutige Stand steht in `docs/ZIEHEN.md`.

**B1 RD2-Funktion.** `DragFiles(HWND quelle, HMEM dateien, WORD symbol)` in neuem Modul `RDZIEH.MOD` (verwerfbar, nur während des
Ziehens geladen, Systemdiskette). Der Block ist derselbe wie in der Zwischenablage (`CF_FILES`).
- Beginn nach 5 Punkten Weg. Esc oder rechte Taste bricht ab.
- RD2 fragt das Fenster unter dem Zeiger mit `M_ZIEHT`: nein, verschieben oder kopieren, dazu das Rechteck zum Hervorheben.
- Beim Loslassen bekommt das Ziel `M_DROPFILES`. Es arbeitet erst danach in seiner eigenen Schleife, nicht im Ziehen.
- Regeln wie heute: gleiches Laufwerk verschieben, sonst kopieren, Strg kopiert, Umschalt verschiebt. Server zählt als
  anderes Laufwerk, innerhalb des Servers wird verschoben.
- Aus dem Server heraus macht die Quelle die Arbeit, weil nur sie die Verbindung hat. Das Ziel nennt dann nur seinen Ordner.

**B2 Animation.** Drei Teile, jeder für sich abschaltbar:
1. Zeiger: wird zum kleinen Symbol mit Zeichen für verschieben, kopieren (+) und verboten. Das zeichnet der vorhandene
   Mauszeiger, flackert nicht und geht auch auf dem XT.
2. Umriss des Symbols bzw. mehrerer Symbole wandert mit, dazu die Zahl der Objekte. Das Ziel wird invertiert.
3. Ab 386 das Symbol selbst statt des Umrisses. Beim Abbruch gleitet es in etwa 0,2 s zurück.

`RD2.INI [System] Ziehen=0..3` legt die Stufe fest, ohne Eintrag wählt RD2 nach Rechner. Die Optionen bekommen später ein Feld.

**B3 Quellen und Ziele.**

| | Quelle | Ziel |
|---|---|---|
| Schreibtisch | Ordnerfenster | Ordnerfenster, Ordner darin, Laufwerk, neu: Müll |
| Dateimanager | Liste, Ordner im Baum | Liste, Ordner darin, Baum (klappt nach 1 s auf), Server |
| Programme | - | RDEDIT, RDBILD öffnen die Datei; RDZIP in Stufe 3 |

**B4 Liste.** `TABELLE`: Drücken auf eine markierte Zeile darf die Auswahl erst beim Loslassen aufheben. Neue Meldung
`N_ZIEHEN`. Am oberen und unteren Rand rollt die Liste beim Ziehen weiter.

## Reihenfolge
Jeder Schritt wird getestet und lokal committet.

1. A1 Dateitypen: Schreibtisch öffnet wie bisher, aber über `FileType`
2. A2 und A4 im Dateimanager, feste Typsymbole
3. A3 Programmsymbole mit Nachladen, Messung mit `rddatei_tempo.sh`
4. A4 Schreibtisch
5. B1 und B4: Ziehen im Dateimanager, Zeiger mit Symbol
6. Schreibtisch auf `DragFiles` umstellen, Ziehen zwischen beiden, Müll als Ziel
7. Server als Quelle und Ziel
8. B2 Umriss, Symbol, Zurückgleiten; danach RDEDIT und RDBILD

## Platz
- Systemdiskette: `RDZIEH.MOD` geschätzt 3 KB, `RDKX.MOD` +1 KB, `SHELL.EXE` wird kleiner. Die Grenze müsste um etwa 3 KB
  steigen, mit MS-DOS 5 blieben dann rund 4 KB frei.
- Netzdiskette: ohne `RDFTP.EXE` sind nach Stufe 4 etwa 10 KB frei. `RDSYMB.MOD` samt Bildern geschätzt 6 bis 8 KB. Zusammen
  mit `JOYSTICK.EXE` (13 KB) reicht das nicht, beim Zusammenführen muss etwas umziehen.
- Speicher: `RDUSER.MOD` und `RD2.EXE` sind voll, beide bleiben unverändert. Fest belegt wird nichts zusätzlich.

## Risiken
- Zeichnet ein anderes Programm unter Umriss oder Symbol (z. B. die Uhr), bleiben Reste. Ob man andere Programme dabei
  kurz anhält oder den Hintergrund neu holt, entscheidet ein Versuch in Schritt 5. Der Zeiger aus Teil 1 ist davon nicht betroffen.
- Halbierte Symbole fremder Programme können undeutlich sein. Dann bleibt dort das allgemeine Programmsymbol.
- Der Branch `Joystick` ändert ebenfalls `RD2.H`, `RD2API.H` und `mkpas.py`: Konflikte beim Zusammenführen sind klein, aber sicher.

## Tests
`test/symbole.sh` (VGA, EGA, CGA, Farbe, 512 KB, ohne RDSYMB.MOD), `test/ziehen.sh` (alle Paare aus B3, Esc, Strg, Umschalt, Maus
verlässt das Fenster, Ziel wird geschlossen). Dazu `desk2`, `desk3`, `rddatei`, `datkopie`, `kopie` und der Tempotest mit
315 Takten. Echter XT und echte Diskette: nur von Karsten.
