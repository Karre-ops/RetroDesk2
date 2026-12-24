# USB-Speicher in RD2 (RDUSB.SYS, RDUSB.EXE)

USB-Speicher sind USB-Sticks und USB-Festplatten (Mass Storage, Bulk-Only).

Stand 16.12.2026. Alles 16 Bit (Real Mode), Treiber ab 386.

> **Experimentell.** Die USB-Unterstützung ist in QEMU getestet, auf echter Hardware noch nicht abschließend. Bitte vorerst
> nur Speicher verwenden, deren Daten entbehrlich oder gesichert sind. RD2 lädt den Treiber nicht von selbst: ohne die
> Zeile in `CONFIG.SYS` (siehe unten) ist er nicht aktiv.

## Einrichten

1. Ab 386 kopiert `INSTALL.EXE` beide Dateien mit: `RDUSB.SYS` nach `C:\RD2\TREIBER`, `RDUSB.EXE` nach `C:\RD2\PROG`.
   Von Hand: Sie liegen auf Diskette 5 (RD2 32).
2. In `CONFIG.SYS` eintragen und neu starten:

   ```
   DEVICE=C:\RD2\TREIBER\RDUSB.SYS
   ```

   Schalter: `/U:n` Zahl der USB-Laufwerke (1–4, Vorgabe 2), `/D` Protokoll für die Fehlersuche (die ersten
   8 KB, `USBLOG > DATEI.TXT` gibt es aus; `/DS` zusätzlich auf COM1, das bremst stark),
   `/K` Controller nie anfassen (nur zum Testen),
   `/L:x` USB-Laufwerke ab Buchstabe x (siehe unten).
   
   **Laufwerksbuchstaben (`/L:x`):** DOS vergibt die Buchstaben der Blocktreiber in der Reihenfolge der
   `CONFIG.SYS`, die USB-Laufwerke liegen also direkt hinter den Festplatten, und das CD-Laufwerk (MSCDEX in der
   `AUTOEXEC.BAT`) bekommt erst den nächsten freien Buchstaben. Mit z. B. `DEVICE=C:\RD2\TREIBER\RDUSB.SYS /L:G`
   verschiebt der Treiber seine Laufwerke nach dem `CONFIG.SYS` auf G: und H:. Die alten Buchstaben werden frei,
   und MSCDEX nimmt den ersten davon. Das passiert beim ersten Befehl der `AUTOEXEC.BAT`, deshalb muss vor MSCDEX
   mindestens eine Zeile stehen (z. B. `@ECHO OFF`). `LASTDRIVE` muss groß genug sein (z. B. `LASTDRIVE=Z`), und
   die Zielbuchstaben müssen frei sein, sonst bleiben die Laufwerke, wo sie sind (`/D`-Protokoll sagt warum).
3. Beim Start meldet der Treiber die Laufwerksbuchstaben und die gefundenen Controller, z. B.
   `RDUSB: USB-Speicher fuer RD2, Laufwerk D-E, Controller: 0 UHCI, 0 OHCI, 1 EHCI, 1 xHCI`.

## Bedienung

- **RD-Menü → „USB-Speicher suchen“** startet `RDUSB.EXE`. Beim ersten Mal sucht es sofort: es schreibt die
  DOS-Puffer, setzt alle USB-Controller zurück und zählt alle Geräte neu auf. Gefundene Speicher erscheinen in der
  Liste und als Laufwerk auf dem Schreibtisch. Leere USB-Laufwerke zeigt die Shell nicht.
- Ist schon ein USB-Speicher verbunden, zeigt `RDUSB.EXE` nur die Liste und sucht erst auf „Suchen“. Auch dann
  behält ein Speicher, der wieder gefunden wird (gleicher Name, gleiche Größe, gleicher Bootsektor), sein Laufwerk,
  und DOS sieht keinen Wechsel.
- **RD2 beenden** schreibt die DOS-Puffer und trennt alle USB-Speicher (nicht beim Neustart für ein DOS-Programm).
- RD2 fragt die USB-Anschlüsse **nie von selbst** ab. Nach dem Einstecken, Abziehen oder Tauschen einfach
  erneut „Suchen“ drücken.
- **Auswerfen:** Im Dialog den Stick wählen und „Auswerfen“ drücken, oder auf dem Schreibtisch rechts auf das
  Laufwerk klicken und „USB-Speicher auswerfen“ wählen. Danach kann der Stick abgezogen werden.
- Befehlszeile: `RDUSB.EXE` (Dialog, sucht sofort, wenn noch nichts verbunden ist), `RDUSB.EXE A D:` (D: auswerfen).

## Was unterstützt wird

| Bereich | Unterstützt |
|---|---|
| Controller | UHCI (Intel, VIA), OHCI (SiS, ALi, AMD, NEC, OPTi …), EHCI (USB 2.0), xHCI (USB 3.x), alle per PCI gefunden, bis 8 Controller |
| Geschwindigkeit | Low/Full Speed, High Speed, SuperSpeed (USB-3-Ports am xHCI) |
| Hubs | USB-2-Hubs bis Tiefe 4, Full-Speed-Geräte hinter High-Speed-Hubs (Split-Transaktionen) |
| EHCI mit Begleitcontrollern | langsame Geräte gibt EHCI an die UHCI/OHCI-Begleiter ab |
| Geräte | USB Mass Storage, Bulk-Only, SCSI-Befehlssatz (Sticks, Kartenleser, USB-Festplatten mit 512-Byte-Sektoren) |
| Datenträger | mit Partitionstabelle (erste FAT-Partition) oder ohne (Superfloppy), FAT12 und FAT16 |
| Übernahme vom BIOS | BIOS-Handoff bei EHCI/xHCI, Legacy-Abschaltung bei UHCI, Ownership-Change bei OHCI |

## Geschwindigkeit

DOS liest die FAT Sektor für Sektor. Der Treiber liest deshalb immer 4 KB (8 Sektoren) voraus und bedient die
folgenden Anfragen aus diesem Puffer. Schreiben geht direkt auf den Stick. An UHCI/OHCI (USB 1.1) sind Sticks
trotzdem langsam (etwa 1 MB/s), an EHCI/xHCI deutlich schneller. Das Protokoll (`/D`) kostet ebenfalls Zeit.

## Lese- und Schreibfehler

- Ein Lesefehler im vorausgelesenen Bereich stört nicht: der Treiber liest dann nur noch die verlangten Sektoren einzeln.
- Das Laufwerk wird nur abgeschaltet („nicht bereit“ bis zur nächsten Suche), wenn der Speicher gar nicht mehr antwortet
  oder sein Datenträger fehlt oder getauscht wurde. Nach einem einzelnen defekten Sektor oder bei Schreibschutz bleibt es benutzbar.
- **Karte im Kartenleser getauscht:** Meldet der Leser den Wechsel, schaltet der Treiber das Laufwerk ab und schreibt
  nichts mehr, damit die FAT der alten Karte nicht auf der neuen landet. Danach „Suchen“ drücken. Besser vor dem
  Tausch auswerfen.
- **Langsam anlaufende Festplatten:** Die Suche wartet bis zu 15 s, bis ein Speicher bereit ist.
- **Speicher antwortet nicht:** Nach 5 s gibt der Treiber den Befehl auf und hält den Transfer am Controller an, damit
  verspätete Daten nicht im Puffer des nächsten Befehls landen. Die Wartezeiten eicht er beim Start am BIOS-Takt
  (`/D`-Protokoll: „Zeitfaktor“, auf echten Rechnern 1, in QEMU deutlich mehr).
- Überträgt der Speicher weniger Daten als verlangt, gilt das als Fehler.
- Auswerfen, Neusuchen und das Ende von RD2 leeren den Schreibcache des Speichers (wichtig bei USB-Festplatten).
  Bestätigt er das nicht, meldet `RDUSB.EXE` es beim Auswerfen.

## Grenzen und Hinweise

- **USB-Tastatur und USB-Maus:** Mit der ersten Suche übernimmt RD2 die USB-Controller vom BIOS. Eine
  USB-Tastatur oder -Maus, die nur über die BIOS-Emulation lief, geht danach bis zum Neustart nicht mehr.
  RDUSB.EXE fragt deshalb vor der ersten Suche nach. PS/2- und serielle Geräte sind nicht betroffen.
- **Stick beim Start eingesteckt:** Manche BIOS binden einen Stick beim Start selbst als Festplatte ein (C: oder
  D:). Dieses Laufwerk geht nach der ersten Suche verloren. Sticks daher erst nach dem Start einstecken oder im
  BIOS „USB Legacy Storage“ abschalten.
- **FAT32** braucht einen DOS-Kern mit FAT32 (z. B. den FAT32-Kern von RD2, `F32\KERNEL.SYS`). Sticks über
  2 GB haben fast immer FAT32. Kann das DOS kein FAT32 (MS-DOS 5, FreeDOS-FAT16-Kern), meldet der Treiber den
  Stick als „nicht bereit“ und RDUSB.EXE zeigt „FAT32, DOS kann es nicht“. Ein FAT16-DOS würde sonst Unsinn lesen,
  sich aufhängen oder beim Schreiben den Stick beschädigen. RDUSB.EXE prüft das DOS vor jeder Suche (INT 21h
  AX=7302h); ohne RDUSB.EXE entscheidet die DOS-Version (ab 7.10). Abhilfe: FAT32-Kern benutzen oder den Stick
  mit FAT16 formatieren (bis 2 GB Partition). Sektoren größer als 512 Byte, exFAT und NTFS werden nicht unterstützt.
- **USB-3-Hubs** (SuperSpeed-Hubs) werden nicht unterstützt; ein Stick daran läuft meist über den USB-2-Teil des
  Hubs.
- **Speicher:** Der Treiber meldet beim Start, wie viel er resident belegt („RDUSB: resident 23 KB“). Gemessen
  in QEMU: nur OHCI 23 KB, nur EHCI 25 KB, nur UHCI 29 KB, EHCI mit UHCI-Begleitern 33 KB, xHCI ohne XMS 40 KB.
  Der Code für Controller-Typen, die es im Rechner nicht gibt, und der INIT-Code werden nach dem Start frei und
  nehmen die Puffer auf; liegen sie am Ende, gibt der Treiber den Platz an DOS zurück. `/D` kostet 8 KB mehr.
  xHCI braucht zusätzlich etwas XMS (HIMEM), sonst 8 KB mehr. Ohne XMS gehen an xHCI höchstens vier Geräte
  (Hubs zählen mit), weitere lehnt der Treiber ab.
  `DEVICEHIGH` geht nicht mit EMM386 (die Controller brauchen physische Adressen).
- **EMM386:** Funktioniert (egal ob vor oder nach `RDUSB.SYS` geladen), aber langsamer (Registerzugriffe oberhalb 1 MB über INT 15h AH=87h). Ohne EMM386
  benutzt der Treiber den Unreal-Modus.
- Registerbereiche oberhalb 4 GB (64-Bit-BARs) erreicht der Treiber nicht. Das kommt bei manchen neueren
  Mainboards vor; dann im BIOS „Above 4G Decoding“ abschalten.

- **A20:** Die Register von OHCI, EHCI und xHCI liegen oberhalb 1 MB. Ist das A20-Gatter gesperrt (unter RD2 häufig), liest der Treiber dort nur FFFFFFFF. RDUSB.SYS schaltet A20 deshalb für jeden Aufruf selbst ein (XMS lokal, sonst Port 92h, sonst Tastaturcontroller) und stellt den alten Zustand danach wieder her. Im Protokoll (/D) steht dann „A20 war aus“.
- **BIOS-Unterstützung für USB-Tastaturen** („USB Legacy Support“, „USB Keyboard Support“): Manche BIOS holen sich den Controller im System-Management-Modus zurück, etwa bei Zugriffen auf den Tastaturcontroller, die unter RD2 (Tastatur, PS/2-Maus) viel häufiger sind als unter DOS. Der Controller antwortet dann nur noch mit FFFFFFFF. RDUSB.SYS schreibt in diesem Fall die PCI-Einstellungen zurück und protokolliert sie („PCI weg?“). Hilft das nicht: die Option im BIOS-Setup abschalten (mit PS/2-Tastatur).
- Der Treiber wird mit `-zfp -zgp` übersetzt: der Compiler darf FS nicht benutzen, weil FS im Unreal-Modus die 4-GB-Grenze trägt.

## Programmierschnittstelle (INT 2Fh, AH = D5h)

| AX | Aufgabe | Rückgabe |
|---|---|---|
| D500h | Installationsprüfung | AL = FFh, BX = 5552h ('UR'), CH = Version 1, CL Bit 0 = schon gesucht, DL = erstes Laufwerk (0 = A:), DH = Zahl der Laufwerke |
| D501h | Suchen (alle Controller zurücksetzen, neu aufzählen) | AL = Zahl der gefundenen Sticks |
| D502h | Info zu Laufwerk BL (0 = erstes) nach ES:DI, 32 Byte | AL = 0 ok; Byte 0: 1 lesbar, 0 nicht lesbar, 2 FAT32 und das DOS kann es nicht; 1 Laufwerk, 2 Controllertyp (0 = kein Stick, 1 UHCI, 2 OHCI, 3 EHCI, 4 xHCI), 3 Port, 4–7 Sektoren, 8–31 Hersteller und Produkt |
| D503h | Laufwerk BL auswerfen, vorher den Schreibcache des Speichers leeren (SYNCHRONIZE CACHE) | AL = 0 ok, 1 Speicher hat das Leeren nicht bestätigt |
| D505h | BL = 1: DOS kann FAT32, BL = 0: FAT32-Sticks ablehnen (gilt ab der nächsten Suche) | – |
| D504h | Controllerliste nach ES:DI, je 4 Byte (Typ, Bus, Gerät/Funktion, Ports) | CX = Zahl |

Vor D501h und D503h sollte das Programm die DOS-Puffer schreiben (INT 21h AH=0Dh). RDUSB.EXE schickt nach jeder
Suche die Nachricht `RD2_USB` (MsgRegister) an alle Tasks; die Shell liest dann ihre Laufwerke neu.

## Test

`test/usb.sh`: Hot-Plug, Lesen und Schreiben an UHCI, OHCI, EHCI und xHCI, Stick ohne Partitionen, Hubs
(auch EHCI mit UHCI-Begleitern) und die Bedienung in RD2 (Menü, Dialog, Auswerfen).
`test/usbfehler.sh`: abgelehnte Schreibbefehle, defekte Sektoren, Schreibschutz, Schreibcache, V86-Monitor nach dem
Treiber, Datenträgerwechsel ohne neue Suche, vier Hubs an xHCI ohne und mit HIMEM.
`test/usblangsam.sh`: langsame und hängende Sticks, auch im Betrieb angesteckt, an allen vier Controllern. Getestet in QEMU, auf echter Hardware noch nicht abschließend.
