# KERN32: RD2 ab 386 ohne DOS

Stand 24.12.2026, Branch `32-Bit-System`. Alles hier Genannte ist nur in QEMU geprüft. Auf einem echten Rechner lief der Kern noch nicht.

## Aufbau
- `RDKERN.SYS` ist ein eigener 32-Bit-Kern (GPL v2 oder später). Er liegt als `KERNEL.SYS` auf dem Startlaufwerk und wird vom
  FreeDOS-Startsektor geladen, den `RDSYS` schon heute schreibt. Zurück zu DOS: wieder das FreeDOS-`KERNEL.SYS` hinlegen.
- Er schaltet Schutzmodus und Paging ein und führt `RD2.EXE` und DOS-Programme als V86-Aufgabe aus. Das BIOS wird im V86-Modus gerufen,
  solange kein eigener Treiber das Gerät übernommen hat.
- Er stellt selbst bereit: INT 20h, 21h, 25h bis 29h und 2Fh, FAT12, FAT16 und FAT32, XMS 3.0, die Speicherfunktionen von INT 15h und einen
  DPMI-Host (0.9, 16 und 32 Bit). HIMEM, EMM386 und CWSDPMI sind nicht nötig. CWSDPMI zu laden schadet nicht.
- `RD2.EXE`, alle Module und Programme sind dieselben Dateien wie unter DOS. Die DOS-Fassung bleibt für 8088 und 286 und als Notweg.

Voraussetzung: 386, mindestens 3 MB Speicher, kein anderer V86-Monitor. Sonst erscheint eine Meldung und der Rechner hält an.

## CONFIG.SYS
Gelesen wird `FDCONFIG.SYS`, sonst `CONFIG.SYS`. Dieselbe Datei gilt für beide Kerne.

| Zeile | Wirkung |
|---|---|
| `DEVICE=PFAD\NAME.K32 PARAMETER` | 32-Bit-Treiber laden. Unter DOS meldet sich dieselbe Datei als Treiber sofort wieder ab |
| `DEVICE=NAME.SYS` | DOS-Treiber: wird noch **nicht** geladen, steht als „nicht geladen“ im Protokoll |
| `INSTALL=`, `SHELL=`, `SET ` | wie bei DOS. Ohne `SHELL=` startet `\RD2\RD2.EXE /P`, sonst `COMMAND.COM` |
| `RDKERN=NOXMS` | XMS und DPMI verstecken (zum Testen und bei Programmen, die damit nicht zurechtkommen) |

## Dateien
| Datei | Inhalt |
|---|---|
| `src/k32/K16.ASM` | Start im Realmodus: Prozessor, Speicher, A20, Sprung in den Kern |
| `ENTRY.ASM`, `KMAIN.C` | GDT, IDT, Umschalten in den V86-Modus und zurück; Speicherverwaltung, Ausgabe |
| `V86.C` | Ausnahmen, Interrupts verteilen, BIOS-Aufrufe des Kerns |
| `DOS.C`, `GERPAR.C` | INT 21h, Programme, Speicherblöcke, CONFIG.SYS, Netzlaufwerke (Redirector); Geräteparameter, DPB |
| `FAT.C`, `DISK.C` | Dateisysteme mit Zwischenspeicher; Sektoren über BIOS oder Treiber |
| `XMS.C`, `DPMI.C` | Speicher über 1 MB, DPMI-Host |
| `KDRV.C`, `drv/*` | Treiberlader, Dienste für Treiber, Kern-API; Treiber `ATA.K32`, `NE2000.K32` |

Bauen: `build.sh` ruft `tools/mkk32.sh`. Ergebnisse in `out`: `RDKERN.SYS`, `*.K32`, `KNETZ.DRV`.

## Speicher
| Adresse | Inhalt |
|---|---|
| 0 bis 10FFFFh | V86-Aufgabe, linear = physisch, einschließlich HMA |
| 00600h bis 05F0Fh | Einsprünge, DOS-Datenbereich, Laufwerkstabelle, Stapel und Puffer für BIOS-Aufrufe |
| ab 05F10h | Speicherblöcke für Programme |
| C0110000h | Kern (physisch 110000h), darüber der ganze Speicher als Fenster, höchstens 512 MB |
| 10000000h bis 7FFFFFFFh | Speicher der DPMI-Programme |
| 80000000h bis AFFFFFFFh | Gerätespeicher (Bildspeicher, MMIO) |

XMS und DPMI teilen sich einen Vorrat. Der Schreibpuffer der Dateisysteme wird beim Schließen einer Datei und bei INT 21h/0Dh geleert.

## Treiber (`sdk/RD2K32.H`)
Ein Treiber ist flacher 32-Bit-Code im Kern. Er exportiert `TreiberStart(const KDIENST *d, const char *zeile)` und meldet über die Dienste
Platten und Netzkarten an. Die Dienste umfassen Speicher, DMA-Puffer, Gerätespeicher, IRQ (auch geteilt), ISA-DMA, Warten und PCI.
Gebaut wird mit `wcc386` und `tools/rdkmod.py`, Muster in `src/k32/drv`.

- `ATA.K32`: IDE-Platten per PIO, LBA28 und LBA48. Das BIOS wird für eine Platte erst abgelöst, wenn drei verglichene Sektoren gleich und
  die Zuordnung eindeutig ist. INT 13h auf diese Platte beantwortet danach der Treiber.
- `NE2000.K32`: NE2000 für ISA und PCI per Interrupt. In RD2: `[Hardware] Netz=PAKET`, `[Netz] Adapter=KNETZ.DRV`.
- Ein Treiber läuft ohne Schutz im Kern: ein Fehler darin hält den Rechner an.

## Kern-API für RD2 und Module: INT 2Fh, AH=D7h
CF und Fehler in AX wie bei DOS. Unter DOS kommt AX unverändert zurück.

| AL | Funktion |
|---|---|
| 00h | Kennung: AX=5244h, BX=Fassung (0100h), CX=Merkmale, DX=Zahl der Treiber |
| 01h, 02h | Angaben zum Kern (32 Bytes); Treiberliste |
| 03h | Treiber laden (DS:DX = Zeile wie hinter `DEVICE=`) |
| 04h, 05h | Text ins Kernprotokoll; Protokoll lesen (die letzten 16 KB) |
| 10h, 11h, 12h | Netz: Adresse, Rahmen senden, Rahmen holen |

## Tests
- `test/k32.sh`: Dateien schreiben auf FAT16 und FAT32 mit `ATA.K32` und über das BIOS, Vergleich am Host und `fsck.fat`, DPMI, zu wenig Speicher.
- `test/verlust.sh`: Fälle, in denen Daten verloren gehen könnten: Diskettenwechsel bei offener Datei, Schreibschutz, offene Laufwerksklappe,
  dieselbe Datei zweimal offen, Verschieben einer offenen Datei, Schreiben kurz vor 4 GB, absolute Zugriffe hinter der Partition.
- `test/netz.sh`: Fall `k32` prüft `NE2000.K32` mit DHCP, TCP, UDP und Lauschen.
- Alle anderen Tests laufen mit `KERN32=1` auf dem neuen Kern. `KERN32=NOXMS` stellt einen Rechner ohne XMS nach. QEMU braucht dafür mindestens
  `-m 4`. Erwartete Abweichung: „RAM gesamt“ im Infodialog.
- Nicht übertragbar ist `fpu_em` (Koprozessor künstlich abgeschaltet): CR0 ist für V86-Programme nur vorgespielt.

## Offen
- DOS-Treiber (`.SYS`); UMB; INT 2Fh/12xxh.
- USB: neuer Kerntreiber `USB.K32` (geplant). Unter DOS bleibt `RDUSB.SYS`; dazu kommt ein 16-Bit-Treiber ab 8088 für 8-Bit-ISA-Karten mit
  CH375 (geplant). Der Teil für den Chip soll in beiden Treibern derselbe sein.
- Laufwerke hinter `RDCD.COM` laufen über die Redirector-Schnittstelle, einen eigenen CD-Treiber gibt es noch nicht.
- Installation: `INSTALL.EXE` richtet noch das FreeDOS-System ein, der neue Kern wird von Hand hingelegt.
- Mehrere V86-Aufgaben (DOS im Fenster), lange Dateinamen, Grafik- und Klangtreiber im Kern.
- Volle Verträglichkeit mit jedem DOS-Programm lässt sich nicht zusagen. Programme, die selbst in den Schutzmodus schalten (VCPI, eigene
  Extender ohne DPMI), laufen nicht.
