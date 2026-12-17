# Dateimanager RDDATEI.EXE (Branch Dateimanager)

Links Ordnerbaum, rechts Dateiliste, für Laufwerke und FTP-Server. Er hat am 17.12.2026 RDFTP.EXE ersetzt (RD > Dateimanager).
Die Ordnerfenster des Schreibtischs bleiben. Aussehen und Bedienung nach Karstens DOS-Explorer, neu geschrieben.

| Stufe | Inhalt | Stand |
|---|---|---|
| 1 | Baum, Liste, Sortieren, Auswahl, Öffnen, Zurück/Vorwärts, FTP verbinden und ansehen | fertig (16.12.2026) |
| 2 | Kopieren, Verschieben, Umbenennen, Löschen, FTP-Übertragung, Papierkorb mit Ordnern | fertig (17.12.2026) |
| 3 | Eigenschaften, Anzeigen, Bearbeiten, Suchen | fertig (17.12.2026) |
| 3 | Registerkarten | fertig (17.12.2026) |
| 3 | ZIP packen und entpacken | fertig (17.12.2026) |
| 4 | RDFTP entfernt, Menüpunkt, Hilfe (F1), Diskettensatz | fertig (17.12.2026) |
| 5 | Ziehen mit der Maus (`docs/ZIEHEN.md`) | fertig (17.12.2026) |

## Teile
- `apps/datei/RDDATEI.C`: Fenster, Daten, Befehle. Liste, Baum und Knopfleiste sind Steuerelemente von RD2 (`RDLISTE.MOD`, `docs/LISTEN.md`).
- `apps/datei/DATFTP.C` (DATFTP.MOD): FTP, nur während einer Verbindung geladen. Meldet über `M_FTP` (`DATEI.H`).
- `FileJob` (RD2, `docs/DATEIJOB.md`): alle Aktionen auf Laufwerken, samt Fragen, Fortschritt und Müll.
- `src/shell/SHELL.C`: Nachricht `RD2_START` (p1 = HMEM mit Pfad). Dateien öffnet die Shell, weil sie Zuordnung,
  Startart, Bedarf und DOS-Programme kennt.

## Bedienung
Tab wechselt Baum/Liste. Eingabe öffnet, Rücktaste eine Ebene höher, Alt+Links/Rechts zurück/vorwärts, Strg+L Ordner
eingeben, F5 neu lesen, Buchstabe springt. Umschalt+Pfeil oder Umschalt+Klick wählt einen Bereich, Leertaste oder
Strg+Klick einzeln, Strg+A alles. Klick auf den Spaltenkopf ordnet, noch einmal andersherum. Trenner mit der Maus ziehen.
Im Baum liest eine Pfeiltaste den Ordner erst nach einer halben Sekunde Ruhe, Diskette und Server nur mit Eingabe.

F3 zeigt die Datei an (Bilder und Archive mit ihrem Programm, alles andere in RDEDIT nur zum Lesen), F4 bearbeitet sie in
RDEDIT. Alt+Eingabe öffnet die Eigenschaften der Auswahl, im Baum auch die eines Laufwerks. Strg+F sucht ab dem gezeigten
Ordner; „Öffnen“ zeigt den Ordner des Treffers mit dem Cursor darauf. Eigenschaften und Suche sind RD2-Fenster (`FileJob` mit
`FJ_PROPS` und `FJ_FIND`, `docs/DATEIJOB.md`). Auf dem Server gibt es diese Befehle nicht. Test: `test/dateiplus.sh`.

Datei > „Packen (ZIP)...“ packt die Auswahl, „Entpacken...“ das Archiv unter dem Cursor; beide fragen nach dem Ziel und stehen auch
im Rechtsklickmenü (`FJ_ZIP`, `FJ_UNZIP`). Öffnen zeigt den Inhalt in RDZIP. Test: `test/datzip.sh`.

## Registerkarten
Strg+T öffnet den gezeigten Ordner in einer neuen Karte, Strg+Eingabe den Ordner unter dem Cursor, Strg+W schließt, Strg+Tab
oder Alt+1 bis 4 wechselt. Die Leiste (Steuerelement `REGISTER`) erscheint erst ab der zweiten Karte, mehr als vier gibt es nicht.
Jede Karte merkt sich Ordner, Cursor, Sortierung und Verlauf. Die Liste liegt nur einmal im Speicher und wird beim Wechsel neu
gelesen, jede Karte kostet also nur 1,2 KB. Alle Karten teilen sich eine FTP-Verbindung. Test: `test/karten.sh`.

## Symbole
Jede Datei zeigt ein Symbol nach ihrem Typ (`FileType`), RD2-Programme ihr eigenes, verkleinert. Diese kommen einzeln nach, sobald
keine Taste und keine Maus wartet, und nur für sichtbare Zeilen. Die Liste merkt sich 64 Stück. Auf Disketten erst mit
Ansicht > „Programmsymbole von Diskette“ (`RD2.INI [Dateimanager] DiskSymbole=1`), auf dem Server nie. Test: `test/symbole.sh`.

## Dateiaktionen
F7 neuer Ordner, „Neue Textdatei...“ (Menü Datei), F2 umbenennen, Entf in den Müll (Umschalt+Entf endgültig), Strg+X/C/V ausschneiden, kopieren, einfügen,
„Kopieren nach...“ und „Verschieben nach...“ fragen nach dem Ziel. Dasselbe steht im Rechtsklickmenü. Im Baum gelten die
Befehle für den gewählten Ordner. Die Zwischenablage benutzt das Format `CF_FILES` (`RD2.H`), andere Programme können mitmachen.
Ändert ein anderes Programm Dateien (Nachricht `RD2_DATEIEN`), liest der Dateimanager den gezeigten Ordner neu.

Mit der Maus: Auswahl oder einen Ordner im Baum ziehen, auf einen Ordner in der Liste, im Baum oder auf dem Schreibtisch, auch zum
Server und zurück, auf den Müll oder in RDEDIT und RDZIP. Regeln und Technik: `docs/ZIEHEN.md`, Test: `test/ziehen.sh`.

Mit dem Server geht alles genauso, auch mit ganzen Ordnern: laden, senden, verschieben, umbenennen, löschen, neuer Ordner.
Die Übertragung läuft im Hintergrund, die Statuszeile zeigt den Stand, Esc bricht ab.
- Laden schreibt nach `RD2FTP.$$$` und benennt erst nach vollständigem Empfang um. Verschieben löscht die Quelle erst danach.
- Lange Servernamen werden auf 8.3 gekürzt. Ein gekürzter Name ersetzt nie etwas, er bekommt eine Nummer (`EINSEHR1.TXT`).
- Vor dem Senden fragt das Modul den Server mit `SIZE`, ob es die Datei gibt. Kennt er `SIZE` nicht, kommt die Frage
  „Ersetzen?“ vorsichtshalber immer.
- Wird das Senden abgebrochen, löscht es die halbe Datei auf dem Server. Eine ersetzte alte Fassung ist dort dann weg.
- Der Server hat keinen Müll (Löschen ist endgültig) und kann nicht selbst kopieren, nur verschieben.

## Platz
RDDATEI.EXE, DATFTP.MOD, RDLISTE.MOD, RDSYMB.MOD, RDEIGEN.MOD, RDPACK.MOD und RDZIEH.MOD liegen auf der Netzdiskette (Diskette 3).
Damit das passt, sind RDUSB.SYS, RDUSB.EXE und CWSDPMI.EXE auf Diskette 5 gezogen; alle drei laufen ohnehin erst ab 386. Frei bleiben 14 KB.

## Grenzen
Ein FTP-Auftrag merkt sich bis 60000 Byte Namen; reicht das nicht oder ist ein Name zu lang, kommt am Ende ein Hinweis.
4000 Einträge bzw. 60000 Byte Namen je Ordner, danach Hinweis in der Statuszeile. Servernamen bis 47 Zeichen.

## Tempo
DOSBox, 620 Dateien, Befehlszeile `M Ordner`. 315 Takte/ms entsprechen ungefähr einem XT mit 4,77 MHz.

| | CGA, 315 | CGA, 1000 | VGA, 3000 |
|---|---|---|---|
| Ordner lesen | 1,8 s | 0,5 s | 0,2 s |
| Liste ganz zeichnen | 0,78 s | 0,22 s | 0,11 s |
| Cursor eine Zeile | 0,09 s | 0,03 s | 0,01 s |
| eine Zeile blättern (mit Symbolen nach Typ 0,55 s) | 0,50 s | 0,15 s | 0,07 s |
| dasselbe mit ScrollWindow | 1,24 s | 0,37 s | 0,25 s |

ScrollWindow ist langsam, weil RDGDI Schirm -> Schirm zeilenweise über einen Puffer kopiert; die Treiberfunktion `copy`
war bis zum 17.12.2026 in keinem Treiber vorhanden. Die Liste zeichnet deshalb nur die geänderten Zeichen. Seitdem kopieren
die 1-Bit-Treiber im Bildspeicher (Fenster verschieben, Rollen der `LIST`); für die TABELLE ist das noch nicht nachgemessen.

Test: `test/rddatei.sh` (A Tastatur und FTP mit 512 KB, B Maus und Shell, C Flackern mit gebremster CPU).

Tests: `test/rddatei.sh` (Anzeige), `test/datkopie.sh` (Dateiaktionen: A Diskette und FTP mit 512 KB, B Festplatte, Müll, Schreibtisch).
