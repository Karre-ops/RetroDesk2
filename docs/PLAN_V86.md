# PLAN_V86: RD2V, 32-Bit-Unterbau ab 386 (Windows-95-Weg)

Stand 26.11.2026, Entscheidungen Karsten:
- Weg wie Windows 95: Ab 386 liegt unter RD2 ein eigener 32-Bit-Kern **RD2V** mit eigenen Treibern. Dateien und
  Platten gehen dann nicht mehr durch DOS und BIOS. Ziele: mehr Leistung, lange Dateinamen, DOS-Programme
  parallel in Fenstern.
- **Eigene INT-21h-Übernahme ab 386 freigegeben** (26.11.2026). Damit gilt die Entscheidung vom 21./22.10.
  („keine eigene INT-21h-Nachbildung“) nur noch für 8088 und 286.
- Eigener Kern unter GPL. Jemm386 (teils Artistic License) und HDPMI (nur „Freeware“) werden nicht verwendet.
- 8088 und 286 bleiben unverändert beim heutigen Weg über DOS, das Multitasking dort auch. Die RD2-API bleibt für
  alle Rechner gleich; nur der Unterbau darunter wechselt.

## Ziel ohne DOS (Karsten, 24.12.2026)
- **Umgesetzt wird es seit dem 24.12.2026 im Branch `32-Bit-System`, Beschreibung in `docs/KERN32.md`.** Der Kern dort startet den Rechner selbst
  und stellt DOS, XMS und DPMI bereit; FreeDOS läuft nicht als Gast. Der Plan unten (RD2V aus DOS heraus) bleibt als Vorgeschichte stehen.
- RD2 soll ab 386 ganz ohne DOS laufen und trotzdem DOS-Programme ausführen.
- Vorschlag, noch nicht entschieden: RD2 startet selbst, FreeDOS läuft nur noch als Gast unter RD2V. Volle Verträglichkeit mit
  jedem DOS-Programm lässt sich nicht zusagen.
- Schon vorbereitet: Treiber mit der Schnittstelle vom 24.12.2026 (`docs/HARDWARE.md`) rufen weder DOS noch BIOS. Für RD2V muss
  nur `RDTREIB.MOD` ersetzt werden.

## Rahmen
- RD2V ist eine eigene Datei (`RD2V.EXE`, 32 Bit, NASM und Open Watcom C), nur auf 386-Installationen. RD2.EXE
  bekommt nur einen kleinen Einsprung (im Kern sind 26 Bytes frei, der Rest kommt in ein Modul).
- Start beim Hochfahren von RD2, wenn `RD2.INI [System] RD2V=1` und mindestens 4 MB Speicher da sind. Ohne RD2V
  läuft alles wie heute (auch als Notweg bei Problemen). Kein Umschalten im laufenden Betrieb, weil dann zwei
  Dateisystem-Treiber gleichzeitig Puffer hätten.
- Speicher für RD2V, Cache und VMs kommt aus XMS. In den 640 KB jeder VM soll fast nichts verloren gehen.
- EMM386, QEMM und andere V86-Monitore werden erkannt. Dann startet RD2V nicht und meldet es (VCPI später).
- Dateisystem-Integrität vor Tempo: feste Schreibreihenfolge (Daten, FAT, Verzeichnis), Cache mit Durchschreiben
  als Vorgabe, Abgleich mit DOS beim Übernehmen und beim Beenden (Puffer schreiben, Laufwerke zurücksetzen).

## Folgen für bestehende Programme (Durchsicht 26.11.2026)
Durchgesehen: RDBILD, RDBURG, RDCALC, RDQRCODE, RDTRON (RD2-Fassung), RDISOENGINE, RDWerkzeugbau, RDDOOM.
- Kein RD2-Programm ruft INT 21h, INT 13h oder INT 31h selbst auf oder setzt Interruptvektoren; alle gehen über
  die RD2-API. RD2/32-Programme (RDISOENGINE, RDWerkzeugbau) nutzen nur die RD32-Laufzeit. Fester Bildspeicher
  oder BIOS-Daten über feste Adressen: keine Fundstellen.
- Direkte Ports: nur RDDOOM (geplant, Link-Adapter nach B004-Norm ab 150h, Port aus RD2.INI) und dessen
  DOS-Werkzeug LINKTEST.COM. Die DOS-Fassungen von H-TRON im RDTRON-Repo (Tastatur über INT 9 und Port 60h) sind
  DOS-Programme und laufen wie andere DOS-Programme.
- Regeln daraus für RD2V: In der System-VM sind alle Ports frei außer denen, die RD2V selbst nachbildet (PIC,
  Zeitgeber, Tastatur, ab Teil 3 Platten-Controller); das erste MB der System-VM ist eins zu eins abgebildet
  (Bildspeicher, BIOS, DMA-Puffer). Damit laufen alle Programme unverändert, ohne neu gebaut zu werden.

## Plan-Teile (je Teil Tests gesammelt am Ende)
1. **RD2V als DPMI-Host für RD2/32.** Lader aus RD2, GDT/IDT/TSS, Paging, Speicherverwalter über XMS,
   Ausnahmen. Die DPMI-Teilmenge, die RD32 nutzt: Einsprung 1687h, Selektoren (0000h, 0001h, 0003h,
   0007h bis 000Ah), Interrupts und Ausnahmen (0202h bis 0205h), Speicher (0501h, 0502h), rohe Umschaltung
   (0305h, 0306h), Speicherschutz zwischen 32-Bit-Programmen. CWSDPMI bleibt als Notweg.
   Prüfen: rd32, rd32mod, schutz32, rd3d und dos32 laufen unverändert mit RD2V.
   Schritte: **1a** (fertig 27.11.2026) residenter Host `src/rd2v/RD2V.ASM` → `RD2V.COM` (8,6 KB): 386-Prüfung,
   lehnt V86-Monitor und zweiten Host ab, 2F/1687h, Einsprung schaltet den 16-Bit-Client in Ring 3 (CS, DS, SS,
   PSP in der LDT, IOPL 3). Alle Gates DPL 0: Software-INTs kommen als #GP, INT 31h erledigt RD2V, alle anderen
   und die IRQs werden in den Realmodus gespiegelt (Master-PIC im Schutzmodus auf 50h). 0400h. Ausnahmen beenden
   nur den Client. Test `test/rd2v.sh` mit `test/dos/DPMITEST.ASM`.
   **1b** (fertig 28.11.2026) Selektoren (0000h, 0001h, 0003h, 0007h bis 000Ah; LDT mit 128 Einträgen, nur
   DPL 3 erlaubt), Speicher aus XMS (0501h, 0502h; gesperrte Blöcke, lineare = physische Adresse, A20 dauerhaft an).
   Beim Ende und nach einem Absturz gibt RD2V alle Blöcke und Selektoren des Clients frei. RD2V.COM 10,7 KB.
   Test mit HimemX 3.40 (Public Domain, `test/qemu/HIMEMX.EXE`, nur für Tests).
   **1c** Interrupt- und Ausnahmevektoren (0202h bis 0205h; RD32 fängt 0, 6, 0Ch, 0Dh, 0Eh), rohe Umschaltung
   (0305h, 0306h), Rückrufe aus dem Realmodus (Zeitgeber, RD2/32-Rückrufe).
   **1d** 32-Bit-Clients (RD32.MOD), Aufruf aus RD2 statt CWSDPMI, INSTALL/CONFIG.SYS, dann die Tests oben.
   Paging kommt erst mit Teil 2 (V86 braucht es); der Speicherschutz von RD32 läuft über Segmentgrenzen.
2. **System-VM.** DOS, RD2 und 16-Bit-Programme laufen in VM 0 im V86-Modus. INT-Reflektion in die VM, IRQs an
   die VM, I/O-Bitmap gibt die Grafik- und Soundports frei (Treiber bleiben schnell). `RunDos` mit „Allein“
   beendet RD2V vorher.
   Prüfen: voller Testsatz mit `RD2V=1`.
3. **Dateien und Platten in RD2V.** Blockschicht zuerst über INT 13h im V86-Rückweg (läuft mit jeder Hardware),
   dann eigener ATA-Treiber (PIO, CHS und LBA) für die Festplatte; Diskette und CD vorerst über BIOS und MSCDEX.
   Eigener FAT12/16/32-Treiber mit Cache. Die RD2-Datei-API geht direkt an RD2V. INT-21h-Dateifunktionen aller
   VMs landen bei RD2V (DOS ist für Dateien nur noch Hülle); Netzlaufwerke und Unbekanntes gehen weiter an DOS.
   Prüfen: Dateitests, Installation, fsck.fat nach Schreiblast, Stromausfall-Test (QEMU hart beenden).
4. **Lange Dateinamen (VFAT).** In RD2V, neue RD2-API-Funktionen (API 2.5) für lange Namen, Shell und
   Dateidialog zeigen sie. DOS-Programme bekommen INT 21h 71xxh (wie Windows 95) und sonst die kurzen Namen.
   8088/286: später optional als Modul, Vorgabe 8.3.
5. **Eingabe und Zeit in RD2V.** Tastatur, Maus (PS/2 und seriell), Zeitgeber je VM virtuell; RDMAUS und der
   feste Takt (145,6 Hz) bleiben die Schnittstelle nach oben.
6. **DOS-Fenster.** Zweite VM mit Textmodus-Programm im Fenster (COMMAND.COM, EDIT), DOS-Instanzdaten je VM,
   mehrere VMs, Absturz beendet nur seine VM. Shell: „im Fenster“ oder wie bisher; Einstellungen je Programm in
   RD2.INI.
7. **Grafik im Fenster, EMS/XMS je VM, Sound Blaster** für die Vollbild-VM.
8. **Spieletests** (SimCity, Prince of Persia, Monkey Island) auf echter Hardware, Speicherverbrauch.

## Aufwand und Risiken
- Sehr groß, damit wird RD2 ab 386 ein eigenes 32-Bit-System mit DOS als Hilfsschicht. Teil 1 und 2 sind der
  Grundmechanismus; die Masse sind Treiber (Teil 3) und Sonderfälle echter DOS-Programme (Teil 6 und 7).
- Kosten im V86-Modus: Jeder INT-Aufruf von RD2 geht durch RD2V (geschätzt 5 bis 20 Prozent langsamer, bis Teil 3
  die häufigsten Aufrufe selbst erledigt). Gemessen wird nach Teil 2.
- Treiber für echte Hardware: eigenwillige Controller und Laufwerke lassen sich in QEMU nur teilweise prüfen;
  deshalb bleibt der BIOS-Rückweg für alles Unbekannte.
- Lange Dateinamen und alte DOS-Werkzeuge (CHKDSK, alte Defragmentierer) vertragen sich nicht. Hinweis in der
  Doku, RDFORMAT und RDFDISK sind sicher.
