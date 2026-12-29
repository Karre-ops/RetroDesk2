<p align="center"><img src="docs/bilder/logo.png" width="192" height="192" alt="Logo von RetroDesk 2: ein alter Monitor mit dem Schriftzug RD2"></p>

# RetroDesk 2

Grafische Mehrprogramm-Oberfläche und DOS-kompatibles System für PCs vom 8088 mit 512 KB und Diskettenlaufwerk
bis zum Pentium. CGA, Hercules, EGA, VGA und VESA, beschleunigt auf S3-Karten (ab 386, bisher nur im Emulator geprüft), Maus, AdLib und Sound Blaster, Drucker (9 und 24 Nadeln, PCL),
Netz über Paketreiber (FTP, IRC, Netzzeit). Ab 386 zusätzlich 32-Bit-Programme (RD2/32) und FAT32. Läuft ab DOS 5,
bringt den FreeDOS-Kern mit, keine Festplatte nötig.

## Herunterladen und installieren

Unter [Releases](../../releases), je Verteilform eine Datei:

| Datei | Für |
|---|---|
| `RD2_XT_360KB.ZIP` | 8088 bis 286: fünf 360-KB-Disketten |
| `RD2_XT_720KB.ZIP` | 8088 bis 286 mit 3,5-Zoll-Laufwerk: vier 720-KB-Disketten (eine davon nur ab 386) |
| `RD2_386_144MB.ZIP` | ab 386: drei 1,44-MB-Disketten mit RD2/32 und FAT32 |
| `RD2_HDD.ZIP` | jeder PC mit DOS 5: Ordner zum Kopieren, Installation mit `RD2INST` |
| `RD2_CD.ISO`, `RD2_USB.ZIP` | Start von CD oder USB-Stick |

Von Diskette, CD oder Stick starten und im Setup „I“ wählen. Einzelheiten in `LIESMICH.TXT` beim Release.

## Aufbau

| Ordner | Inhalt |
|---|---|
| `src/` | System: `kern` (RD2.EXE), `gdi`, `user`, `ctl`, `shell`, `drv`, `snd`, `net`, `prn`, `rd32`, `disk` (FORMAT, FDISK, SYS auf FreeDOS-Grundlage), `setup`, `lng` |
| `apps/` | Programme: Editor, Rechner, ZIP, Netz, Uhr, Optionen, Hardware- und Softwareverwaltung, Taskmanager und weitere |
| `sdk/` | Header, Startcode und Bibliotheken für eigene Programme in C, Pascal und 32 Bit |
| `tools/` | Bauwerkzeuge, Diskettensatz (`mkset.sh`), Verteilformen (`mkverteil.sh`), Größengrenzen (`budget.txt`) |
| `test/` | automatische Tests in QEMU und DOSBox, Referenzbilder in `test/ref/` |
| `docs/` | Spezifikation, Funktionsliste, SDK, Lizenz; erledigte Pläne in `docs/archiv/` |

## Bauen und testen

Braucht Open Watcom 2 (`/opt/ow`), Python 3, NASM, mtools, pycdlib und QEMU, für die Tests außerdem:

- **Pillow** für den Bildvergleich (Debian/Ubuntu: `sudo apt install python3-pil`).
- **`boot.img`**, ein FreeDOS-Startabbild mit `KERNEL.SYS`, `FREEDOS/BIN/COMMAND.COM` und `FREEDOS/BIN/FDAPM.COM`.
  Es liegt nicht im Repo. Passend ist `720k/x86BOOT.img` aus der FreeDOS 1.3 Floppy Edition
  ([FD13-FloppyEdition.zip](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.3/official/FD13-FloppyEdition.zip)).
  Die Tests suchen nacheinander `test/qemu/boot.img`, `$RD2_BOOTIMG` (absoluter Pfad) und
  `~/retrodesk-assets/boot.img`. Der letzte Ort gilt für alle Klone und Worktrees.
  `tools/mkset.sh`, `tools/mkverteil.sh` und `test/notaus.sh` brauchen sie direkt unter `test/qemu/boot.img`.

```sh
bash build.sh             # alles bauen -> out/, mit Größenprüfung
bash tools/mkset.sh       # 360-KB-Diskettensatz -> out/set/
bash tools/mkverteil.sh   # alle Verteilformen -> out/verteilung/
bash test/schnell.sh      # Kurztest (Grafik, Desktop, Dialoge)
bash test/voll.sh         # voller Testsatz, Ergebnis in obj/voll/ERGEBNIS.txt
LISTE="desk uhr" bash test/voll.sh   # nur diese Tests; TEIL=1/2 und TEIL=2/2 teilen den Satz auf zwei Arbeitskopien auf
```

Tests enden mit 0 (bestanden), 1 (Fehler) oder 77 (ausgelassen, weil ein Emulator oder Werkzeug fehlt). Bildreferenzen liegen in
`test/ref/`; fehlt eine, ist das ein Fehler. `NEUREF=1` legt fehlende an, danach jedes Bild ansehen.

Dokumentation: [Spezifikation](docs/SPEC.md), [Funktionsliste](docs/FUNKTIONEN.md), [SDK](docs/SDK.TXT)
([English](docs/SDK_EN.TXT)), [Hilfe-Format](docs/HILFE.md), [Softwareverwaltung und RDP-Pakete](docs/SOFTWAREVERWALTUNG.md),
[Hardwareverwaltung](docs/HARDWARE.md), [Kartentreiber](docs/TREIBER2.md), [S3-Karten](docs/S3.md), [Zeichnen im Vollbild](docs/VOLLBILD.md), [CD-ROM](docs/CDROM.md), [Fernsteuerung](docs/FERN.md), [Protokoll zur Fehlersuche](docs/PROTOKOLL.md),
offene Pläne [DOS-Fenster per V86](docs/PLAN_V86.md), [Speicherverwaltung](docs/PLAN_SPEICHER.md).

## Lizenz

Freie Software unter der **GNU General Public License Version 2 oder später** ([`COPYING`](COPYING), Übersicht
[`docs/LIZENZ.TXT`](docs/LIZENZ.TXT)). FreeDOS-Teile (Kern, SYS, FORMAT, FDISK, FreeCOM) und CWSDPMI stehen unter
ihren eigenen Lizenzen. Fehler bitte als Issue melden.

## Zusatzprogramme in eigenen Repos

[RDBILD](https://github.com/Karre-ops/RDBILD) (Bildbetrachter), [RDQRCODE](https://github.com/Karre-ops/RDQRCODE)
(Datei-Eingang per QR-Code), [RDTRON](https://github.com/Karre-ops/RDTRON) (Spiel),
[RDCALC](https://github.com/Karre-ops/RDCALC) (Rechner mit Funktionsplotter).
