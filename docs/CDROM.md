# CD-ROM (22.12.2026)

`RDCD.COM` macht ein CD-Laufwerk unter DOS und RD2 als Laufwerk sichtbar. Ein Programm ersetzt den Gerätetreiber und MSCDEX.

## Voraussetzungen
- ATAPI-Laufwerk an IDE, ab 286. Gesucht wird an 1F0h, 170h, 1E8h und 168h, je Master und Slave. Das erste gefundene Laufwerk zählt.
  An 1E8h und 168h schickt der Treiber erst Befehle, wenn sich die Register wie ein IDE-Anschluss verhalten: Dort kann eine andere Karte sitzen.
- DOS 4 oder neuer. Geprüft ist nur der FreeDOS-Kern von RD2.
- Nicht unterstützt: Laufwerke an Soundkarten mit eigenem Anschluss (Mitsumi, Sony, Panasonic), SCSI, USB, Laufwerke am Druckerport.

## Benutzung
| Aufruf | Wirkung |
|---|---|
| `INSTALL=C:\RD2\TREIBER\RDCD.COM` in `CONFIG.SYS` | lädt den Treiber, erster freier Buchstabe ab C: |
| `/L:E` | fester Buchstabe, höchstens bis `LASTDRIVE` |
| `/U` | entfernt den Treiber |

- `INSTALL.EXE` und `RD2SETUP.EXE` tragen die Zeile ein, wenn ein Laufwerk da ist (`src/cd/CDDA.H`) und kein anderer CD-Treiber (MSCDEX, SHSUCDX) übernommen wurde.
- Ohne Laufwerk bleibt nichts im Speicher. Mit Laufwerk sind es rund 17 KB, davon 6 KB Sektorpuffer.
- Schreibversuche lehnt der Treiber mit „Zugriff verweigert“ ab.

## In RD2
- `DriveInfo` meldet `DT_CDROM`, auch mit MSCDEX. Der Schreibtisch zeigt ein eigenes Symbol (`tools/logo/cdsym.py`).
- `FileJob` nimmt Kopien von der CD den Schreibschutz weg.

## Musik und Auswerfen
- `CDSPIEL.EXE` (RD-Menü „CD-Spieler“, nur mit CD-Laufwerk): kleines Fenster mit Anzeige (Zeit, laufender Titel und Zahl der Titel, Länge) und fünf Symboltasten. Mit der Tastatur: Leertaste oder Eingabe Abspielen/Pause, S Stopp, Pfeile Zurück und Vor, A Auswerfen, Esc Schließen. Nach dem Schließen läuft die Musik weiter.
- Rechtsklick auf die CD, „Auswerfen“: startet `CDSPIEL.EXE A D:`.
- Eigene Programme, 16 und 32 Bit: `CdDrives`, `CdState`, `CdTrack`, `CdPlay`, `CdPause`, `CdStop`, `CdEject` (`sdk/CD.C`, API 0x132 bis 0x138). Bei 16 Bit stecken sie in `RD2.LIB`, bei 32 Bit in `RD32.MOD`. Sie gehen auch mit MSCDEX.
- Der Ton kommt analog aus dem Laufwerk. Ohne das Audiokabel zur Soundkarte bleibt es still.

## Aufbau
- `src/cd/CDHDR.ASM`: Start, Haken an INT 2Fh, eigener Stapel.
- `src/cd/RDCD.C`: ATAPI ohne Interrupt (die Festplatte am selben Kabel behält ihren), ISO 9660, DOS-Netzlaufwerk (INT 2Fh AH=11h).
- MSCDEX-Aufrufe (AH=15h): 00h bis 05h, 08h, 0Bh bis 10h. Fassung 2.23.
- Der Gerätekopf ruft den Treiber über INT 2Fh. Daran erkennt `RDKERN.SYS`, dass der Anschluss vergeben ist, und schreibt so lange nicht auf die Festplatte am selben Kabel.
- Arbeitet der Treiber schon (Aufruf aus einem Interrupt), weist er Aufträge mit Status 8102h („nicht bereit“) ab, 1508h mit Fehler 21.
- Aufträge über 1510h oder direkt über den Gerätekopf: IOCTL lesen 0, 1, 4, 6 bis 12, 15; IOCTL schreiben 0 bis 3, 5; Sektoren lesen (2048 und 2352 Bytes), Spielen, Anhalten, Weiter.
- Bekannte Lücke: Der Gerätekopf hängt nicht in der DOS-Kette. Programme, die `MSCD001` als Datei öffnen, finden ihn nicht.
- Eigene Kennung: AX=D600h, BX=5244h.
- Namen aus dem Hauptverzeichnis (Primary Volume Descriptor), auf 8.3 gekürzt. Joliet und Rock Ridge kommen mit den langen Dateinamen.

## Fehler und CD-Wechsel
- **Andere CD bei offener Datei:** Lesen und Weitersuchen enden mit Fehler 34 (falscher Datenträger). Liegt die erste CD wieder im Laufwerk, geht es weiter.
  Der Treiber vergleicht dazu eine Prüfsumme über Beschreibungssektor, Anfang des Hauptverzeichnisses, Anfang der Ordnerliste (Path Table), Titelzahl und Ende der CD
  (Lead-out). Zwei CDs, die in allem übereinstimmen und sich nur im Inhalt der Dateien oder innerhalb von Unterordnern unterscheiden, hält er für dieselbe.
- **Dieselbe CD wieder eingelegt** oder Laufwerk nur zurückgesetzt: offene Dateien bleiben gültig.
- **Laufwerk antwortet nicht:** Nach gut 15 s setzt der Treiber es zurück (nur das CD-Laufwerk, nicht die Festplatte am selben Kabel) und versucht es noch einmal.
  Dann meldet er einen Fehler. Die Grenzen gelten auch um Mitternacht und bei stehendem BIOS-Takt.
- **Beschädigte Verzeichnisse:** Ein unsinniger Eintrag gibt einen Lesefehler (30), eine zu große Längenangabe endet am ersten leeren Sektor.

## Geprüft (nur Emulator)
- `test/cdfehler.sh` (QEMU): nachgebildetes Laufwerk mit unsinnigen Antworten, beschädigte CDs, CD-Wechsel bei offener Datei, Gerätekopf aus dem Zeitgeberinterrupt
  und gleichzeitig mit Plattenzugriffen, Laufwerk an 1E8h, hängendes Laufwerk.
- `test/cdrom.sh` (QEMU): DIR, TYPE, COPY, Suche in 200 Dateien, CD-Wechsel, leeres Laufwerk, CD und Festplatte am selben Kabel, MSCDEX-Aufrufe, Entfernen, Kopieren mit RD2, Auswerfen.
- `test/cdmusik.sh` (DOSBox-X): alle Musikaufrufe, der CD-Spieler und ein 32-Bit-Programm (`CD32.EXE`), der ausgegebene Ton wird gemessen.
- Nicht geprüft: Lautstärke (IOCTL 3), rohes Lesen mit 2352 Bytes, 1502h bis 1505h, 150Eh, 150Fh.

## Fehlt noch
- Mehrere Laufwerke, Mehrfachsitzungen, UPC-Nummer (IOCTL 14).
- Zu klären: echte Laufwerke, MS-DOS 5 und 6, CD-Zugriff nach dem Start von der RD2-CD selbst.
