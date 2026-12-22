# CD-ROM (22.12.2026)

`RDCD.COM` macht ein CD-Laufwerk unter DOS und RD2 als Laufwerk sichtbar. Ein Programm ersetzt den Gerätetreiber und MSCDEX.

## Voraussetzungen
- ATAPI-Laufwerk an IDE, ab 286. Gesucht wird an 1F0h, 170h, 1E8h und 168h, je Master und Slave. Das erste gefundene Laufwerk zählt.
- DOS 4 oder neuer. Geprüft ist nur der FreeDOS-Kern von RD2.
- Nicht unterstützt: Laufwerke an Soundkarten mit eigenem Anschluss (Mitsumi, Sony, Panasonic), SCSI, USB, Laufwerke am Druckerport.

## Benutzung
| Aufruf | Wirkung |
|---|---|
| `INSTALL=C:\RD2\RDCD.COM` in `CONFIG.SYS` | lädt den Treiber, erster freier Buchstabe ab C: |
| `/L:E` | fester Buchstabe, höchstens bis `LASTDRIVE` |
| `/U` | entfernt den Treiber |

- `INSTALL.EXE` und `RD2SETUP.EXE` tragen die Zeile ein, wenn ein Laufwerk da ist (`src/cd/CDDA.H`) und kein anderer CD-Treiber (MSCDEX, SHSUCDX) übernommen wurde.
- Ohne Laufwerk bleibt nichts im Speicher. Mit Laufwerk sind es rund 16 KB, davon 6 KB Sektorpuffer.
- Schreibversuche lehnt der Treiber mit „Zugriff verweigert“ ab.

## In RD2
- `DriveInfo` meldet `DT_CDROM`, auch mit MSCDEX. Der Schreibtisch zeigt ein eigenes Symbol (`tools/logo/cdsym.py`).
- `FileJob` nimmt Kopien von der CD den Schreibschutz weg.

## Aufbau
- `src/cd/CDHDR.ASM`: Start, Haken an INT 2Fh, eigener Stapel.
- `src/cd/RDCD.C`: ATAPI ohne Interrupt (die Festplatte am selben Kabel behält ihren), ISO 9660, DOS-Netzlaufwerk (INT 2Fh AH=11h).
- MSCDEX-Aufrufe (AH=15h): 00h Anzahl, 0Bh Prüfung, 0Ch Fassung (2.23), 0Dh Buchstaben, 08h Sektoren lesen.
- Eigene Kennung: AX=D600h, BX=5244h.
- Namen aus dem Hauptverzeichnis (Primary Volume Descriptor), auf 8.3 gekürzt. Joliet und Rock Ridge kommen mit den langen Dateinamen.

## Geprüft (`test/cdrom.sh`, nur QEMU)
DIR, TYPE, COPY, Suche in 200 Dateien, CD-Wechsel, leeres Laufwerk, CD und Festplatte am selben Kabel, MSCDEX-Aufrufe, Entfernen, Kopieren mit RD2.

## Fehlt noch
- Audio-CD und Auswerfen (MSCDEX 1510h), dazu 1501h bis 1505h, 150Eh und 150Fh. Spiele, die Musik von der CD abspielen, brauchen 1510h.
- Mehrere Laufwerke, Mehrfachsitzungen.
- Zu klären: echte Laufwerke, MS-DOS 5 und 6, CD-Zugriff nach dem Start von der RD2-CD selbst.
