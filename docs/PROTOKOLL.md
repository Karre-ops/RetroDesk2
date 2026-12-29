# Protokoll zur Fehlersuche: `RDLOG.COM`

Hängt der Rechner, steht nach dem Reset in `C:\RDLOG.ALT`, was vorher geschah. Läuft ab 8088, unter FreeDOS, MS-DOS und auf dem DOS-freien Kern, belegt etwa 6 KB.

## Einschalten
`RDLOG.COM` liegt auf der Treiberdiskette (360-KB-Satz: Diskette 4, 386-Satz: Diskette B) im Ordner `TREIBER` und wird nicht von selbst installiert. Nach `C:\RD2\TREIBER` kopieren
und in `CONFIG.SYS` als **letzte** `INSTALL=`-Zeile eintragen: `INSTALL=C:\RD2\TREIBER\RDLOG.COM`. Zeile löschen und neu starten schaltet es wieder aus.

| Datei | Inhalt |
|---|---|
| `C:\RDLOG.TXT` | seit dem letzten Start, feste Länge 64 KB; das Neueste steht vor `===== bis hier =====` |
| `C:\RDLOG.ALT` | der Lauf davor |

**Nach einem Hänger nur einmal neu starten, dann `RDLOG.ALT` sichern.** Der übernächste Start überschreibt sie. Ist die Datei voll, bleiben die ersten 4 KB stehen und dahinter wird das Älteste überschrieben.

## Was darin steht
- Zeilen von RD2 selbst (`DbgPrint`, `DbgHex`), wie sonst auf COM1. Ist `SET RDLOG=COM1` gesetzt, gehen sie dorthin statt in die Datei.
- `DOS: Start NAME` und `DOS: Ende xxxx` (Register AX: Funktion und Rückgabe) für jedes DOS-Programm.
- `FEHLER INT 13h`: Lese- und Schreibfehler der Festplatte mit Status.
- `STAND`: der Zustand des Rechners, wenn 10 s kein DOS-Aufruf kam, dann nach 30 s, 1, 3, 5, 10, 20 und 40 Minuten. **Das ist kein Fehler**, auch ein ruhiger Schreibtisch oder ein Spiel sieht so aus.
  Arbeitet DOS gerade selbst, kommt die erste Meldung erst nach 30 s (langsame CD).
- `STAND: Der Zeitgeber steht`: ein Programm fragt die Tastatur ab, aber die Uhr läuft nicht mehr.

| Angabe in `STAND` | Bedeutung |
|---|---|
| `CS:IP`, `Flags` | wo der Prozessor war; Bit 9 (0200h) = Interrupts erlaubt |
| `InDOS`, `INT21`, `INT16`, `INT13` | DOS beschäftigt? letzte Funktion; INT 13h läuft gerade / letzter Aufruf |
| `IRQ1` | Zahl der Tastaturinterrupts: bleibt sie trotz Tastendrucks gleich, kommt von der Tastatur nichts an |
| `PIC` | Maske / in Arbeit / wartend; Bit 0 Zeitgeber, Bit 1 Tastatur |
| `KBC`, `Umsch` | Tastaturbaustein (Port 64h), Umschalttasten |
| `BILD` | letzte beschriebene Zeile im Textmodus |

## Grenzen
- Steht der Zeitgeber **und** fragt niemand die Tastatur ab, oder hängt das BIOS mitten in einem Plattenzugriff, kommt nichts mehr dazu. Die letzte Zeile davor bleibt erhalten.
- Nur Laufwerk C:, das DOS über das BIOS (INT 13h) erreicht. Mit einem eigenen Plattentreiber (`ATA.K32`) meldet `RDLOG.COM` das beim Start und lädt nicht.
- Es liest vor jedem Schreiben den Sektor und vergleicht. Wurde die Datei gelöscht oder verschoben, hört es auf und fasst nichts Fremdes an.
- Greift ein Treiber am BIOS vorbei auf ein Gerät am selben Kabel zu (`RDCD.COM`) und dauert das über 30 s, kann die Meldung dazwischenkommen. Nur zur Fehlersuche laden, nicht im Alltag.

Schnittstelle für Programme: INT 2Fh AX=DB00h (AL = FFh, BX = 4C52h: geladen), AX=DB01h BL = Zeichen; eine Zeile geht mit LF (10) auf die Platte. Test: `test/rdlog.sh`.
