# KERN32: RD2 ab 386 ohne DOS

Stand 24.12.2026, Branch `32-Bit-System`. Alles hier Genannte ist nur in QEMU geprüft. Auf einem echten Rechner lief der Kern noch nicht.

## Aufbau
- `RDKERN.SYS` ist ein eigener 32-Bit-Kern (GPL v2 oder später). Er liegt im Wurzelverzeichnis des Startlaufwerks.
  Der FreeDOS-Startsektor, den `RDSYS` schon heute schreibt, lädt den Lader `RDLADER.SYS` (dort als `KERNEL.SYS`), der Lader lädt den Kern.
- Er schaltet Schutzmodus und Paging ein und führt `RD2.EXE` und DOS-Programme als V86-Aufgabe aus. Das BIOS wird im V86-Modus gerufen,
  solange kein eigener Treiber das Gerät übernommen hat.
- Er stellt selbst bereit: INT 20h, 21h, 25h bis 29h und 2Fh, FAT12, FAT16 und FAT32, XMS 3.0, die Speicherfunktionen von INT 15h und einen
  DPMI-Host (0.9, 16 und 32 Bit). HIMEM, EMM386 und CWSDPMI sind nicht nötig. CWSDPMI zu laden schadet nicht.
- `RD2.EXE`, alle Module und Programme sind dieselben Dateien wie unter DOS. Die DOS-Fassung bleibt für 8088 und 286 und als Notweg.

Voraussetzung: 386, mindestens 3 MB Speicher, kein anderer V86-Monitor. Sonst erscheint eine Meldung und der Rechner hält an.

## Lader
Der Startsektor lädt höchstens 128 KB und kennt nur `KERNEL.SYS`. Der Lader hebt beides auf: Der Kern darf größer werden, und mehrere Kerne liegen
nebeneinander.

| Datei im Wurzelverzeichnis | Inhalt |
|---|---|
| `KERNEL.SYS` | der Lader (`RDLADER.SYS`) |
| `RDKERN.SYS` | der Kern |
| `RDKERN.ALT` | der vorige Kern |
| `FDKERN.SYS` | FreeDOS-Kern |
| `RDKERN.TST` | Vermerk: Der neue Kern ist auf Probe (512 Bytes). Fehlt im Normalfall |
| `RDSTART.TST` | Startvermerk der Treiber, siehe Sicheres Laden. Bleibt liegen |
| `RDSTURZ.TXT` | Absturzbericht (8 KB), siehe dort |

- Liegt mehr als ein Kern da, erscheint eine Sekunde lang „F8 = Startauswahl“. Die Eingabetaste überspringt die Wartezeit.
- Fehlt `RDKERN.SYS`, ist er beschädigt (Länge, CRC-32) oder nicht lesbar, meldet das der Lader, wartet 3 Sekunden oder auf eine Taste und startet
  `RDKERN.ALT`, danach `FDKERN.SYS`. Mit weniger als 3 MB startet gleich `FDKERN.SYS`. Welcher Kern aus welchem Grund lief, steht im Kernprotokoll („Lader:“).
- **Neuer Kern auf Probe:** `KERNNEU` legt `RDKERN.TST` an, wenn es einen Kern zum Ausweichen gibt. Vor dem ersten Start des neuen Kerns trägt der
  Lader darin „versucht“ ein. Ruft die Oberfläche (oder `COMMAND.COM`) nach 10 Sekunden noch DOS auf oder wartet sie auf Taste, Maus oder Zeitgeber (HLT), löscht der Kern die Datei: bestanden (geht das Löschen nicht, versucht er es bis zu fünfmal). Liegt sie beim nächsten Start noch da,
  meldet der Lader „kam beim letzten Start nicht bis zum Ende“ und nimmt `RDKERN.ALT`, sonst `FDKERN.SYS`, bis ein neuer Kern aufgespielt wird oder `RDKERN.SYS` nach
  Wahl mit F8 besteht. Wer in den ersten 10 Sekunden ausschaltet, bekommt darum beim nächsten Mal den vorigen Kern. Ein Kern, der erst später hängt, fällt nicht auf: F8.
- Er liest FAT12, FAT16 und FAT32 mit 512-Byte-Sektoren über INT 13h, nimmt bei einem Lesefehler die zweite FAT und schreibt nur
  den einen Sektor von `RDKERN.TST`, und erst, wenn dort der Vermerk wirklich steht.
- Die Prüfsumme gilt für das, was oberhalb von 1 MB angekommen ist. `tools/kernkopf.py` trägt sie ein. Kerne ohne diesen Kopf (vor dem 28.12.2026) startet er
  ungeprüft, bis 128 KB.
- Ohne Lader, selbst als `KERNEL.SYS`, startet ein Kern nur bis 128 KB. Seit dem 30.12.2026 (A4a) ist `RDKERN.SYS` größer und braucht den Lader; Installation und `KERNNEU` legen ihn immer mit an.

Aufspielen mit `KERNNEU QUELLE C:`. `QUELLE` ist der Ordner mit `RDKERN.SYS` und `RDLADER.SYS`. Das Programm legt alles Neue daneben, liest es zur
Kontrolle zurück und benennt dann nur noch um. Der vorige Kern wird `RDKERN.ALT`, ein FreeDOS-`KERNEL.SYS` wird `FDKERN.SYS`. Ein beschädigter Kern verdrängt den
vorigen nicht, ebenso einer, der beim Start hängt: Läuft gerade `RDKERN.ALT`, bleibt er. Unter FreeDOS fragt das Programm, ob der bisherige Kern funktioniert hat. `KERNNEU /ZURUECK C:` tauscht `RDKERN.SYS` und `RDKERN.ALT`.

Fällt der Strom während des Umbenennens aus, startet der eine oder der andere Kern. Denselben Befehl danach noch einmal geben: Er bringt genau das zu Ende, was noch fehlt,
und tauscht nicht ein zweites Mal. Ausnahme: Fällt der Strom genau beim Einsetzen des Laders aus, kann `KERNEL.SYS` fehlen;
eine Startdiskette bereithalten.

Treiber: Liegt in `QUELLE` ein anderer `NAME.K32` als auf dem Laufwerk, ersetzt `KERNNEU` ihn in jedem Ordner, aus dem `CONFIG.SYS` Treiber lädt, und in `\RD2`. Neue Treiber,
die dort noch fehlen, kopiert es nicht. Der bisherige bleibt als `NAME.K3A` für den vorigen Kern: Der nimmt `NAME.K3A` zuerst, der aktuelle nur, wenn `NAME.K32`
fehlt („nehme …“ im Protokoll). `/ZURUECK` tauscht auch sie.

## Installation
Seit dem 30.12.2026 starten der 1,44-MB-Satz ab 386, die CD und das USB-Abbild mit diesem Kern. In der Wurzel liegen der Lader als `KERNEL.SYS`, `RDKERN.SYS` und FreeDOS als `FDKERN.SYS`.
Mit weniger als 3 MB startet der Lader FreeDOS von selbst, sonst nach F8. Einen 8088 oder 286 startet dieser Satz nicht mehr, dafür gibt es die XT-Sätze mit FreeDOS.

- `INSTALL.EXE` und `RD2SETUP.EXE` kopieren alle drei nach `C:\`, die Kerntreiber (`*.K32`) samt `TREIBER.KLS` nach `RD2\TREIBER` und `KERNNEU.EXE` nach `RD2\PROG`. `CONFIG.SYS` bekommt keine Zeile für sie.
- Hat `C:` schon ein DOS, bleibt es wie bisher. Dann bringt `KERNNEU` den Kern auf die Platte.
- Das ZIP für die Festplatte enthält den Kern nicht: Es läuft unter dem vorhandenen DOS.

Test: `test/install_k32.sh`, `test/install32.sh` (mit und ohne `KERN32=1`), `test/verteil.sh`.

## Sicheres Laden
Vor jedem Treiber aus `CONFIG.SYS` schreibt der Kern dessen Namen in `RDSTART.TST` (versteckt, 512 Bytes, Wurzelverzeichnis des Startlaufwerks) und leert die Platte. Der
Datenträger gilt dabei als sauber beendet, ein Hänger beim Laden hinterlässt also kein „nicht sauber beendet“.

- **Ein Treiber hängt beim Laden:** Beim nächsten Start bleibt genau dieser weg, die übrigen laden. RD2 meldet es und fragt, ob er beim nächsten Start wieder versucht werden soll.
  Ohne Zustimmung bleibt er gesperrt, bis sich der Kern, der Treiber oder seine Parameter in `CONFIG.SYS` ändern. Höchstens acht Treiber sind zugleich gesperrt, danach fällt der älteste heraus.
- **Alle Treiber laden, die Oberfläche kommt aber nicht:** Nach zwei solchen Starts hintereinander folgt einer ohne Treiber (alles über das BIOS). Der nächste lädt sie wieder.
- **Gelungen** ist ein Start unter denselben Bedingungen wie beim neuen Kern auf Probe (10 Sekunden Oberfläche) oder wenn RD2 geordnet endet. Wer zweimal hintereinander in den ersten
  10 Sekunden ausschaltet, bekommt darum einmal einen Start ohne Treiber.
- **Abgesicherter Start von Hand:** F8, dann `4`. Liegt nur ein Kern auf dem Laufwerk, wartet der Lader nicht. F8 muss dann schon während der Meldungen des BIOS gedrückt sein.
- **Von Diskette** wird kein Vermerk geschrieben, ebenso, wenn die Datei sich nicht anlegen lässt (Protokoll: „kein Startvermerk“). Dort hilft nur F8.
- Treiber, die ein Programm später lädt (D703h), sind nicht betroffen.
- **INT 2Fh, AX=D70Bh:** BX=0 liest `KSTART` (`sdk/RD2K32.H`) nach ES:DI, BX=1 erlaubt den Treiber DS:SI wieder (leerer Name: alle), BX=2 merkt den Absturzbericht als gemeldet. Fehler in AX: 2 nicht gesperrt, 18 kein Vermerk möglich,
  21 gerade nicht möglich, 29 nicht geschrieben.

Im abgesicherten Start nimmt RD2 einfarbiges VGA statt des eingestellten Kartentreibers (D700h, CX Bit 10 und 11). `RD2.INI` bleibt unverändert, `/CGA` und `/HGC` gehen vor.

Test: `test/lader.sh sicher meldung`.

## Treiber von selbst laden
Nach der letzten Zeile aus `CONFIG.SYS` sucht der Kern zu jedem PCI-Gerät, das noch niemand bedient, einen Treiber in `\RD2\TREIBER\TREIBER.KLS` auf dem Startlaufwerk und lädt ihn aus
demselben Ordner. Fehlt die Liste, geschieht nichts. Ist sie beschädigt: eine Zeile im Protokoll, der Start geht weiter.

- **Von selbst** kommt nur, was an genau dieser Zeile der Passliste auf echter Hardware lief (`KP_HARDWARE`). Zurzeit ist das keiner der mitgelieferten Treiber. Passt einer, der nur im Emulator
  geprüft ist, steht das im Protokoll. `RDKERN=TREIBER` in `CONFIG.SYS` lädt auch diese.
- **Nur auf Wunsch** (`KI_WUNSCH`), also nur mit `DEVICE=`: `NE2000.K32` und `EL90X.K32`. RD2 bedient dieselben Karten sonst mit einem eigenen Treiber. `ATA.K32` hat keine Passliste und kommt
  ebenfalls nur mit `DEVICE=`; ohne ihn bleibt die Platte beim BIOS.
- **`DEVICE=` hat Vorrang:** Ein dort genannter Treiber lädt nie zusätzlich von selbst, auch nicht, wenn er gesperrt ist oder scheiterte. `DEVICE=NAME.K32 /AUS` schaltet ihn ab.
- **Rangfolge:** genaue Kennung vor Klasse, dann Teststand, dann Version. Der beste Treffer über alle Geräte lädt zuerst, denn ein Treiber nimmt gleich jedes Gerät, das zu ihm passt. Scheitert er,
  kommt der nächstbeste.
- Startvermerk und abgesicherter Start gelten wie bei `DEVICE=`.
- Die Liste schreibt `tools/mktlst.py` beim Bau aus `TreiberInfo` jedes `*.K32`, mit CRC-32. Sie ist bewusst nicht Teil von `TREIBER.LST`: Wo die liegt, gilt ein Ordner RD2 als Treiberquelle, und
  die Hardwareverwaltung entfernt dort keine Treiber.

Test: `test/lader.sh liste`, `test/treiberliste.sh`.

## Absturzbericht
Hält der Kern an, schreibt er einen Bericht in `RDSTURZ.TXT` im Wurzelverzeichnis des Startlaufwerks. Beim nächsten Start weist RD2 darauf hin. Inhalt: Startzeit, Kennung des Kerns, das Ende des
Kernprotokolls, Register, geladene Treiber mit Adresse und Länge, bei Fehlern im Kern dessen Stapel. Dateiinhalte stehen nicht darin. Der nächste Absturz überschreibt den Bericht.

- Die Datei (8 KB) legt der Kern beim Start an. Sie muss am Stück liegen, sonst gibt es keinen Bericht (Protokoll: „liegt in Stuecken“).
- Geschrieben wird am Dateisystem, am BIOS und an den Treibern vorbei: Der Kern setzt die IDE-Anschlüsse 1F0h und 170h zurück und liest an der gemerkten Stelle alle 16 Sektoren. Nur wenn jeder
  seine Kennzeile mit Nummer und Zufallszahl trägt, schreibt er dort und liest zur Kontrolle zurück. In allen anderen Fällen ändert er nichts.
- Keinen Bericht gibt es auf SCSI-Platten, an anderen IDE-Adressen, ohne LBA, jenseits von 128 GB und beim Start von Diskette. Dann bleibt der Bildschirm.
- Auf echter Hardware geprüft am 30.12.2026: ASUS SP97-V (SiS 5598, Award 4.51PG), Pentium MMX 333, IDE-Platte IBM DHEA-36480 am ersten Anschluss, absichtlicher Seitenfehler beim Laden eines Treibers.

Test: `test/lader.sh sturz`.

## CONFIG.SYS
Gelesen wird `FDCONFIG.SYS`, sonst `CONFIG.SYS`. Dieselbe Datei gilt für beide Kerne.

| Zeile | Wirkung |
|---|---|
| `DEVICE=PFAD\NAME.K32 PARAMETER` | 32-Bit-Treiber laden. Unter DOS meldet sich dieselbe Datei als Treiber sofort wieder ab |
| `DEVICE=NAME.K32 /AUS` | diesen Treiber nicht laden, auch nicht von selbst |
| `DEVICE=PFAD\RDUSB.SYS PARAMETER` | lädt stattdessen `USB.K32` aus demselben Ordner mit denselben Parametern. Fehlt die Datei, kommt eine Meldung und der Start geht weiter |
| `DEVICE=NAME.SYS` | andere DOS-Treiber: wird noch **nicht** geladen, steht als „nicht geladen“ im Protokoll |
| `INSTALL=`, `SHELL=`, `SET ` | wie bei DOS. Ohne `SHELL=` startet `\RD2\RD2.EXE /P`, sonst `COMMAND.COM` |
| `RDKERN=NOXMS` | XMS und DPMI verstecken (zum Testen und bei Programmen, die damit nicht zurechtkommen) |
| `RDKERN=COM1` | Kernprotokoll auch auf COM1 (9600 Baud). Ohne die Zeile rührt der Kern die Schnittstelle nicht an. Gilt an jeder Stelle der Datei |
| `RDKERN=TREIBER` | auch Treiber von selbst laden, die nur im Emulator geprüft sind (Abschnitt „Treiber von selbst laden“) |
| `RDKERN=NEUSTART` | Hält der Kern an (`K32: HALT`), startet er den Rechner nach einer Minute von selbst neu, etwa für ferngesteuerte Rechner. Eine Taste genügt immer |

## Dateien
| Datei | Inhalt |
|---|---|
| `src/k32/LADER.ASM`, `LADER.C` | Lader `RDLADER.SYS`: Dateien suchen, Auswahl, laden, prüfen, Sprung in den Kern |
| `src/k32/K16.ASM` | Kopf von `RDKERN.SYS` und Start ohne Lader |
| `src/k32/START.INC` | gemeinsam für beide: Prozessor, Speicher, A20 |
| `src/k32/KERNNEU.C` | `KERNNEU.EXE`: Kern aufspielen und zurückstellen |
| `ENTRY.ASM`, `KMAIN.C` | GDT, IDT, Umschalten in den V86-Modus und zurück; Speicherverwaltung, Ausgabe |
| `V86.C` | Ausnahmen, Interrupts verteilen, BIOS-Aufrufe des Kerns |
| `DOS.C`, `GERPAR.C` | INT 21h, Programme, Speicherblöcke, CONFIG.SYS, Netzlaufwerke (Redirector); Geräteparameter, DPB |
| `START.C`, `STURZ.C`, `LISTE.C` | Startvermerk; Absturzbericht; Treiber nach `TREIBER.KLS` laden |
| `FS.C` | Sperre um jeden Vorgang des Dateisystems |
| `FAT.C`, `DISK.C` | Dateisysteme mit Zwischenspeicher; Sektoren über BIOS oder Treiber |
| `XMS.C`, `DPMI.C` | Speicher über 1 MB, DPMI-Host |
| `BESITZ.C` | Besitzliste: wem gehören Ports, Leitungen, DMA-Kanäle und Gerätespeicher? |
| `ZEIT.C` | Uhr, Zeitgeber, Nacharbeit nach Interrupts, kleine Speicherstücke |
| `FADEN.C` | Fäden des Kerns, Warten und Wecken, Sperren |
| `KDRV.C`, `drv/*` | Treiberlader, Dienste für Treiber, Kern-API; Aufträge und Platten in `AUFTRAG.C`; Treiber `ATA.K32`, `NE2000.K32`, `EL90X.K32` (Chipteil in `src/drv/EL90X.H`), `USB.K32` |

Bauen: `build.sh` ruft `tools/mkk32.sh`. Ergebnisse in `out`: `RDLADER.SYS`, `RDKERN.SYS`, `KERNNEU.EXE`, `*.K32`, `KNETZ.DRV`.

## Speicher
| Adresse | Inhalt |
|---|---|
| 0 bis 10FFFFh | V86-Aufgabe, linear = physisch, einschließlich HMA |
| 00600h bis 05F0Fh | Einsprünge, DOS-Datenbereich, Laufwerkstabelle, Stapel und Puffer für BIOS-Aufrufe |
| ab 05F10h | Speicherblöcke für Programme |
| C0110000h | Kern (physisch 110000h), darüber der ganze Speicher als Fenster, höchstens 512 MB |
| 10000000h bis 7FFFFFFFh | Speicher der DPMI-Programme |
| 80000000h bis AFFFFFFFh | Gerätespeicher (Bildspeicher, MMIO) |

Bis 4 MB belegt der Kern über 1 MB höchstens 840 KB (samt HMA, ohne Treiber): Zwischenspeicher der Platten 128 KB, 60 Kernseiten. Von 4 bis 8 MB sind es 256 KB und
96 Seiten, darüber 512 KB und 320 Seiten. `test/lader.sh 4mb` prüft die Grenze.
Feste Tabellen holt der Kern beim Start mit `kalloc`. Kleine liegen dabei in den Enden der großen, sonst kostete jede eine volle Seite (4 KB).

XMS und DPMI teilen sich einen Vorrat. Wann der Schreibpuffer der Dateisysteme geleert wird, steht im nächsten Abschnitt.

**Zustand der DOS-Maschine.** Was zum laufenden Programm und seinen Vorfahren gehört (PSP, DTA, letzter Fehler, Kernebenen, wartende Interrupts, Programme im Schutzmodus, Absturzbilder),
steht seit dem 29.12.2026 in einer Struktur `DOSM` (`K.H`), Variable `dm`. Es gibt genau eine Maschine. Noch außerhalb liegen XMS-Handles, HMA, Handletabelle, Port-Tabelle und Bildzustand. Die Trennung ist
Vorarbeit für mehrere DOS-Programme nebeneinander, am Verhalten ändert sie nichts.

## Schreibregeln (`FAT.C`)
Fällt der Strom mitten im Schreiben aus, bleiben Verzeichnisse und FAT brauchbar: schlimmstenfalls gehen Cluster verloren, die ein Prüfprogramm
wieder freigibt, und auf Festplatten die Arbeit der letzten Sekunden. Nie zeigt ein Eintrag auf freie oder fremde Cluster; zwei Ausnahmen, Verschieben
und FAT12, stehen unten.
- Daten gehen sofort auf die Platte. FAT und Verzeichnisse sammelt der Kern über viele Dateien in einem Abschnitt und schreibt sie dann in drei
  Schritten, dazwischen leert er den Schreibcache der Platte (`leeren`): neue Ketten und der Inhalt neuer Ordner; Verzeichnisse; freigegebene Cluster.
- Freigegebene Cluster bleiben bis zum dritten Schritt belegt und werden erst danach neu vergeben. In der Anzeige des freien Platzes zählen sie schon
  mit. Ist die Platte sonst voll, schreibt der Kern den Abschnitt gleich.
- Wird ein Sektor verdrängt, schreibt der Kern vorher alles, was davor kommen muss. Ein Sektor steht nie in zwei Abschnitten.
- Zusätzlich geordnet wird nur, wo es nötig ist: eine Datei oder ein Ordner wächst in einen anderen FAT-Sektor und steht schon auf der Platte, Kürzen
  auf eine Länge über 0, Verschieben (der neue Eintrag steht vor dem Löschen des alten), lange Namen über zwei Sektoren, ein gerade gelöschter Name
  wird an anderer Stelle neu angelegt.
- Verschieben: bei Stromausfall dazwischen gibt es beide Einträge auf dieselbe Kette, bei einem Schreibfehler bleibt der alte, der neue kann auch
  schon dastehen. `DPRUEF.EXE` erkennt das und nimmt einen der beiden Einträge weg.
- Über das BIOS gibt es keinen Aufruf zum Leeren: dort stimmt nur die Reihenfolge, in der die Platte die Daten bekommt.

Wann ein Abschnitt auf die Platte geht:

| Anlass | Laufwerke |
|---|---|
| Schließen, Löschen, Umbenennen, Ordner anlegen oder löschen | nur USB und Disketten: sofort |
| 1 s ohne Änderung, spätestens 5 s nach der ersten | Festplatten |
| AH=68h und 6Ah (das ganze Laufwerk), AH=0Dh, AX=7304h | sofort |
| Programmstart und Programmende | sofort |
| absolutes Lesen und Schreiben (INT 25h, 26h, 7305h), Spuren über 440Dh, INT 13h eines Programms auf diese Platte | sofort, davor; nach INT 26h und 7305h auf Festplatten auch danach |
| Neustart über INT 19h, Port 64h (FEh) und Port 92h; APM-Ausschalten (INT 15h AX=5307h, alle Geräte) | sofort |
| Strg und Alt sind gedrückt | sofort, beim nächsten Tastendruck oder Takt |
| Absturz eines Programms (`K32: ABSTURZ`) | sofort, beim Aufräumen: der Kern selbst ist heil |
| Kern hält an (`K32: HALT`), Ursache außerhalb des Kerns | sofort; steckt das Dateisystem gerade in einem Aufruf des BIOS, nur Platten mit eigenem Treiber |
| Kern hält an, Fehler im Kern oder in einem Treiber | gar nicht: die Platte bleibt, wie sie ist (siehe „Abstürze und Schutz“) |

- Die Zeit prüft der Kern bei INT 21h, beim Warten auf eine Taste, bei INT 2Fh AX=1680h und am Timer, bevor er ihn dem Programm zustellt. So kommt
  auch ein Programm dran, das nur rechnet, auch im Schutzmodus. Nie geschieht es, während DOS, ein INT 13h, ein Treiber, ein
  Interrupt-Behandler oder ein CD-Dienst (INT 2Fh AH=15h, auch aus dem Schutzmodus) arbeitet; über das BIOS auch nicht, wenn das BIOS selbst unterbrochen wurde, außer es
  wartet auf eine Taste. Solange ein Abschnitt geschrieben wird, sind Interrupts gesperrt wie bei jedem Plattenzugriff von `ATA.K32`; braucht die
  Platte länger als 2 ms, stellt der Treiber sie beim Warten wieder zu.
- Gemessen wird mit der Uhr des BIOS. Hält ein Programm sie an, weil es den Timer selbst bedient und das BIOS nicht mehr ruft, zählen die
  Timerinterrupts: nach 1024 ohne Bewegung der Uhr wird geschrieben. Das ist 1 s bei 1000 Hz, aber fast 1 min bei 18,2 Hz.
- Strg+Alt+Entf: das BIOS fängt dann im V86-Modus von vorn an. Trifft es dabei auf einen gesperrten Befehl und steht 40:72 auf 1234h, startet der
  Kern den Rechner selbst neu, statt das Programm als abgestürzt zu beenden. Ein Sprung nach FFFF:0 ohne diesen Merker beendet nur das Programm.
- Scheitert das Leeren des Schreibcaches, gibt es keinen zweiten Versuch: die Platte verwirft den Sektor und meldet beim nächsten Mal Erfolg. Der
  Fehler gilt deshalb für jedes Laufwerk auf dieser Platte, von dem noch etwas im Schreibcache stehen kann.
- Solange der Kern INT 13h für sich ruft, ist InDOS gesetzt, auch beim Programmende über INT 20h und beim Aufräumen nach einem Absturz.
- Springt ein Programm aus INT 24h heraus, statt zurückzukehren, gilt der Fehler mit dem nächsten Dateiaufruf als erledigt (wie bei DOS). Der nächste
  Fehler fragt wieder über INT 24h.
- Endet ein Programm mitten in einem INT 13h, gilt der Aufruf als beendet. Springt es nur heraus und läuft weiter, bekommen bis zu seinem Ende alle
  Aufrufe über das BIOS Fehler 80h. Das bleibt so: Der Kern kann den Sprung nicht sicher erkennen. Ein Interrupt-Behandler, der mitten im Zugriff
  auf einen eigenen Stapel im selben Segment wechselt oder den Stapel des unterbrochenen Programms auslagert und später zurückholt, sieht bis dahin
  genauso aus. Gäbe der Kern die Laufwerke dann frei, liefe das BIOS mitten in einem Zugriff ein zweites Mal an, und Daten könnten verloren gehen.
- Bemerkt der Kern einen Schreibfehler erst dabei, meldet ihn der nächste Aufruf auf dem Laufwerk, auch wenn er nur liest, einmal über INT 24h und mit
  Fehlercode. Offene Dateien, deren Änderungen noch nicht sicher waren, melden danach Fehler 29, auch wenn sie nur zum Lesen offen sind.
- Nicht erkannt wird ein Neustart über Port CF9h oder, aus dem Schutzmodus, über Port 64h und 92h, und Ausschalten über ACPI ohne vorheriges AH=0Dh.
  Gab es davor keine Ruhe, fehlen dann die letzten Sekunden.
- FAT12-Einträge über zwei Sektoren sind nicht unteilbar. Genau dazwischen kann ein Stromausfall eine wachsende Datei hinter ihrem alten Ende beschädigen,
  im schlimmsten Fall zeigt sie dort auf einen fremden Cluster.

- Nach einem endgültigen Schreibfehler in FAT oder Verzeichnis ist eine Festplatte bis zum Neustart nur noch lesbar (Fehler 19). Offene Dateien mit
  verlorenen Änderungen melden Fehler 29. Bei Wechseldatenträgern gilt das nicht für fehlenden Datenträger, Schreibschutz und Wechsel. Ein Fehler in
  einem Datensektor trifft nur den Aufruf, der ihn schreibt; das Laufwerk bleibt beschreibbar.
- Eine unformatierte Partition (Fehler 26) lässt sich mit INT 25h, 26h und INT 21h AX=7305h trotzdem roh lesen und beschreiben, bis zu ihrem Ende. So
  formatiert `RDFORMAT.EXE`.
- INT 13h fremder Programme: der Kern erkennt seine eigenen Aufrufe. Schreibt ein anderes Programm, liest er das Laufwerk neu ein. Ruft ein residentes
  Programm auf, während das BIOS schon für den Kern arbeitet, bekommt es Fehler 80h und muss es wieder versuchen.

### Vermerk „sauber beendet“
Festplatten (nicht Wechseldatenträger) mit eigener Partition und FAT16 oder FAT32 tragen in FAT[1] den üblichen Vermerk: FAT16 Bit 15, FAT32 Bit 27, 1 = sauber, in
allen Kopien der FAT gleich. FAT12 hat keinen.
- Vor dem ersten Schreiben von FAT oder Verzeichnis nimmt der Kern ihn weg und leert den Schreibcache. Er fehlt also in jedem Zustand, in dem auf der
  Platte etwas unstimmig sein kann. Weitere Abschnitte kosten nichts, solange er fehlt.
- Er kommt zurück, wenn alles sicher auf der Platte ist, 5 s nichts geändert wurde und keine Datei mit Änderungen offen ist. Sofort geschieht das bei
  AH=0Dh, AX=7304h, Neustart, Ausschalten, Strg+Alt, vor INT 26h, vor rohem Lesen der FAT (INT 25h, AX=7305h) und bevor ein Programm mit INT 13h
  liest oder schreibt, sofern keine geänderte Datei offen ist. Ist eine offen, liest das Programm die FAT ohne den Vermerk; schreibt es sie erst nach dem
  Schließen zurück, bleibt das Laufwerk bis zu `DPRUEF` als unsauber stehen.
- Fehlte er schon beim Einlesen, bleibt das so, und der Kern meldet beim Start „C: nicht sauber beendet, bitte mit DPRUEF pruefen“ (2 s). Zurück nimmt es
  nur ein Prüfprogramm: `DPRUEF.EXE`, wenn es keine Fehler findet oder alle behoben hat und keine Datei offen ist.
  Nach einem Stromausfall sollte `DPRUEF` laufen, bevor weitergearbeitet wird: War gerade eine Datei verschoben worden, nennen vielleicht zwei Einträge
  dieselben Daten. Solange beide unverändert sind, behebt `DPRUEF` das ohne Verlust; wird einer geändert oder gelöscht, trifft das auch den anderen.
- Nach einem endgültigen Lese- oder Schreibfehler in FAT oder Verzeichnis setzt der Kern ihn bis zum Neustart nicht wieder. Scheitert das Setzen des Vermerks selbst,
  ist FAT-Sektor 0 defekt: Das Laufwerk ist sofort nur noch lesbar. Beides endet auch, wenn ein Programm Sektor 0 oder FAT-Sektor 0
  roh schreiben konnte (`FORMAT`, `DPRUEF`); andere rohe Schreibzugriffe ändern daran nichts.
- Der Vermerk wird immer von der Platte gelesen, nie aus dem Zwischenspeicher zurückgeschrieben. So bleibt gültig, was ein Prüfprogramm einträgt.
- `mtools` weist FAT16 ohne den Vermerk ab („Error reading FAT“); `fsck.fat` meldet „Dirty bit is set“.
- FreeDOS beachtet den Vermerk nicht und ändert ihn nicht.

## Dateisysteme und Dateifunktionen
- **CHS vor LBA:** Über das BIOS lesen und schreiben Startsektoren, Lader, Kern, `RDFORMAT` und `RDFDISK` mit CHS, solange der Zylinder bis 1023 reicht, erst dahinter mit LBA
  (INT 13h/42h, 43h). Grund (28.12.2026, 86Box b9001, Board P55T2P4, Award-BIOS 4.51PG, Platte im Modus „LRG“): 42h liefert ab Sektor 1008 fremde Sektoren und
  meldet keinen Fehler. In den Modi „CHS“ und auf anderen Rechnern stimmen beide Wege überein. Auf echter Hardware nicht nachgeprüft. Mit
  den alten Startsektoren startete der Nachbau nicht, wenn `KERNEL.SYS` weiter hinten lag. Die neuen fragen das BIOS bei jedem Start nach der Einteilung der Platte, die Platte
  darf also den Rechner wechseln (Ausnahme: FAT32 auf einem BIOS ohne LBA). Bestehende Platten bekommen sie erst mit `RDSYS`.
- **FreeDOS** richtet sich nach dem Partitionstyp: 0Ch und 0Eh liest es mit LBA, im Nachbau also falsch. `RDFDISK` vergibt diese Typen nur, wenn die
  Partition über Zylinder 1023 hinausreicht. Fremd angelegte Partitionen mit diesen Typen bleiben auf einem solchen BIOS mit FreeDOS gefährdet.
Maßstab ist FreeDOS, verglichen Funktion für Funktion.

- **Ein Diskettenlaufwerk** bedient A: und B:. Welcher Buchstabe gilt, steht bei 0:504h. Trifft ein Zugriff den anderen, ruft der Kern INT 2Fh AX=4A00h
  (CX=0, DH = Laufwerk, das kommen soll, DL = bisheriges). Kommt CX=FFFFh zurück, hat ein Programm gefragt; sonst fragt der Kern auf dem Schirm und
  wartet auf eine Taste. Esc bricht den Zugriff ab, G heißt „dieselbe Diskette für beide Buchstaben“. Mit AX=440Fh meldet ein Programm, dass es
  selbst gefragt hat; dann fragt der Kern nicht.
  - Antwortet der Behandler von 4A00h dazu mit BX=5244h, sagt AX, ob der Benutzer bestätigt (1) oder aufgibt (0, Fehler 21). Dann erscheint nie Text, auch
    nicht bei falscher Diskette. So macht es RD2: Es zeigt seinen Kasten, auch wenn ein Programm Dateien auf A: und B: zugleich offen hat oder DOS selbst
    ruft. Der Behandler ruft kein DOS, und InDOS ist währenddessen gesetzt. Er läuft auf dem Stapel des RD2-Kerns: der von DOS (384 Bytes) wäre zu knapp.
  - Nach jedem Wechsel vergleicht der Kern Startsektor, FAT und Wurzelverzeichnis mit dem, was er von der Diskette dieses Buchstabens weiß. Liegt noch die
    andere darin, fragt er erneut; passt sie zu keiner offenen Datei, kommt Fehler 34 oder 21, geschrieben wird nichts. Offene Dateien beider Disketten
    bleiben gültig.
  - Nach der Antwort G leert `COPY A:X B:X` die Datei nicht (anders als bei FreeDOS): Was ein Programm über einen Buchstaben abgefragt, aber noch nicht
    gelesen hat, leeren 3Ch und 16h über den anderen nicht (Fehler 32). Löscht ein Programm das Ziel vorher mit 41h, schützt das nicht.
- **Partitionen:** C: ist die aktive primäre Partition, ohne aktive die erste. Bis zu acht Platten über das BIOS, mit Treibern bis zu 16. Eine Kette logischer Laufwerke, die sich im Kreis
  dreht, bricht der Kern ab.
- **Beschädigte Dateisysteme:** Die Größe laut Startsektor wird auf Partition und FAT begrenzt; ein unsinniger Startsektor gilt als unformatiert (Fehler 26).
  Zeigt ein Eintrag auf einen Cluster, den es nicht gibt, meldet der Zugriff Fehler 31. Verzeichnisketten im Kreis enden.
- Ist ein Sektor der ersten FAT nicht lesbar, nimmt der Kern die zweite. Bei FAT32 ohne Spiegelung gilt nur die FAT aus dem Startsektor; eine unbekannte Fassung
  nimmt er nicht an.
- **Geräte:** `NUL`, `CON`, `AUX`, `PRN`, `CLOCK$`, `COM1` bis `COM4`, `LPT1` bis `LPT3` gibt es in jedem vorhandenen Ordner, auch mit Endung und für
  `IF EXIST ORDNER\NUL`. Anlegen als Ordner und Umbenennen darauf weist der Kern ab.
- **FCB** (0Fh bis 17h, 21h bis 24h, 27h, 28h): auch erweitert, mit Platzhaltern und für den Datenträgernamen. Höchstens 24 Dateien bleiben zugleich
  offen; der Kern schließt dann die am längsten unbenutzte und öffnet sie bei Bedarf wieder. Auf Netzlaufwerken und CDs ebenso; lässt sich eine Datei nur zum
  Lesen öffnen, scheitert erst das Schreiben. Den Datenträgernamen ändern sie dort nicht.
- **INT 23h:** Kehrt der Behandler mit IRET zurück, beginnt der Aufruf von vorn; mit RETF und CF=1 endet das Programm. Er darf auch herausspringen: InDOS
  steht vorher auf 0, und Gesammeltes geht wie sonst auf die Platte.
- **INT 24h** läuft auf dem Stapel des Programms, darunter liegen wie bei DOS die neun Register des Aufrufers; 59h nennt schon den neuen Fehler. Drucker und
  andere Geräte melden Fehler mit gesetztem Bit 7 in AH und BP:SI auf dem Gerätekopf. Ohne Behandler gilt „Fehler melden“.
- **Strg+C** bemerken alle Zeichenfunktionen (01h bis 0Ch außer 06h und 07h, 3Fh und 40h auf CON) bei Ein- und Ausgabe, mit `BREAK ON` (33h) jeder Aufruf. **Strg+Pause** (INT 1Bh)
  wirkt ebenso. Schutzmodusprogramme bekommen INT 23h und 24h über 0205h.
- **Zeileneingabe** (0Ah, CON): F1, F2, F3, F4 und F5 arbeiten mit der vorigen Zeile. Ist die Eingabe umgeleitet, liest 0Ah aus der Datei. Tabulatoren rücken bei
  der Ausgabe auf die nächste Achterspalte.
- **Drucker:** beim Start setzt der Kern jeden Anschluss zurück (INT 17h AH=01h). Wiederholt INT 24h nach einem Fehler, geht es beim nächsten Zeichen weiter.
- **Programme:** 4B01h eignet sich für Debugger, der Stapel jedes INT 21h steht in PSP:2Eh. Mit EXEPACK und ähnlich gepackte
  Programme laufen auch ganz unten im Speicher, weil jedes Programm mit ausgeschaltetem A20 beginnt (siehe unten); `LOADFIX` ist nicht nötig.
  Eine Überlagerung (4B03h) darf den eigenen Parameterblock überschreiben, so lädt sich DOS/4GW.
- **CALL 5** im PSP geht über 0:C0, bei eingeschaltetem A20 nur, solange kein Programm die HMA belegt.
- **52h:** die Kette der DPB (A: bis K:, jedes Laufwerk ein Eintrag) und der offenen Dateien (22 Einträge mit Name, Länge, Position und Besitzer) sind nur zum Lesen
  da: der Kern schreibt sie bei jedem 52h neu und liest sie nie.
- 36h meldet höchstens 64 Sektoren je Cluster, also höchstens 2 GB. MKDIR nimmt Pfade bis 66 Zeichen. 65h liefert die Tabellen für Codeseite 437.
- Anders als FreeDOS: `C:\ORDNER\` ist bei MKDIR und RMDIR erlaubt; Löschen und Neuanlegen einer offenen Datei meldet Fehler 32; ein voller Wurzelordner meldet 5 statt 4;
  `Q:\NUL` ohne Laufwerk Q: meldet 3. Dateisperren (5Ch) melden Fehler 1 wie FreeDOS ohne `SHARE`.
- **Sperre (A4b2, 30.12.2026, `FS.C`):** Um jeden Vorgang des Dateisystems liegt eine Sperre. Ruft ein residentes Programm aus einem Interrupt INT 21h mit einer Datei,
  während der Kern mitten in einem Dateizugriff steckt, bekommt es sofort Fehler 32 (CF=1), ohne INT 24h und ohne dass der unterbrochene Aufruf etwas davon merkt. Es
  wartet nie. Unter DOS ist so ein Aufruf ohnehin verboten (InDOS), dort zerstört er Daten; bis A4b1 kam er bis an den Zwischenspeicher.
  - Was keine Dateien braucht (Datum, Version, Vektoren, Speicher, Bildschirm, Handles auf Geräte), geht auch dann.
  - INT 24h und INT 28h kommen erst, wenn die Sperre frei ist. Während der Frage nach der anderen Diskette (INT 2Fh AX=4A00h) ist sie offen: Der Behandler darf Dateien lesen.
  - Es ist eine Sperre für alle Laufwerke, denn sie teilen sich Puffer und Listen. Jeder Aufruf nennt sein Laufwerk, damit sie sich später teilen lässt.
  - Endet ein Programm mitten in einem Vorgang, gilt wieder der Stand vor seinem Start. INT 13h fremder Programme behandelt der Kern wie bisher.
  - Gesammelte Änderungen schreibt weiter die DOS-Maschine, kein Faden: Nur mit DMA (`ATA.K32` an Intel PIIX) gewänne ein Faden Zeit, ohne DMA niemand.

## Abstürze und Schutz
- **Ein Programm stürzt ab** (verbotener Befehl, Zugriff außerhalb, Division durch 0, Sprung in die Einsprünge des Kerns, zerstörter Stapel): der
  Kern beendet nur dieses Programm und alles, was es gestartet hat, mit Code 255. Er schließt die Dateien, gibt Speicher, XMS und DPMI frei und stellt
  den Stand vor dem Start wieder her: Vektoren (außer denen noch lebender residenter Programme), Einsprünge, BIOS-Daten, PSP des Aufrufers, Bildmodus,
  Tastatur, Zeitgeber, Interrupt-Masken und DMA. Eine zerstörte Speicherkette wird repariert. Auf dem Schirm stehen Name, Ursache und Adresse, im
  Protokoll dazu die Register (`K32: ABSTURZ`). Die Uhrzeit kann um die Zeit nachgehen, in der das Programm den Zeitgeber verstellt hatte.
- **Ein Programm endet und lässt Vektoren stehen**, die in seinen eigenen Speicher zeigen (etwa nach „Divide error“): Der Kern setzt sie auf den Stand
  vor dem Programm. DOS tut das nicht, dort läuft der nächste Tastendruck in freien Speicher. Residente Programme sind nicht betroffen. Das gilt
  nur für INT 00h bis 77h: Darüber (0:200h bis 3FFh) legen kleine residente Programme ihren Code ab.
- **`LOCK` vor einem unpassenden Befehl** überspringt der Kern wie ein 8088, statt das Programm zu beenden.
- **RD2 stürzt ab**: der Rest von `RD2.EXE` (`/P`) wartet auf eine Taste und startet neu. Trifft es auch ihn, startet der Kern die Oberfläche neu, nach
  dem vierten Mal nur noch `COMMAND.COM`.
- **Der Kern oder ein Treiber stürzt ab**: `K32: HALT`, der Rechner hält an. Die Meldung erscheint im Textmodus, auch aus einem Grafikmodus,
  mit den letzten Zeilen des Protokolls und dem Interrupt, dessen Behandler gerade lief. Eine Taste startet den Rechner neu, mit `RDKERN=NEUSTART`
  geschieht das nach einer Minute von selbst. Vorher schaltet der Kern an allen PCI-Geräten die Zugriffe auf den Speicher ab.
  Unter dem Kernstapel liegt eine Schutzseite, ein Doppelfehler hat einen eigenen Stapel.
- **Was dann noch auf die Platte geht:** Jeder Stand zwischen zwei Abschnitten passt zusammen, die Platte ist also ohne weiteres Schreiben immer
  heil. Deshalb gilt: Liegt der Fehler im Kern oder in einem Treiber (auch jeder Doppelfehler), sind seine Puffer nicht mehr vertrauenswürdig, und
  er schreibt nichts mehr, auch nicht vom Timer aus; die letzten Sekunden fehlen. Liegt die Ursache außerhalb, schreibt er alles, auch Länge und
  Anfang noch offener Dateien. Vorher nimmt er residenten Programmen die BIOS-Vektoren und stellt den Interruptcontroller zurück. Scheitert dabei
  etwas, steht es in der Meldung.
- Ein residentes Programm, das in einem Interrupt abstürzt, nimmt das Vordergrundprogramm mit und bleibt selbst geladen: Speicher, geerbte Dateien und
  seine Interrupt-Masken bleiben, auch wenn es gerade seine eigene PSP eingestellt hatte. Stürzt es bei jedem Takt ab, bis auch die Oberfläche nicht
  mehr läuft, hält der Rechner an. Trifft es dabei den Kern, während er das vorige Programm aufräumt, schreibt er dessen Dateien ohne die Haken residenter
  Programme zu Ende und hält erst dann an. Ein Schutzmodusprogramm kann nicht resident bleiben: mit seinem Ende gibt der Kern DPMI frei.
- Warten beim Eintritt in den Kern mehrere Interrupts zugleich, bekommt das Programm sie nacheinander, den wichtigsten zuerst: der Behandler kehrt dann über
  einen Einsprung des Kerns (`S_REST`) zurück, der den nächsten zustellt. Vorher blieb der unwichtigere liegen, solange das Programm nur mit HLT wartete: auf
  langsamen Rechnern fielen so Tastatur und Paketempfang (`NE2000.COM`) gelegentlich ganz aus.
- XMS-Blöcke eines ordentlich beendeten Programms bleiben wie unter DOS belegt. Nur ein Absturz gibt sie frei.
- **DPMI**: Zeiger von Programmen (INT 31h, Stapel, Rückruf) prüft der Kern auf Segmentgrenze, vorhandene Seite und Benutzerrecht (Fehler 8021h). 0502h und
  0503h nehmen nur eigene Blöcke. 0800h bildet Karten ab (Bildspeicher, Voodoo), aber weder Hauptspeicher ab 1 MB noch Bereiche, die ein Treiber
  abgebildet hat (Fehler). 0E00h meldet den Koprozessor nur, wenn einer da ist.
- INT 15h/87h und XMS erreichen über 1 MB nur eigene XMS-Blöcke und die HMA, 0Bh prüft Versatz und Länge. INT 25h/26h und 3Fh/40h enden bei 10FFFFh.
- Treiberspeicher und Gerätespeicher der Treiber sind für Programme nicht sichtbar. Scheitert der Start eines Treibers, nimmt der Kern Speicher,
  Abbildungen, IRQ, DMA und Busmaster zurück, die der Treiber über die Dienste geholt hat.
- 0501h vergibt so viele Blöcke, wie Speicher da ist, höchstens 4096 (Rechner mit 8 MB rund 640, mit 16 MB rund 1150). 0503h verkleinert und vergrößert
  am Ort oder hängt Seiten um, kopiert also nicht. 0B00h bis 0B03h setzen echte Haltepunkte. 0E01h mit EM=1 gibt dem Programm Ausnahme 7 für eine eigene
  Nachbildung. Ausnahmen 0 bis 5 und 7 ohne Behandler aus 0203h gehen an den aus 0205h.
- Nicht geschützt: Ports (IOPL 3), der Speicher anderer Programme unter 1 MB, `CLI` mit Endlosschleife.

## Seltene Befehle und der Interruptcontroller
- Im V86-Modus und in Schutzmodusprogrammen bildet der Kern nach: INT n mit Vorsätzen, LMSW, CLTS, INVD, WBINVD, MOV CRn, MOV DRn, RDMSR, WRMSR, RDTSC (der Pentium MMX lässt es im V86-Modus nicht zu, `test/cr4.sh`), IN, OUT, INS und OUTS auf
  den Ports 64h und 92h. CRn und DRn sind dabei nur vorgespielt: Haltepunkte aus dem V86-Modus lösen nichts aus. Der Einzelschritt (TF) hält auch nach diesen Befehlen.
- `CLI` und `HLT` hält den Rechner an wie ohne Kern, Gesammeltes geht vorher auf die Platte.
- Der Kern legt die Hardwareinterrupts auf 50h und 70h. Stellt ein Programm den Controller um (üblich sind 08h und 70h), merkt es der Kern am nächsten Interrupt, stellt
  ihn zurück und liefert von da an, wohin das Programm wollte. Die Ports 20h, 21h, A0h und A1h bleiben dafür frei, ein EOI kostet also nichts. Unbemerkt bleibt nur eine
  Umstellung auf genau 50h, und das Programm liest seine eigenen Register nicht zurück.

## Treiber (`sdk/RD2K32.H`)
Ein Treiber ist flacher 32-Bit-Code im Kern. Er exportiert `TreiberStart(const KDIENST *d, const char *zeile)` und meldet über die Dienste
Platten und Netzkarten an. Die Dienste umfassen Speicher, DMA-Puffer, Gerätespeicher, IRQ (auch geteilt), ISA-DMA, Warten und PCI.
Gebaut wird mit `wcc386` und `tools/rdkmod.py`, Muster in `src/k32/drv`.

**Fristen:** `warte`, `luft` und `warteauf` eicht der Kern beim Start dreimal und nimmt den größten Wert. `luft` und `warteauf` richten sich zusätzlich nach der Uhr und
enden nie vor der verlangten Zeit. Bis zum 30.12.2026 gab es nur eine Messung von 10 ms: Stockte der Rechner dabei, waren alle Fristen bis zum Vierfachen zu kurz, und ein
gesundes Laufwerk galt als „nur noch lesbar“. Diese Meldung nennt jetzt auch den DOS-Fehler.

- **Ein Treiber läuft in Ring 0 mit allen Rechten und ohne Schutz.** Ein Fehler darin hält im besten Fall den Rechner an, im schlechtesten schreibt er
  in den Kern, in fremde Programme oder an die falsche Stelle der Platte. Der Kern prüft beim Laden nur, ob die Datei heil und ein Treiber ist, nicht,
  was er tut. Nur Treiber laden, deren Herkunft klar ist.
- Vertrag 1.2 (`KD_HAT` prüft, ob der Kern einen Dienst kennt; Treiber für 1.0 und 1.1 laufen unverändert):
  - `ende`: der Kern ruft den Treiber vor Neustart (INT 19h im Kern, Port 64h FEh, Port 92h Bit 0, Strg+Alt+Entf über den Kern) und Ausschalten
    (APM 5307h) genau einmal, der jüngste zuerst, nachdem er selbst alles geschrieben hat. `USB.K32` hält darin alle Controller an, auch mitten in der
    Suche; sonst schriebe ein laufender Controller nach dem Neustart weiter in den Speicher. Bei `K32: HALT` ruft der Kern niemanden mehr.
    Schaltet ein Programm im Schutzmodus über die Ports neu, sieht der Kern das nicht.
  - `takt`: regelmäßiger Aufruf im Raster von 55 ms, bis acht Stück. Läuft wie ein IRQ-Behandler.
  - Noch keine Geräteklassen gibt es für CD, Klang, Bild und Eingabe, und ein Treiber lässt sich nicht entladen.
- Vertrag 1.3 (29.12.2026, `src/k32/ZEIT.C`; Treiber für 1.0 bis 1.2 laufen unverändert):
  - Uhr `us` und `ms`: läuft nie rückwärts. Quelle ist der TSC, beim Start dreimal gegen den Zeitgeber geeicht. Ohne TSC (386, 486), oder wenn er
    sich als stehend erweist (manche Prozessoren halten ihn mit HLT an), zählt der Kern mit Zähler 0 des Zeitgebers. Dann gehen 40h und 43h durch die
    Portfalle, damit der Kern den Teiler auch kennt, wenn ein Programm ihn umstellt.
  - Grenze ohne TSC: Programme im Schutzmodus (DPMI) laufen an der Falle vorbei. Solange der Kern den Teiler deshalb nicht kennt, richtet er sich nach
    der BIOS-Uhr (0046Ch). Die Uhr ist dann grob und geht eher nach als vor: Eine Frist läuft später ab, nicht zu früh. Verlorene
    Interrupts des Zeitgebers fehlen der Uhr ebenso.
  - Nacharbeit `einreihen`, `nachaus`, `nachhalt`: Ein IRQ-Behandler reiht eine Funktion ein. Sie läuft gleich nach dem Interrupt mit offenen Interrupts auf
    eigenem Stapel und nie verschachtelt. Verboten sind darin Warten, Platten, DOS und BIOS; Aufrufe von Platten, Netz und `wechsel` weist der Kern ab.
    Läuft ihr Stapel über, hält der Kern mit Meldung an (Schutzseite).
  - Zeitgeber `zeitan`, `zeitaus`, `zeitauswarten`: Aufruf als Nacharbeit, nie zu früh, höchstens einen Systemtakt zu spät (55 ms, unter RD2 7 ms).
  - `klein`: Stücke bis 2016 Bytes, genullt, zurück mit `frei`. Nicht für DMA.
  - Meldet `TreiberStart` einen Fehler, nimmt der Kern Nacharbeit, Zeitgeber und kleine Stücke dieses Treibers selbst zurück.
  - Noch offen: Die IRQ-Behandler selbst laufen weiter auf dem Stapel, den sie unterbrochen haben.
- Vertrag 1.4 (29.12.2026, `src/k32/BESITZ.C`; ältere Treiber laufen unverändert): die **Besitzliste**.
  - `nimm(art, ab, n, flags)` und `gib(art, ab)`: Ein Treiber nimmt Ports (`KN_PORT`) und Gerätespeicher (`KN_SPEICHER`), bevor er sie anfasst. Gehört
    etwas davon schon jemandem, bekommt er 1, und das Protokoll nennt beide: `K32: Port 300-31F fuer NE2000.DRV abgelehnt, gehoert NE2000.K32`.
  - Leitungen und ISA-DMA-Kanäle trägt der Kern selbst ein (`irqan`, `dmaan` bis `dmaaus`). Teilen geht nur, wenn beide es erlauben.
  - Dem Rechner gehören Interruptbausteine, Zeitgeber, Tastatur, Echtzeituhr, DMA-Bausteine, PCI-Konfiguration, DMA 2 (Diskette) und der Hauptspeicher.
  - Programme melden sich mit INT 2Fh AX=D720h (nehmen) und D721h (zurückgeben), ES:DI zeigt auf 32 Bytes: Art, Flags (je 16 Bit), Anfang, Länge (je 32 Bit),
    Besitzer, frei (je 16 Bit), Name (16 Bytes, mit 0 am Ende). AX = 0, 5 (belegt, der Block nennt dann den Besitzer), 13 (unsinnig oder Liste voll), 18
    (D721h: gehört dem Rufer nicht). D722h liest Eintrag BX, 18 = keiner mehr. Besitzer: 1 bis 16 Kerntreiber, FFFFh der Rechner, sonst die PSP.
    Bit 5 in CX von D700h sagt, dass es die Liste gibt. In RD2 übernimmt das `RDTREIB.MOD` (docs/HARDWARE.md).
  - Endet ein Programm, stürzt es ab oder scheitert ein Treiberstart, verschwinden die Einträge von selbst. Residente Programme behalten sie.
  - **Grenze:** Die Liste sperrt nichts. DOS-Programme und Treiber, die sie nicht kennen (auch `SB.DRV`), greifen weiter ungefragt zu. Platz ist für 96 Einträge.
- Vertrag 1.5 (29.12.2026, `src/k32/FADEN.C`; ältere Treiber laufen unverändert): **Fäden**.
  - `faden` startet eine Funktion als Kernarbeit mit eigenem Stapel (8 KB, darunter eine Schutzseite). Sie darf warten, ohne dass das Programm steht. Zahl der Fäden:
    so viele, wie Speicher da ist, je 12 KB. Kehrt die Funktion zurück, ist der Faden zu Ende und sein Speicher frei.
  - Umgeschaltet wird nie zwangsweise. Ein Faden läuft, bis er wartet, abgibt oder endet. Er kommt dran: im Leerlauf, während ein Treiber in `luft` oder `warteauf` ist, und auf dem Weg
    zurück ins Programm. Rechnet das Programm nur, geschieht das mit jedem Interrupt, also spätestens nach 55 ms.
  - `harre` und `wecke`: warten, bis jemand weckt, auch aus einem Interrupt. Nachsehen und Schlafenlegen ist eins, ein Wecken dazwischen geht nicht verloren.
  - `sperr` und `entsperr`: Wer die Sperre schon hat, bekommt sie kein zweites Mal. Das gilt auch für einen Aufruf, der während des eigenen `luft` von oben kommt: Er würde sonst ewig warten.
  - Endet das Programm, während ein Treiber in `harre` oder mit einer Sperre in `luft` ist, rechnet der Treiber zu Ende, danach endet das Programm (zweistufiges Beenden, wie schon bei `luft`).
  - Fäden rufen kein DOS und kein BIOS und melden keine Laufwerke an. Läuft ein Stapel über, hält der Kern an und nennt den Faden. Noch benutzt kein ausgelieferter Treiber Fäden.
  - Das Dateisystem hat eine eigene Sperre (`FS.C`, siehe Dateisysteme und Dateifunktionen). Fäden dürfen es nicht benutzen.
- Schnittstelle 1.6 (30.12.2026, `src/k32/TREIBER.C`, `GERAET.C`, `PRUEF.C`; Treiber mit dem Kopf `RDK1` laufen unverändert): **Lebenslauf und Geräteliste**. Vorläufig, bis echte Treiber sie benutzen.
  - Kopf `RDK2`: Name, Fassung, benötigte Gebiete, Passliste und Prüfsumme über die ganze Datei. Der Kern gibt genau so viel BSS, wie der Treiber braucht (`RDK1`: immer 64 KB dazu), und
    nennt im Protokoll den Grund, wenn er eine Datei ablehnt. Gebaut wird mit `RDK0.ASM -dZWEI` und `tools/rdkmod.py`, Beispiel: `test/k32/TESTL.C`.
  - `KDIENST` bekommt mit `schnittstelle(gebiet, fassung)` den letzten Dienst. Neues liegt in Gebieten mit eigener Fassung, bisher Gebiet 3 (Geräte).
  - Der Kern ruft je Gerät `pruefe`, `start`, `ruhe`, `weiter`, `weg`, `ende`, `abfragen` und `schalter`. Alle außer `abfragen` laufen in einem Faden mit Frist: `start` 30 s, `TreiberStart` und `weiter` 10 s,
    `ruhe`, `ende` und `schalter` 5 s, `pruefe` 3 s. Danach geht es ohne den Treiber weiter. **Grenze:** Das hilft gegen Warten, nicht gegen eine Schleife, die nie abgibt.
    Für `weiter` nach einem misslungenen Ausschalten sowie für `weg` und das folgende `ende` gibt es keine Frist, sie laufen im Hintergrund.
  - `platte`, `wechsel` und `netz` sind auch aus `start` erlaubt: Die wartende DOS-Maschine erledigt sie für den Faden.
  - Beim Entladen nennt der Kern, was der Treiber nicht zurückgegeben hat, und räumt es weg. Festplattentreiber bleiben geladen, Wechsellaufwerke, solange dort Dateien offen sind.
  - Geräteliste: 64 Bytes je Gerät, eine Seite für 64 Geräte, höchstens 1024. PCI trägt der Kern beim ersten Gebrauch ein, ISA- und USB-Geräte nennt der Treiber. Die Besitzliste nennt im früher freien Feld die
    Nummer des Geräts.
  - INT 2Fh: AX=D707h entlädt (DS:SI Name mit Endung), D708h schaltet (BX Gerät, DS:SI `NAME=WERT`), D709h stellt den Prüfmodus, D70Ah startet geordnet neu (BX=1) oder bereitet das Ausschalten vor (BX=2),
    D723h liest Eintrag BX der Geräteliste nach ES:DI (64 Bytes, 18 = keiner mehr). Bit 6 in CX von D700h sagt, dass es sie gibt.
- **Aufträge, DMA-Speicher, Platten** (A4b1, `src/k32/AUFTRAG.C`, Gebiete 1, 2 und 5 der Schnittstelle 1.6, vorläufig):
  - Der Kern legt den Auftrag an, der Treiber meldet ihn genau einmal fertig, auch nach einem Abbruch. Bis dahin gehört der Puffer dem Gerät, und nichts wird wiederholt. Eine zweite, verspätete oder
    fremde Fertigmeldung steht im Protokoll und bleibt ohne Wirkung.
  - Läuft die Frist ab (der Treiber nennt sie, sonst 30 s; bis zum nächsten Erfolg höchstens 5 s), folgen Abbrechen, Gerät und Controller zurücksetzen. Hilft nichts, nimmt der Kern der Karte den
    Busmaster und meldet die Platte bis zum Neustart ab. Sie geht dann auch nicht an das BIOS zurück: Niemand weiß, in welchem Zustand sie ist.
  - Direkt in den Speicher eines Programms überträgt nur eine PCI-Karte, der der Kern den Busmaster nehmen kann. Alle anderen benutzen einen Zwischenpuffer des Kerns, der notfalls liegen bleibt.
  - `dmahol` liefert Speicher nach Ausrichtung, Grenze, höchster Adresse und Stückzahl, `stuecke` die Liste zu vorhandenem Speicher.
  - **Kurzer Weg:** Ein Treiber mit `sofort` bedient den Zugriff ohne Auftrag. So arbeitet `ATA.K32` mit PIO. Mit DMA gibt er den Zugriff mit `KPL_AUFTRAG` als Auftrag zurück.
    Meldet ein Treiber `KPL_NOT`, ruft der Kern `sofort` mit `KPB_NOT`, wenn kein Auftrag möglich ist: beim Retten nach einem Kernfehler, im Interrupt und in einem Faden. Der Treiber muss dann alles ohne Interrupt erledigen.
  - Ein IDE-Anschluss ist ein ISA-Gerät, der Busmaster gehört dem PCI-Controller darüber (`eltern`). Der Kern nimmt ihn dort weg, wenn eine Platte nicht mehr antwortet.
  - **Noch nicht:** mehrere Aufträge zugleich, Rückruf beim Fertigmelden, Platten ohne BIOS-Nummer, andere Sektorgrößen.
- **Ein Abschluss für alle Wege** (`v86_schluss`): INT 19h, Strg+Alt+Entf, Port 64h und 92h, Sprung nach FFFF:0, APM und D70Ah. Erst schreiben die Dateisysteme, dann ruhen die Geräte, der jüngste Treiber zuerst, aber jedes Gerät erst nach denen, die an ihm hängen (`eltern`),
  zusammen höchstens 15 s. Vor einem Neustart nimmt der Kern jedem Gerät, dem ein Treiber den Busmaster gegeben hat, diesen wieder weg und hält ISA-DMA an. Schaltet der Rechner nicht ab, laufen die Geräte nach 3 s weiter.
  - Für FFFF:0 liegt die letzte Seite des BIOS (FF000h bis FFFFFh) als Kopie im RAM, an FFFF0h steht dort `F4` statt `EA`. Ein Programm, das genau dieses Byte liest, sieht den Unterschied.
- **Prüfmodus** `RDKERN=PRUEF` in `CONFIG.SYS`, ab 8 MB, nur zur Fehlersuche: füllt freigegebenen Speicher des Kerns und der Treiber mit CCh und meldet einmal je Treiber Dienste im falschen Zusammenhang, Interrupts über 0,5 ms,
  Nacharbeit über 5 ms, Fäden über 20 ms am Stück und Sperren in wechselnder Reihenfolge. D709h mit BX=n lässt bei jedem folgenden Laden die n-te Anforderung scheitern, 0 schaltet das ab; DX nennt, wie viele es beim letzten Laden waren.
- Laden: Ein Treiber gleichen Namens läuft nur einmal (Fehler 5), beschädigte Dateien lehnt der Kern ab (Fehler 11), AX=D703h während DOS arbeitet
  ebenfalls (Fehler 21).
- Leitungen: Quittiert 1000-mal niemand einen Interrupt, sperrt der Kern die Leitung. Hängt ein DOS-Programm seinen Behandler später ein, bekommt es
  die Interrupts trotzdem. Einen Behandler, den ein DPMI-Programm nur im Schutzmodus einhängt, erkennt der Kern dabei nicht.
- ISA-DMA: `puffer` liefert bis 64 KB ohne 64-KB-Grenze darin. `dmaaus` unterscheidet auch bei vollen 64 KB „fertig“ von „nie begonnen“.
- `ATA.K32`: IDE-Platten per PIO, LBA28 und LBA48. Seit A4b1 mit dem Kopf `RDK2`; ein Kern bis A4a lehnt diese Fassung ab, die Platte bleibt dann beim BIOS. Das BIOS wird für eine Platte erst abgelöst, wenn drei verglichene Sektoren gleich und
  die Zuordnung eindeutig ist. INT 13h auf diese Platte beantwortet danach der Treiber.
  Eine Platte darf bis 30 s zum Anlaufen brauchen. Nach einer Zeitüberschreitung wartet der Treiber nur noch 2 s, bis wieder ein Befehl gelingt.
  Währenddessen laufen Uhr und residente Programme weiter; greift eines davon auf eine Platte zu, bekommt es Fehler 80h.
  Tasten kommen erst an, wenn die Platte fertig ist, spätestens nach 10 s je Zugriff: Strg+Alt+Entf startet sonst mitten im Schreiben neu.
  Seit 31.12.2026 gilt das auch für Festplatten, die über das BIOS laufen, solange der Kern Gesammeltes schreibt (`kdrv_tastfat`). Vorher fehlten nach
  Strg+Alt+Entf in etwa 5 bis 12 % der Läufe unter Last frisch geschriebene Dateien (QEMU, SeaBIOS), danach in keinem von 200. Nicht abgedeckt ist die Taste
  mitten in einem Schreibbefehl des Programms selbst.
- **Geräte an Geräten** (B2, 30.12.2026): Der Abschluss geht nach der Geräteliste, damit eine Platte ihren Schreibcache noch über die Karte leeren kann. Ein Treiber lässt sich nicht entladen, solange
  ein Gerät eines anderen Treibers an seinem hängt.
- **Schichten** (B2, 30.12.2026, vorläufig): Ein Treiber kann ein Gebiet liefern (`KGRUND.bieten`), zuerst Gebiet 6 (`SCSI.K32`) und 7 (`USB.K32`). Wer es braucht, ruft `schicht` aus `start`; der Kern lädt die Datei aus dem Ordner
  des Rufers nach. Beide Dateien gibt es für diesen Weg noch nicht, geprüft ist er mit Testtreibern. Eine benutzte Schicht lässt sich nicht entladen.
  - Geräte, die beim Laden genannt werden, startet der Kern, sobald der äußere Treiber fertig ist, und wiederholt das, bis nichts Neues kommt: Bus, dann Laufwerke. Erst danach folgt die nächste Zeile aus `CONFIG.SYS`.
  - Mit `KGN_FREI` ist ein Gerät für einen anderen, schon geladenen Treiber, der es in der Passliste hat. Einen fehlenden lädt der Kern dafür noch nicht.
  - `schicht` wartet und läuft deshalb ohne die Hülle, unter der kurze Dienste mit gesperrten Interrupts arbeiten.
- **DMA in `ATA.K32`** (B1, 30.12.2026), nur an Intel PIIX (8086:1230), PIIX3 (7010) und PIIX4 (7111); jeder andere Chipsatz bleibt bei PIO:
  - Der Treiber stellt nichts am Chipsatz um. Er übernimmt die Zeitwerte des BIOS und wählt dazu die Betriebsart: am PIIX und PIIX3 Multiword-DMA, am PIIX4 nur UDMA.
    Multiword-DMA kann den PIIX4 anhalten (Intel, Erratum 10). Mit dem Chipsatz 450NX, ohne LBA oder neben einem CD-Laufwerk am selben Anschluss gibt es kein DMA.
  - Vorher liest er zweimal 64 KB mit DMA, vergleicht sie mit PIO und verlangt den Interrupt. Weicht etwas ab, bleibt es bei PIO. Im Protokoll steht das Ergebnis je Platte.
  - DMA gilt ab 4 KB je Zugriff, kleinere Zugriffe gehen mit PIO. Scheitert ein Zugriff mit DMA, wiederholt ihn der Treiber mit PIO. Nach drei solchen Fällen oder einem Zugriff ohne Ende bleibt die Platte bis zum Neustart bei PIO.
  - Abschalten: `DEVICE=ATA.K32 /PIO`.
  - Geprüft nur in QEMU und 86Box, **noch nicht auf echter Hardware**.
  - Messung in 86Box am 30.12.2026 mit `KMESS`, Datei 1 MB, Mittel in KB/s, keine Takte verloren. PIIX3: Board P/I-P55T2P4, Award-BIOS, Pentium MMX 233, Multiword-DMA 2.
    PIIX4: Board AN430TX, PhoenixBIOS 4.0 vom 03.03.1998, Pentium MMX 200, UDMA:

    | | PIIX3 DMA | PIIX3 PIO | PIIX4 UDMA | PIIX4 PIO |
    |---|---|---|---|---|
    | Lesen, Block 4096 | 11721 | 1773 | 11564 | 1834 |
    | Lesen, Block 32768 | 14243 | 9851 | 24099 | 9671 |
    | Schreiben, Block 4096 | 10460 | 21838 | 10239 | 19049 |
    | Schreiben, Block 32768 | 12711 | 22095 | 19777 | 19500 |

    PIO schreibt in 86Box schneller, als PIO 4 auf echter Hardware kann (16,6 MB/s). Ob DMA beim Schreiben kleiner Blöcke wirklich langsamer ist, muss ein echter Rechner zeigen, ebenso die gesparte Rechenzeit.
- Prüfen ohne Lesen in den Speicher (INT 13h AH=04h und 44h an einer Platte mit eigenem Treiber, 440Dh/0862h an jeder) liest die Sektoren wirklich;
  ein defekter meldet einen Fehler (440Dh: 23). Vorher meldete der Kern immer Erfolg.
- Meldet das BIOS AH=11h (Daten berichtigt), liest der Kern die Sektoren einzeln und nimmt sie an, statt den Zugriff scheitern zu lassen.
- Platten (`KPLATTE`): `leeren` am Ende der Struktur leert den Schreibcache (0 = bestätigt, 1 = kennt sie nicht). Treiber mit der kürzeren Struktur
  ohne `leeren` laufen weiter. `ATA.K32` nimmt FLUSH CACHE (E7h), wenn die Platte es meldet, sonst steht im Protokoll „Schreibcache nicht leerbar“.
- `NE2000.K32`: NE2000 für ISA und PCI per Interrupt. In RD2: `[Hardware] Netz=PAKET`, `[Netz] Adapter=KNETZ.DRV`. ISA-Karten mit `PORT=300 IRQ=3`,
  beides hexadezimal bzw. dezimal, `PORT=0x300` geht auch. Der Port muss zwischen 200h und 3E0h liegen und durch 20h teilbar sein. Kommt auf der
  angegebenen Leitung nichts an, fragt der Treiber die Karte mit dem Zeitgeber ab (langsam) und schreibt das ins Protokoll. Er bedient eine Karte, eine PCI-Karte geht vor.
- `EL90X.K32` (28.12.2026): 3Com 3C905B-TX und 905C-TX (PCI) per Interrupt, ohne Parameter, sonst eingerichtet wie `NE2000.K32`. Beim Start löst der Treiber
  zur Probe einen Interrupt aus. Kommt er nicht an, fragt er die Karte mit dem Zeitgeber ab (langsam) und schreibt das ins Protokoll, ebenso Adresse,
  Verbindung und Tempo. Vor Neustart und Ausschalten hält er die Karte an. Auf echter Hardware ungeprüft (`docs/HARDWARE.md`, Netztreiber).
- **Umstellung auf den Kopf RDK2 (A4b3, 30.12.2026):** `NE2000.K32`, `EL90X.K32` und `USB.K32` haben jetzt Passliste und Lebenslauf wie `ATA.K32`. Der Kern sucht die Karten,
  startet sie im Faden, lässt sie vor dem Neustart ruhen und kann die Treiber entladen und neu laden (D707h, D703h). Findet sich kein passendes Gerät, bleibt der Treiber nicht
  im Speicher, und `USB.K32` legt dann auch keine Laufwerksbuchstaben an. Den Netzplatz eines entladenen Treibers bekommt der nächste.
  Treiber mit dem Kopf RDK1 laden weiter; die vorigen Fassungen liegen dafür als `NE1.C`, `EL1.C` und `USB1.C` in `test/k32`.
- **Mehr Platten und andere Blockgrößen (A4b4, 30.12.2026):**
  - Der Kern führt bis zu 16 Platten (80h bis 8Fh), davon höchstens acht über das BIOS. Eine Platte, die das BIOS nicht kennt, bekommt die erste freie Nummer hinter
    der Zahl in 40:75. Diese Zahl bleibt, wie sie ist; INT 13h beantwortet auch die neue Nummer.
  - Dazu kommt eine Platte nur, wenn sie **nachweislich** keine der BIOS-Platten ist: Jede BIOS-Platte ohne Treiber muss lesbar sein, beide Sektoren 0 haben Inhalt und sind verschieden,
    und keiner steht in den ersten 64 Sektoren der anderen (Bootmanager versetzen Platten). Eine Kopie einer schon geführten Platte bleibt ebenfalls weg. Im Zweifel ändert sich nichts.
  - Ihre Partitionen bekommen die nächsten freien Buchstaben, vorhandene bleiben. Ohne Partitionstabelle gibt es keinen Buchstaben.
  - `blockgroesse` 1024, 2048 und 4096 (`KPLATTE2`; bei `KWECHSEL` der neue Rückruf `block`): Der Kern rechnet auf 512 um, auch Partitionstabelle und BPB. Solche Datenträger sind
    **nur lesbar**, Schreiben meldet Schreibschutz (DOS-Fehler 19) und kommt nie beim Treiber an.
  - Grenzen: höchstens 2 TB, höchstens 64 KB je Cluster. Sind zwei Platten genaue Kopien und kennt das BIOS nur eine, hält der Kern die zuerst gemeldete für die des BIOS (wie bisher).
  - Prüfung: `test/mehrplatten.sh` (nur QEMU).
- PCI-Konfiguration: Adresse (CF8h) und Daten (CFCh) sind im Kern ein unteilbarer Zugriff, danach steht wieder die vorige Adresse in CF8h. Sonst läse ein Programm, das zwischen
  seinen beiden Zugriffen unterbrochen wird, das falsche Gerät.
- `USB.K32`: USB-Speicher an UHCI, OHCI, EHCI und xHCI, für DOS und RD2 bedient wie `RDUSB.SYS` (INT 2Fh AH=D5h, `RDUSB.EXE`). Parameter
  `/U:n`, `/L:x`, `/D`, `/DS`. Vor der ersten Suche rührt er die Controller nicht an. Unterschiede zu `RDUSB.SYS`: docs/USB.md.
- Wechsellaufwerke (Fassung 1.1, `wechsel`): bis 8 Stück, intern BIOS-Nummern ab E0h, für DOS wechselbar (4408h = 0). Der Kern sucht auf
  dem Datenträger selbst: FAT ohne Einteilung, sonst die erste FAT-Partition, sonst die erste logische. Meldet der Treiber einen Wechsel
  (Fehler 6 oder `medium`), verwirft der Kern alles Gepufferte, und offene Dateien bleiben ungültig, auch wenn der alte Datenträger
  zurückkommt. `bereit` wird höchstens alle zwei Takte (110 ms) gerufen,
  auch bei pausenlosen Zugriffen. Disketten fragt der Kern spätestens nach einer Sekunde nach einem Wechsel. Beim Schließen einer Datei folgt `leeren`, wenn geschrieben wurde
  (Rückgabe 1 = das Gerät kennt den Befehl nicht, gilt nicht als Fehler).
- `luft` wartet und stellt dabei Interrupts zu. Solange ist InDOS gesetzt, und der Kern weist Aufrufe von innen ab: INT 2Fh an Treiber (CF, AX=21)
  und Zugriffe auf Wechsellaufwerke. Endet das Programm in dieser Zeit (4Ch in einem Interrupt-Behandler, auch DPMI), rechnet der Treiber
  erst zu Ende, danach endet das Programm. `luft` und `warteauf` kehren also immer zurück.
- `dienst2f` beantwortet INT 2Fh mit eigenem AH, aus V86-Programmen, über DPMI 0300h und direkt aus dem Schutzmodus (Zeiger dann über Selektoren).
  Für AH=D5h und D7h prüft der Kern dort den ganzen Puffer (Segmentgrenze, vorhandene Seiten): ungültig heißt CF und AX=9. Bei anderen AH kennt er
  die Länge nicht und prüft nur das erste Byte.
- Zwischen den Laufwerksbuchstaben können Lücken sein (`/L:x`).
- A20 bleibt in Wirklichkeit immer an. Das Programm bekommt den Schalter vorgespielt: Bei „aus“ zeigen die 16 Seiten ab 1 MB auf den Anfang des
  Speichers (`k_a20`). Jedes Programm beginnt mit „aus“, ein DPMI-Programm schaltet beim Wechsel in den Schutzmodus ein, nach dem Ende gilt wieder
  der Stand des Elternprogramms. Es schalten XMS 03h bis 06h (mit Zähler, 94h = noch gebraucht), INT 15h 2400h und 2401h, Port 92h und der
  Tastaturcontroller. Residente Programme in der HMA müssen A20 deshalb in ihren Behandlern selbst einschalten, wie es XMS verlangt.
  Port 92h und 64h sind für V86-Programme gesperrt: D1h mit dem folgenden Byte an 60h, DDh, DFh und F0h bis FFh erreichen den Controller nur ohne
  Wirkung auf A20, alles andere geht durch, auch FEh (Neustart). Port 60h ist nur zwischen D1h und seinem Datenbyte gesperrt. Lesen über D0h zeigt den echten Wert.
  Programme im Schutzmodus (DPMI) erreichen beide Ports ungeprüft, weil sie mit IOPL 3 laufen; dort ist A20 nicht geschützt.

## Kern-API für RD2 und Module: INT 2Fh, AH=D7h
CF und Fehler in AX wie bei DOS. Unter DOS kommt AX unverändert zurück.

| AL | Funktion |
|---|---|
| 00h | Kennung: AX=5244h, BX=Fassung (0100h), CX=Merkmale (Bit 5: Besitzliste; Bit 8 und 9: laufender Kern, 1 = `RDKERN.SYS`, 2 = `RDKERN.ALT`), DX=Zahl der Treiber |
| 01h, 02h | Angaben zum Kern (32 Bytes, bei +30 die Wechsellaufwerke, Bit 0 = C:); Treiberliste |
| 03h | Treiber laden (DS:SI = Zeile wie hinter `DEVICE=`) |
| 04h, 05h | Text ins Kernprotokoll; Protokoll lesen (die letzten 16 KB) |
| 06h | für `KERNNEU`: Der laufende Kern heißt jetzt BX = 1 `RDKERN.SYS`, 2 `RDKERN.ALT`; er bestätigt danach keinen Probelauf mehr |
| 20h bis 22h | Besitzliste: nehmen, zurückgeben, lesen (Vertrag 1.4, oben) |
| 10h, 11h, 12h | Netz: Adresse, Rahmen senden, Rahmen holen |

## Messen
`KMESS.EXE` (`test/k32/KMESS.C`, ab 386) läuft unverändert unter `RDKERN.SYS`, FreeDOS und MS-DOS ab 3.0. So lassen sich beide Kerne auf demselben
Rechner vergleichen. Es liegt nach dem Bauen in `out` und ist auf keiner Diskette.

`KMESS C: /T:"Rechner, Karte, BIOS"` hängt das Ergebnis an `KMESS.TXT` im aktuellen Ordner an. **Ohne diese Angabe ist ein Messwert wertlos.**

| Angabe | Wirkung |
|---|---|
| `X:` | Laufwerk für die Messdatei, sonst das aktuelle |
| `/G:MB` | Größe der Messdatei, 1 bis 256, sonst 4 |
| `/T:"Text"` | Textzeile im Kopf, bis zu sechsmal (die Befehlszeile fasst zusammen 126 Zeichen) |
| `/O:Datei` | hängt dort an statt an `KMESS.TXT` |
| `/K` | kurz, 1 MB: nur zum Prüfen des Programms, nicht zum Vergleichen |
| `/P` | prüft nur, ob verlorene Takte erkannt werden |
| `/2` | stellt Zähler 0 für die Messung auf Betriebsart 2; geschieht von selbst, wenn er sich nicht mit Read-back lesen lässt |

- **Vergleichen:** beide Kerne auf derselben Partition, mit gleicher `/G`, ohne SMARTDRV und andere residente Programme. Im Kopf steht, welcher Kern lief,
  welche Kerntreiber geladen waren und ob ein V86-Monitor (EMM386) aktiv war. Jede Messung läuft dreimal; es stehen kleinster, mittlerer und größter Wert da.
- **Datei:** Schreiben zählt bis nach dem Schließen und AH=0Dh, damit bei beiden Kernen auch FAT und Verzeichnis auf der Platte sind. Vor dem Lesen ist die
  Datei geschlossen: AH=0Dh verwirft dann den Zwischenspeicher von `RDKERN.SYS`. FreeDOS und MS-DOS behalten höchstens `BUFFERS` (99 mal 512 Bytes), und das ist das
  Ende der Datei; bis das Lesen dort ankommt, ist es verdrängt. Nicht ausgeschlossen sind der Speicher in der Platte selbst und ein Programm wie SMARTDRV,
  das KMESS auch nicht erkennt.
- Die Messdatei heißt `X:\KMESS$$$.TMP`. Gibt es sie schon, misst KMESS nicht und lässt sie, wie sie ist. Am Ende, bei Strg+C, Esc und Fehlern löscht es
  seine Datei und stellt Vektoren und Zähler zurück. Rückgabe: 0 gut, 1 Fehler, 2 abgebrochen.
- **INT 21h und Ports:** Zeit je Aufruf, die leere Schleife ist abgezogen. Port 61h ist frei, Port 64h fängt `RDKERN.SYS` ab.
- **Zeitgeberinterrupt verspätet:** ein Behandler am INT 8 liest an Zähler 0 ab, wie lange die Flanke her ist, im Leerlauf und in jedem Durchgang mit der
  Datei. Das ist eine Stichprobe, 18-mal je Sekunde: Der größte Wert ist eine Untergrenze der längsten Interruptsperre und enthält den Weg vom IRQ zum
  Programm. Mit größerer Datei wird die Stichprobe besser. Die Auflösung ist 1,7 µs in Betriebsart 3 (die meisten BIOS) und 0,8 µs in Betriebsart 2.
- **Verlorene Takte:** ergeben sich aus zwei Sekundenwechseln der Echtzeituhr vor und nach dem Durchgang; das Tempo ist darum berichtigt. Der größte Wert
  ist dann nur noch „mindestens“ ein halber (Betriebsart 3) oder ganzer Takt (Betriebsart 2). Bei Durchgängen über einige Minuten kann der Gangunterschied beider Uhren
  einen Takt vortäuschen.
- **Speicher:** unten, XMS und Angaben zu DPMI. Freien DPMI-Speicher kann nur ein Schutzmodusprogramm abfragen.
- Werte aus QEMU prüfen das Programm. Über das Tempo der Kerne auf echten Rechnern sagen sie nichts.

### Beschleunigung vom 28.12.2026
- **Große Zugriffe:** Dateien lesen und schreiben zusammenhängende Cluster bis 64 KB in einem Zug (bis A4a: 32 KB). Erreicht das BIOS den Puffer des Programms selbst
  (unter 640 KB, keine 64-KB-Grenze darin), entfällt der Zwischenpuffer, und bei CHS geht eine ganze Spur je Aufruf.
- **Sprünge in Dateien:** Jede offene Datei merkt sich bis zu 16 Stützpunkte ihrer Clusterkette. Vorher lief jeder Sprung rückwärts die Kette von vorn ab.
- **INT-Aufrufe:** Zeigt der Vektor auf den Kern, bedient er den Aufruf ohne eine zweite Ausnahme.
- **`ATA.K32`:** Die Zeit ohne Interrupts zählt über alle Blöcke zusammen. Vorher zählte jeder Block für sich, und beim Schreiben gingen Takte verloren.

Gemessen mit `KMESS` (86Box, Nachbau ASUS P55T2P4, Pentium MMX 233, Award-BIOS 4.51PG, IBM VGA, nachgebildete Platte), vorher und nachher:

| | BIOS | `ATA.K32` |
|---|---|---|
| Schreiben, 32-KB-Blöcke | 10974 → 19960 KB/s | 9670 → 20569 KB/s |
| Lesen, 32-KB-Blöcke | 2823 → 6175 KB/s | 3515 → 10101 KB/s |
| verlorene Takte beim Schreiben je Durchgang | 0 → 0 | 3 bis 4 → 0 |

INT 21h/30h 6,65 → 4,83 µs; 300 Sprünge rückwärts 46 → 19 Takte. Blöcke bis 4 KB sind praktisch gleich schnell.

Auf echter Hardware (ASUS SP97-V, Pentium MMX 333, S3 Trio/V, Award 4.51PG, Platte über das BIOS, 29.12.2026), FreeDOS 2046 gegen diesen Kern:

| | FreeDOS | RD2-Kern |
|---|---|---|
| INT 21h/30h | 4,46 µs | 4,56 µs |
| Schreiben, 512 Byte / 4 KB / 32 KB | 44,9 / 308 / 1172 KB/s | 44,7 / 306 / 1166 KB/s |
| Lesen, 512 Byte / 4 KB / 32 KB | 1762 / 6069 / 7119 KB/s | 4657 / 7035 / 9074 KB/s |
| Quake 1.08 `timedemo demo1`, 320×200 / 360×480 | 64,2 / 26,9 Bilder/s | 66,6 / 27,2 Bilder/s |

Derselbe Rechner mit IBM DHEA-36480 am 30.12.2026 (A4b1), Platte über das BIOS gegen `ATA.K32` (PIO, erst nach dem Start geladen):

| | BIOS | `ATA.K32` |
|---|---|---|
| Schreiben, 512 Byte / 4 KB / 32 KB | 44,6 / 306 / 1155 KB/s | 44,7 / 340 / 1915 KB/s |
| Lesen, 512 Byte / 4 KB / 32 KB | 4899 / 6917 / 9444 KB/s | 5505 / 9016 / 9053 KB/s |
| Zeitgeber verspätet, größter Wert mit Plattenzugriffen | 0,34 ms | 2,1 ms, kein Takt verloren |
| INT 21h/30h | 3,64 µs | 3,64 µs |

2000 Stichproben zu 32 KB über die ganze Platte waren über beide Wege gleich, ebenso 16 MB und 40 kleine Dateien, die der Treiber schrieb und nach einem Neustart das BIOS las.

## Tests
- `test/lader.sh`: Lader auf Diskette, FAT16 und FAT32 (zerstückelte Dateien, Partition hinter 8 GB, CHS, große Cluster), Kern mit 300 und 768 KB, fehlende,
  gekürzte und beschädigte Kerne, Lesefehler, F8, FreeDOS, 2 bis 4 MB, Speicherbedarf; `KERNNEU.EXE`. Ein Name wählt den Fall, `PAR` die Zahl der QEMU zugleich.
- `tools/kernauf.sh ABBILD KERN` legt in den Tests Lader und Kern auf ein Abbild.
- `test/k32.sh`: Dateien schreiben auf FAT16 und FAT32 mit `ATA.K32` und über das BIOS, Vergleich am Host und `fsck.fat`, DPMI, zu wenig Speicher,
  A20 über den Tastaturcontroller.
- `test/kmess.sh`: `KMESS.EXE` unter FreeDOS und auf diesem Kern, mit `ATA.K32` und über das BIOS: alle Werte da, Messdatei weg, vorhandene Dateien unberührt,
  Vektoren und Zähler wie vorher, erkannte Interruptsperre, Strg+C, 8086 und 286.
- `test/boese.sh`: absichtlich fehlerhafte Programme und Einzeltests des Schutzes (`test/k32/BOESE.C`, `TESTB.C`). Nach jedem Fall müssen ein weiteres
  Programm laufen, eine Datei richtig geschrieben und Speicher, XMS, Vektoren, Bildmodus, PIC und Takt wie vorher sein. Reine Emulation prüft die
  Segmentgrenzen im V86-Modus nicht: `ffff` und `stapel` melden dann `OFFEN`. `KOUT=ORDNER` nimmt einen anderen Kern, etwa einen älteren.
- `test/verlust.sh`: Fälle, in denen Daten verloren gehen könnten: Diskettenwechsel bei offener Datei, Schreibschutz, offene Laufwerksklappe,
  dieselbe Datei zweimal offen, Verschieben einer offenen Datei, Schreiben kurz vor 4 GB, absolute Zugriffe hinter der Partition.
- `test/strom.sh`: Stromausfall. QEMU schreibt alle Schreibzugriffe und Leerbefehle mit; geprüft wird das Abbild nach jedem Zugriff, auch umgeordnet
  zwischen zwei Leerbefehlen, mit eigener Prüfung und `fsck.fat`. Dazu Schreibfehler an Eintrag, FAT, Daten und Leerbefehl (`blkdebug`).
  `sammel`: über 500 Befehle auf FAT12, FAT16 und FAT32, bis zu 120 davon in einem Abschnitt. `hoechst`, `ende`: wann geschrieben wird, auch bei
  Neustart, Ausschalten und rechnenden Programmen. `ende:panik`: das Programm stürzt ab. `ende:halt`: ein residentes Programm stürzt bei jedem Takt ab,
  bis der Kern anhält; eine offene Datei muss danach da sein. `ende:kern`, `ende:tief`: Fehler im Kern und Überlauf seines Stapels, danach darf kein
  Schreibzugriff mehr kommen. In jedem Stand mit einer Unstimmigkeit muss der Vermerk „sauber beendet“ fehlen, am Ende muss er da sein; `fehler:vermerk`:
  er lässt sich nicht schreiben. `pruef`: `DPRUEF.EXE` löst einen echten Stand mitten im Verschieben auf. `spaet`: später Schreibfehler. `cd`: CD-Dienste am selben Kabel, auch aus
  dem Schutzmodus.
- `test/dpruef.sh`: `DPRUEF.EXE`, mit und ohne `KERN32=1`. `doppelt16`, `doppelt32`, `doppeltw`, `doppeltr`: zwei Einträge auf einer Kette, auch mit langen Namen und über das Fenster der Merkliste hinaus; `anders`:
  Querverweis verschiedener Dateien, nichts wird geändert; `unsauber`: nur der Vermerk fehlt; `unoffen`: eine Datei ist offen, der Vermerk bleibt weg. `anker`: ein Kreis nur in FAT 1 darf
  die heile FAT 2 nicht verderben; `fremd`: eine fremde Kette läuft in zwei gleiche Einträge, beide bleiben; `voll16`: FAT16 mit 65524 Clustern, Nummern ab FFF0h.
- `test/einlw.sh`: ein Diskettenlaufwerk, Diskettenwechsel über den QEMU-Monitor: `COPY` in beide Richtungen, liegen gelassene und falsche Diskette,
  Programm mit offenen Dateien auf beiden Seiten, 440Eh/440Fh, INT 2Fh AX=4A00h. `rd2` und `rd2roh`: RD2 fragt im Grafikbetrieb selbst, auch bei DOS-Aufrufen
  am RD2-Kern vorbei, mit Esc und Stapelbedarf. Prüfung der Disketten am Host.
- `test/kernrest.sh`: Ränder von DOS und DPMI: Debugger, INT 23h und 24h, BREAK, Strg+Pause, Tabulatoren, umgeleitete Eingabe, Druckerfehler, CALL 5, 52h, EXEPACK
  (nachgebildeter Vorspann), A20, Überlagerungen, Interruptcontroller auf 08h und 68h, CLI+HLT, seltene Befehle, DPMI-Ausnahmen, -Blöcke und -Haltepunkte. `ALTKERN=Datei` nimmt einen
  anderen Kern, `ALTKERN=DOS` FreeDOS mit CWSDPMI zum Vergleich. `bios88`: ein BIOS, das nur AH=88h kennt und CF dabei stehen lässt.
- `test/datei32.sh`: `api` (FCB, Geräte, INT 23h, Uhr), `kaputt` (Startcluster, Kreise, Startsektor, FAT32 ohne Spiegelung), `teile` (aktive Partition, Kette
  im Kreis), `fehler` (Lese- und Schreibfehler mit `blkdebug`, auch beim Schließen), `zufall` (4600 Befehle gegen ein Modell, FAT12, FAT16, FAT32). `KERN=Pfad` nimmt einen anderen Kern.
- `test/fcbnetz.sh`: FCB auf einer CD mit `RDCD.COM`, verglichen mit FreeDOS. `KERNSYS=Datei` nimmt einen anderen Kern.
- `test/zusammen.sh`: gesammeltes Schreiben gegen residente Programme, Aufgabenwechsel am Timer, DPMI-Rückrufe, abgebrochene Aufrufe (INT 13h, INT 24h),
  zu tiefe Schachtelung und Fehler auf einem von zwei Laufwerken. `roh`: unformatierte Partition mit AX=7305h.
  `stapel`: ein Taktbehandler wechselt mitten in INT 13h den Stapel und ruft DOS und INT 13h; der Zugriff muss heil bleiben. `nest`: ein residentes Programm schreibt auf eine zweite Platte, während das BIOS den Vermerk der ersten schreibt; `setz`: FAT-Sektor 0 wird erst beim Setzen des Vermerks unbeschreibbar (`R`: danach schreibt ein Programm einen anderen Sektor roh); `rohfat`: FAT roh lesen und
  unverändert zurückschreiben. `warte`: zwei Interruptquellen auf langsamer CPU, das Programm wartet mit HLT.
- `test/platten.sh`: vier Platten mit verschiedener Geometrie, mit `ATA.K32`, über das BIOS und mit der aufgehobenen Fassung nach 1.x (`test/k32/ATA1.C`).
- `test/tsr13.sh`: residentes Programm, das am Timer hängt und INT 13h schreibt, während der Kern arbeitet; Uhrzeit und Länge der Einträge.
- `test/tsr21.sh`: residentes Programm, das aus INT 8 ohne Rücksicht auf InDOS Dateien öffnet, anhängt und sucht, während vorn kopiert, umbenannt und gelöscht wird.
- `test/k32wechsel.sh`: Schnittstelle 1.1 mit einem Testtreiber (`test/k32`): FAT12, FAT16, FAT32 mit und ohne Partition, Wechsel mit offenen Dateien
  und mitten im Zugriff, Schreibschutz, leeres Laufwerk, `luft`, INT 2Fh, `DEVICE=RDUSB.SYS`, gescheiterter Treiberstart; Prüfung am Host.
- `test/treiber32.sh`: Schnittstelle 1.6 (beschädigte Köpfe, Lebenslauf, Geräteliste, Prüfmodus, scheiternde Anforderungen bei jedem Treiberstart, Neustart und Ausschalten auf jedem Weg; Fäden, Wecken, Sperren, Dauerlauf mit Dateien und vier Fäden nebeneinander, Besitzliste, Uhr mit und ohne TSC bei verstelltem Zeitgeber, stehender TSC, Nacharbeit, Zeitgeber) und Lader mit einem Testtreiber (`test/k32/TESTE.C`), beschädigte Treiberdateien, Leitung ohne Besitzer, Prüfen
  eines defekten Sektors, eine Platte, die 15 s oder gar nicht antwortet, Strg+Alt+Entf mitten im Schreiben, berichtigte Lesefehler, falsche Angaben für `NE2000.K32`, Neustart und
  Ausschalten auf allen Wegen, Anhalten der vier USB-Controllertypen. `KOUT=ORDNER` nimmt einen anderen Stand.
- `test/usbk32.sh`: `USB.K32` an allen vier Controllertypen: FAT12, FAT16, FAT32 mit und ohne Partition, Anstecken, Abziehen und Tauschen im
  Betrieb, auch mit offenen Dateien und mitten im Schreiben, Schreibschutz, Auswerfen, Hubs, Fehler, langsame und hängende Speicher,
  `DEVICE=RDUSB.SYS`, Bedienung in RD2; Prüfung am Host mit mtools und `fsck.fat`. Teil `fall`: Einzelfehler wie gleiche Kennung,
  Programmende mitten im Treiber, Zeitüberschreitung, Abziehen mitten in einer Übertragung.
- `test/treiber32.sh dma`: IDE-DMA an QEMUs PIIX3 mit und ohne `/PIO`, neben einem CD-Laufwerk und mit fünf eingebauten Störungen (`test/k32/ATAT.C`: falsche Daten beim Probelesen, kein Interrupt,
  Zugriff ohne Ende, wiederholte und einmalige DMA-Fehler). Die Dateien müssen danach stimmen.
- `test/treiber32.sh dmaende`: Neustart aus dem Zeitgeber-Interrupt, während der Busmaster eine große Datei schreibt (INT 19h, Port 64h und 92h, FFFF:0). Eine vorher fertige Datei und das Dateisystem bleiben heil.
- `test/treiber32.sh kinder`: Beim Abschluss ruhen Geräte vor der Karte, an der sie hängen, auch wenn der Treiber der Karte jünger ist. Nach einem misslungenen Ausschalten läuft die Karte zuerst weiter.
- `test/treiber32.sh schicht`: Eine Testkarte lädt `SCSI.K32` als Attrappe nach (`test/k32/TESTS.C`), mit D703h und über `CONFIG.SYS`; fehlende Schicht, falsche Anmeldungen, Reihenfolge beim Start und beim Abschluss.
- `test/treiber32.sh netz usbneu`: Netz- und USB-Treiber entladen und neu laden, an ISA, PCI und ohne Leitung, USB auch mitten in der Suche; dazu die Fassungen mit dem Kopf RDK1.
- `test/netz.sh`: Fall `k32` prüft `NE2000.K32` mit DHCP, TCP, UDP und Lauschen.
- `test/el90x.sh`: `EL90X.K32` gegen ein Registermodell der Karte (Fälle `32` und `gegen` laufen ohne Emulator), am Kern ohne Karte wird er abgelehnt.
- Alle anderen Tests laufen mit `KERN32=1` auf dem neuen Kern; `tools/mkdisk.sh` trägt dafür `RDKERN=COM1` ein (`OHNECOM1=1` lässt es weg) und versteckt `RDKERN.SYS`, damit Bilder und Dateizahlen auf beiden Kernen gleich sind. `KERN32=NOXMS` stellt einen Rechner ohne XMS nach. QEMU braucht dafür mindestens
  `-m 4`. `rdshell`, `rundos_disk`, `shell`, `shell3` und `sysinfo` prüfen einen Rechner ohne XMS und stellen selbst auf `NOXMS` um. `min512` und `rddatei`
  prüfen mit 512 KB; der Kern lässt davon mehr frei als FreeDOS, die Grenze ist dort 440 statt 350 KB. `fat32` und `frei` nehmen den Kern erst seit
  dem 25.12.2026, davor liefen sie auch mit `KERN32=1` auf FreeDOS.
- Erwartete Abweichungen mit `KERN32=1`: Speicherangaben im Infodialog (`desk`, `farbe`); Bilder mit Dateigrößen von `KERNEL.SYS` und `CONFIG.SYS` oder
  Angaben zum freien Platz (`rdshell`, `rddatei`, `ziehen`); `floppy`, weil der Kern nicht mehr mit auf die 360-KB-Diskette passt; `rd2v`, weil RD2V im
  V86-Modus ablehnt.
- `test/rd32.sh`: der Kern vergibt DPMI-Speicher ab 10000000h (CWSDPMI nahe der physischen Adresse, unter 16 MB). Weil er DPMI immer mitbringt, stellt
  der Fall „ohne DPMI-Host“ den Rechner mit `RDKERN=NOXMS` nach.
- `test/kgrafik.sh` (28.12.2026): die Grafiktests auf diesem Kern. DOSBox-X startet mit `boot` von einer Diskette mit Lader und `RDKERN.SYS`, RD2 liegt auf einem
  Plattenabbild. Darauf laufen `s3.sh` (Trio64, ViRGE; 640x480 mit 8 und 16 Bit, 1024x768 mit 8 Bit), `s3d.sh` und `voodoo.sh` mit allen ihren Prüfungen
  (`KSTART`, `test/kstart.inc`), dazu Gegenproben, bei denen `s3.sh` rot werden muss. `voll2d` nur auf Wunsch. `KERN=dos` nimmt zum Vergleich FreeDOS.
  Allein aufgerufen laufen `s3.sh`, `s3d.sh`, `voodoo.sh` und `voll2d.sh` im DOS von DOSBox und prüfen diesen Kern nicht, auch nicht mit `KERN32=1`.
- Dabei gemessen: Zeichnen im Vollbild ohne Chip (`VOLL2D`, 40 Bilder 640x480 mit 8 Bit) dauert in DOSBox-X auf diesem Kern 13,5 s, auf FreeDOS 5,2 s. Mit
  Chip sind beide gleich schnell. Grund war der Bankwechsel über INT 10h AX=4F05h: Jedes INT löst im V86-Modus eine Ausnahme aus. Seit der direkte Aufruf im
  VESA-BIOS (Modusinfo 0Ch) ihn ersetzt, sind es 5,4 s auf beiden. RD2/32-Programme ohne linearen Bildspeicher wechseln weiter über INT 10h.
- Nicht übertragbar ist `fpu_em` (Koprozessor künstlich abgeschaltet): CR0 ist für V86-Programme nur vorgespielt. Der Fall `ohnefpu` in `test/boese.sh` setzt EM
  deshalb schon beim Start des Kerns. Ein Rechner ganz ohne Koprozessor ist damit nicht nachgestellt. Ebenso `rd2v` (der Kern hat selbst einen
  DPMI-Host) und `floppy` (der Kern passt mit den Testprogrammen nicht auf 360 KB). Alle drei lassen sich mit `KERN32=1` aus.

## Offen
- Springt ein Programm aus einem INT 13h heraus und läuft weiter, bleiben die Laufwerke über das BIOS bis zu seinem Ende gesperrt (Fehler 80h).
  Nicht sicher erkennbar, siehe „Schreibregeln“.
- Solange ein USB-Zugriff wartet (am xHCI hinter einem Hub bis etwa 5 s), schreibt der Kern auch für andere Platten nichts Gesammeltes.
- DOS-Treiber (`.SYS`); UMB; INT 2Fh/12xxh.
- Platten ohne FLUSH CACHE: der Schreibcache wird nicht abgeschaltet. Beim Start wird nur gemeldet, dass ein Laufwerk nicht sauber
  beendet wurde; die Prüfung mit `DPRUEF.EXE` ruft der Benutzer auf. Schreibregeln auf echter Hardware noch nicht geprüft.
- USB: `USB.K32` ist auf echter Hardware noch nicht geprüft. Unter DOS bleibt `RDUSB.SYS`; dazu kommt ein 16-Bit-Treiber ab 8088 für 8-Bit-ISA-Karten mit
  CH375 (geplant). Der Teil für den Chip soll in beiden Treibern derselbe sein.
- Laufwerke hinter `RDCD.COM` laufen über die Redirector-Schnittstelle, einen eigenen CD-Treiber gibt es noch nicht.
- Mehrere V86-Aufgaben (DOS im Fenster), lange Dateinamen, Grafik- und Klangtreiber im Kern.
- Volle Verträglichkeit mit jedem DOS-Programm lässt sich nicht zusagen. Programme, die selbst in den Schutzmodus schalten (VCPI, eigene
  Extender ohne DPMI), laufen nicht.
