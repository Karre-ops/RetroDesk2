# Dateimanager RDDATEI.EXE (Branch Dateimanager)

Links Ordnerbaum, rechts Dateiliste, für Laufwerke und FTP-Server. Ersetzt am Ende RDFTP.EXE (RD > Dateimanager).
Die Ordnerfenster des Schreibtischs bleiben. Aussehen und Bedienung nach Karstens DOS-Explorer, neu geschrieben.

| Stufe | Inhalt | Stand |
|---|---|---|
| 1 | Baum, Liste, Sortieren, Auswahl, Öffnen, Zurück/Vorwärts, FTP verbinden und ansehen | fertig (16.12.2026) |
| 2 | Kopieren, Verschieben, Umbenennen, Löschen, FTP-Übertragung, Papierkorb mit Ordnern | offen |
| 3 | ZIP, Bearbeiten, Anzeigen, Suchen, Eigenschaften, Register | offen |
| 4 | RDFTP entfernen, Menüpunkt umstellen, Hilfe, voller Testlauf | offen |

## Teile
- `apps/datei/RDDATEI.C`: Fenster, Daten, Befehle. Liste, Baum und Knopfleiste sind Steuerelemente von RD2 (`RDLISTE.MOD`, `docs/LISTEN.md`).
- `apps/datei/DATFTP.C` (DATFTP.MOD): FTP, nur während einer Verbindung geladen. Meldet über `M_FTP` (`DATEI.H`).
- `src/shell/SHELL.C`: Nachricht `RD2_START` (p1 = HMEM mit Pfad). Dateien öffnet die Shell, weil sie Zuordnung,
  Startart, Bedarf und DOS-Programme kennt.

## Bedienung
Tab wechselt Baum/Liste. Eingabe öffnet, Rücktaste eine Ebene höher, Alt+Links/Rechts zurück/vorwärts, Strg+L Ordner
eingeben, F5 neu lesen, Buchstabe springt. Umschalt+Pfeil oder Umschalt+Klick wählt einen Bereich, Leertaste oder
Strg+Klick einzeln, Strg+A alles. Klick auf den Spaltenkopf ordnet, noch einmal andersherum. Trenner mit der Maus ziehen.
Im Baum liest eine Pfeiltaste den Ordner erst nach einer halben Sekunde Ruhe, Diskette und Server nur mit Eingabe.

## Grenzen
4000 Einträge bzw. 60000 Byte Namen je Ordner, danach Hinweis in der Statuszeile. Servernamen bis 47 Zeichen.

## Tempo
DOSBox, 620 Dateien, Befehlszeile `M Ordner`. 315 Takte/ms entsprechen ungefähr einem XT mit 4,77 MHz.

| | CGA, 315 | CGA, 1000 | VGA, 3000 |
|---|---|---|---|
| Ordner lesen | 1,8 s | 0,5 s | 0,2 s |
| Liste ganz zeichnen | 0,78 s | 0,22 s | 0,11 s |
| Cursor eine Zeile | 0,09 s | 0,03 s | 0,01 s |
| eine Zeile blättern | 0,50 s | 0,15 s | 0,07 s |
| dasselbe mit ScrollWindow | 1,24 s | 0,37 s | 0,25 s |

ScrollWindow ist langsam, weil RDGDI Schirm -> Schirm zeilenweise über einen Puffer kopiert; die Treiberfunktion `copy`
ist vorgesehen, aber in keinem Treiber vorhanden. Die Liste zeichnet deshalb nur die geänderten Zeichen.

Test: `test/rddatei.sh` (A Tastatur und FTP mit 512 KB, B Maus und Shell, C Flackern mit gebremster CPU).
