# PLAN_KERN2: Kern und Treiberschnittstelle 2.0

Stand 25.12.2026. **Plan. Umgesetzt sind nur die Fehler F1 bis F23 aus Etappe 0** (Abschnitt 2), noch nicht eingecheckt, alles andere nicht. Grundlage: Quelltext des Zweigs `32-Bit-System` (Commit `cb1faf2`) und
veröffentlichte Unterlagen anderer Betriebssysteme (Abschnitt 19). Dazu kommt der noch nicht eingecheckte Stand 1.1 mit `USB.K32`. Der erste Entwurf wurde
zweimal unabhängig auf Fehler geprüft, die Befunde sind eingearbeitet. **Nichts davon wurde ausgeführt oder gemessen.**

Verhältnis zu anderen Dokumenten: `KERN32.md` beschreibt den Ist-Stand. `PLAN_V86.md` wird in drei Punkten ersetzt: Schreibreihenfolge (Abschnitt 9), keine gemeinsam
benutzten DOS-Daten je Fenster (7.1), DOS-Fenster vor langen Dateinamen (E8). `PLAN_SPEICHER.md` gilt weiter.

Kennzeichen: **[Q]** im Quelltext nachgesehen, **[A]** daraus abgeleitet, nicht ausgeführt, **[S]** Schätzung, **[V]** Vorschlag.
Umfang: klein, mittel, groß. Das beschreibt die Menge der Änderung, keine Dauer.

## 1. Ziel

RetroDesk2 soll ab dem 386 ein eigenständiges Betriebssystem sein: stabil, schnell bis zum Pentium MMX und verträglich mit DOS-Programmen.
Neue Geräte sollen später nur einen neuen Treiber brauchen, keinen Umbau des Kerns.

**Gilt für:** 386, 486, Pentium, Pentium MMX, ab 3 MB. **Bleibt daneben:** die 16-Bit-Fassung für 8088 und 286 (Abschnitt 13).
**Nicht Ziel:** mehrere Prozessoren, APIC, ACPI, Benutzerkonten, Auslagern auf Platte, Schutz gegen absichtlich bösartige Programme.

### Rangfolge bei Zielkonflikten [V]
1. **Daten gehen nicht verloren.**
2. **Der Rechner bleibt bedienbar.** Ein Programm darf abstürzen, das System nicht.
3. **DOS-Programme laufen.**
4. **Tempo.**
5. **Umfang und Komfort.**

### Was sich ehrlich zusagen lässt

| Zusage | Grenze |
|---|---|
| Ein fehlerhaftes DOS-Programm beendet nur sich selbst | **Erst mit eigener Maschine (Etappe 9, ab 8 MB).** Vorher und auf 3 bis 4 MB beendet der Kern das Programm, RD2 im selben Speicher kann aber beschädigt sein und wird dann neu gestartet. Mit voller Hardwarefreigabe kann ein Programm den Rechner immer anhalten (`CLI`, DMA) |
| Ein fehlerhafter Treiber wird erkannt und nach Möglichkeit abgeschaltet | Treiber laufen im Kern. Falsches DMA kann keine Schutzmaßnahme dieser Rechner aufhalten |
| DOS-Verträglichkeit wird gemessen und veröffentlicht | „100 %“ gibt es nicht. Auch OS/2, Windows 95 und NT erreichten es nicht |

## 2. Wo der Kern heute steht

**Tragfähig, bleibt:** Start (`K16.ASM`), V86-Nachbildung von INT, IRET und HLT, FAT mit Wechselerkennung, IRQ-Teilen, ISA-DMA mit Grenzprüfung, Dateiformat
`.K32`, DPMI mit Aufräumen am Programmende, Redirector, Datenvergleich vor der Übernahme vom BIOS. `RD2.EXE` und alle Programme bleiben dieselben Dateien.

**Grundlegend zu ändern:**

| Nr. | Befund | Folge |
|---|---|---|
| B1 | Ein Kernstapel, streng geschachtelte Aufrufe, DOS-Zustand global [Q] | Es kann nur eine DOS-Maschine geben. Während im Kern etwas wartet, kommt nichts anderes voran, außer Interruptbehandlern |
| B2 | Im Kern sind Interrupts immer gesperrt, außer beim Warten [Q] | Bei defekter Platte rechnerisch über 20 s Stillstand [S] |
| B3 | Aufträge an Platten sind synchron, ohne Busadresse, aus dem Dateisystem höchstens 8 KB [Q] | DMA bringt wenig |
| B4 | Kein Zeitgeber, keine Nacharbeit nach einem IRQ [Q] | USB-Maus und -Tastatur sind so nicht möglich |
| B5 | Treiber können keine Treiber bedienen [Q] | USB, SCSI und CD haben keinen gemeinsamen Unterbau |
| B6 | Platten brauchen eine BIOS-Nummer, Laufwerke werden vor den Treibern gesucht [Q] | SCSI ohne BIOS und Platten an neuen Controllern sind unsichtbar |
| B7 | Größenprüfung lehnt ältere Treiber ab, sobald eine Struktur wächst [Q] | Wächst etwa `KPLATTE`, fallen alle älteren Plattentreiber aus |
| B8 | Kein Anhalten, kein Entladen, unvollständiges Aufräumen [Q] | Sobald ein Treiber Busmaster-DMA benutzt, liefe es beim Neustart weiter [A] |

### Fehler, die unabhängig von 2.0 zu beheben sind
Durch Lesen gefunden und von einem zweiten Prüfer am Quelltext nachvollzogen, aber **noch nicht vorgeführt**. Jeder braucht zuerst einen Test, der ihn zeigt. F18 ist in F2 aufgegangen.

**Stand 25.12.2026:** Alle sind bearbeitet, die Tabellen darunter beschreiben den Stand davor. Bis auf F14 und F21 prüft ein Test jeden
Fehler; F6 bis F13, F15, F20, F22 und F23 wurden am alten Kern auch vorgeführt, für F1 bis F5 und F16 bis F19 ist das hier nicht einzeln festgehalten. Geprüft nur in QEMU ohne KVM, nichts auf echter Hardware.

| Nr. | Stand | Test |
|---|---|---|
| F1, F16, F17 | behoben: FAT und Verzeichnisse gehen in drei geordneten Schritten auf die Platte (`KERN32.md`, Schreibregeln). Rest: FAT12-Einträge über zwei Sektoren sind nicht unteilbar | `strom` |
| F2, F18 | Verlust behoben: der neue Eintrag steht vor dem Löschen des alten, nach einem Schreibfehler bleibt der alte. **Rest:** nach Stromausfall oder Schreibfehler dazwischen können beide Einträge auf dieselbe Kette zeigen | `strom` |
| F3 | behoben: `KPLATTE.leeren`, FLUSH CACHE in `ATA.K32`. Über das BIOS und bei Platten ohne diesen Befehl stimmt nur die Reihenfolge | `strom` |
| F4, F19 | behoben: der Kern erkennt seine eigenen BIOS-Aufrufe, fremde bekommen Fehler 80h, solange das BIOS für ihn arbeitet | `tsr13` |
| F5 | behoben | `platten` |
| F6 bis F9, F13, F15, F20, F23 | behoben: nur das Programm endet, oder der Aufruf wird abgewiesen | `boese` |
| F10 | behoben: Schutzseite, Task-Gate, Meldung auch aus Grafikmodi | `boese`, `strom` (`ende:tief`) |
| F11 | behoben: COM1 nur mit `RDKERN=COM1`, echter Ring. Mit serieller Maus nicht geprüft | `boese` |
| F12 | behoben. Steht der Takt, endet das Warten, dauert aber bis zum 2,5-Fachen | `boese` |
| F14 | berichtigt; „die letzten 16 KB“ stimmt jetzt durch den Ring | |
| F21 | entschieden: Laden bleibt erlaubt und wird protokolliert | |
| F22 | behoben. Nur mit gesetztem EM-Bit nachgestellt, nicht ohne Koprozessor | `boese` |

Nicht zeigbar war der Schutz bei Zugriffen über FFFFh hinaus im V86-Modus: QEMU ohne KVM prüft diese Grenze nicht.

**Daten**

| Nr. | Fehler | Folge | Stelle |
|---|---|---|---|
| F1 | Beim Löschen, Kürzen und Überschreiben wird die FAT vor dem Verzeichnis geschrieben | nach Stromausfall zeigt ein Eintrag auf freie Cluster; werden sie neu vergeben, gehören sie zwei Dateien | `FAT.C:68, 520` |
| F2 | Verschieben in einen anderen Ordner: Reihenfolge von neuem und altem Eintrag ist zufällig, der alte wird **auch nach einem Schreibfehler** am neuen gelöscht | Datei kann verschwinden | `FAT.C:31, 68, 543` |
| F3 | Schreibcache der Platte wird nie geleert | „gespeichert“ stimmt nicht immer | `KPLATTE`, `ATA.C` |
| F4 | Ein residentes Programm kann während der Zeitabfrage den Zwischenspeicher verwerfen; die Änderung geht still verloren | falsche Dateilänge, sehr selten | `FAT.C:54, 359, 508-510` |
| F5 | Dritte und vierte Platte bekommen die Einteilung der ersten und zweiten | RD2 selbst schreibt dadurch **nicht** falsch. Betroffen sind Programme, die mit `ATA.K32` per INT 13h und CHS auf diese Platten zugreifen, etwa Partitionierer | `DISK.C:4-5`, `KDRV.C:106` |
| F16 | Ordner anlegen und verlängern: FAT vor Inhalt, Reihenfolge sonst zufällig | Datenmüll als Verzeichniseinträge nach Stromausfall | `FAT.C:296, 557` |
| F17 | FAT-Sektoren untereinander ohne Reihenfolge | Kette zeigt nach Stromausfall auf freien Cluster | `FAT.C:136, 473` |
| F19 | Fremdes INT 13h während eines Kernaufrufs gilt als eigenes, geht am Treiber und am Zwischenspeicher vorbei | Datenverlust möglich, selten | `DISK.C:66`, `V86.C:86` |

**Abstürze und Schutz**

| Nr. | Fehler | Folge | Stelle |
|---|---|---|---|
| F6 | Unbekannter privilegierter Befehl oder Schutzfehler eines DOS-Programms ruft `panik` | Rechner steht, Zwischenspeicher nicht geschrieben | `V86.C:139-141` |
| F7 | INT 31h/0800h bildet auch den Kern beschreibbar ab; Geräteregister der Treiber sind für DPMI-Programme sichtbar | Programm kann den Kern zerstören | `DPMI.C:93-101` |
| F8 | INT 15h/87h darf in Treiberspeicher schreiben. XMS 0Bh rechnet bei riesiger Länge falsch, wenn beide Handles 0 sind | Zerstörung bzw. Rechner steht | `XMS.C:39, 98` |
| F9 | Falsche Länge in der Speicherkette oder falscher JFT-Zeiger führt zum Seitenfehler im Kern | Rechner steht | `DOS.C:36, 140` |
| F10 | Kernstapel ohne Schutzseite, Doppelfehler ohne eigenen Stapel | stiller Schaden oder Neustart ohne Meldung | `ENTRY.ASM:200` |
| F13 | Fehlgeschlagener Treiberstart gibt Speicher und DMA nicht zurück | Speicherleck | `KDRV.C:179-183` |
| F15 | Kern schreibt bei INT 31h ungeprüft an ES:EDI und auf den Programmstapel. Nur 0800h zu sperren genügt also nicht | Programm kann den Kern zerstören | `DPMI.C:30, 118, 236, 255, 265` |
| F20 | Verirrter Sprung nach 0060:0000 lässt den Kern über einen falschen Zeiger schreiben | Rechner steht | `V86.C:73` |
| F21 | Jedes Programm darf über D703h einen Kerntreiber laden | Absicht klären, wenigstens protokollieren | `KDRV.C:195` |
| F22 | Rechner ohne Koprozessor: DPMI meldet einen, Ausnahme 7 kann sich endlos wiederholen | DPMI-Programm hängt | `DPMI.C:275, 330` |
| F23 | 0502h und 0503h geben auch Speicher eines anderen DPMI-Programms frei | Absturz geschachtelter Programme | `DPMI.C:267` |

**Übriges**

| Nr. | Fehler | Folge | Stelle |
|---|---|---|---|
| F11 | Jede Kernmeldung wartet auf COM1, die Schnittstelle wird ungefragt umgestellt | mit serieller Maus rechnerisch 8 ms je Zeichen bei gesperrten Interrupts | `KMAIN.C:28, 91` |
| F12 | `warteauf` rechnet um Mitternacht falsch und wartet endlos, wenn INT 8 nicht mehr läuft | bisher ohne Wirkung, USB ab 1.1 kann betroffen sein | `KDRV.C:79` |
| F14 | `KERN32.md` nennt DS:DX (richtig DS:SI) und „die letzten 16 KB“ (richtig: die ersten) | Doku falsch | `KERN32.md:68-69` |

## 3. Was andere Systeme lehren

| System | Übernehmen | Vermeiden |
|---|---|---|
| **Windows 3.x/9x** | DOS bleibt als Hülle für Hooks und residente Programme, die Arbeit macht der 32-Bit-Kern. Nur sichere Übernahme vom BIOS. Startvermerk gegen Hänger | ein globaler kritischer Abschnitt, an dem alles wartet; gemeinsame, je Fenster kopierte DOS-Daten; Desktop und Kern in derselben gefährdeten Umgebung |
| **OS/2** | Trennung von echtem Treiber und virtuellem Gerät; eigene DOS-Umgebung je Fenster; Einstellungen je Programm | zu viele Einstellungen; unbekannte ISA-IRQs gar nicht unterstützt |
| **Windows NT** | kleiner Chiptreiber über gemeinsamem Klassenteil; Prüfmodus für Treiber; Absturzbericht am Dateisystem vorbei | keine Block-Gerätetreiber für DOS, kaum Hardwarezugriff: für RD2 zu streng |
| **Linux** | asynchrone Aufträge mit Frist und Abbruch; Ressourcen hängen am Gerät; gestufte Fehlerbehandlung | ständig wechselnde innere Schnittstelle, großer Objektunterbau |
| **BSD** | Prüfung ohne Nebenwirkung; DMA-Anforderung wird beschrieben; eine SCSI-Schicht auch für ATAPI | |
| **MINIX, QNX** | fehlerhaften Treiber abschalten, Netz oder Drucker neu starten | Treiber als eigene Prozesse: auf 386 und 486 zu teuer [S] |
| **UDI** | | eine Schnittstelle einfrieren, die niemand im Alltag benutzt |
| **Windows 95 USB-Nachrüstung** | | Sie brauchte neue Fassungen zentraler Kernteile. Genau das soll 2.0 verhindern |

## 4. Aufbau

```
 Programme     RD2-Oberfläche und RD2-Programme | DOS-Programme | DPMI-Programme
               ---------------- V86 / Ring 3 -------------------------------
 DOS-Seite     INT 21h, 2Fh, XMS, EMS, DPMI  |  virtuelle Geräte (8042, PIC, PIT, LPT, Maus)
 Kern          Fäden, Speicher, Zeit, Besitzliste, Dateisystem, Zwischenspeicher, Geräteliste
 Klassen       Platte | CD | Eingabe | Drucker | Netz | Seriell | Ton | Bild
 Unterbau      SCSI-Schicht  |  USB-Kern mit Hubs
 Controller    ATA, IDE-DMA, 53C8xx ... | UHCI, OHCI, EHCI, xHCI
 Bus           PCI | ISA | ISA-PnP | BIOS (Rückfallweg)
```

**Grundregeln**
1. **Treiber kennen nur ihre Nachbarschicht.** Ein USB-Stick meldet der SCSI-Schicht ein Gerät, sonst nichts.
2. **Echtes und virtuelles Gerät sind getrennt.** Eine USB-Maus und eine PS/2-Maus liefern dieselben Ereignisse. Was ein DOS-Programm davon sieht, entscheidet das virtuelle Gerät.
3. **Der Kern besitzt alles** (Speicher, IRQ, Ports, DMA, Zeitgeber, Aufträge) und kann es einem Treiber wieder abnehmen.
4. **Das BIOS bleibt der Rückfallweg** für Bildschirm, Tastatur und Platte und wird dauerhaft mitgetestet.
5. **Kern klein halten.** USB, SCSI, CD, Drucker und Ton sind Module und werden nur geladen, wenn ein passendes Gerät da ist.

## 5. Ausführung: Fäden, Kontexte, Sperren

Dieser Abschnitt ist der heikelste. Jede Regel hier schließt einen durchgespielten Ablauf, der sonst hängt oder Daten zerstört.

### 5.1 Fäden
- Jede DOS-Maschine und jede wartende Kernarbeit bekommt einen **Faden** mit eigenem Kernstapel und Schutzseite darunter.
- **Im Kern wird nicht zwangsweise umgeschaltet.** Ein Faden gibt nur ab, wenn er wartet oder ausdrücklich abgibt. Programme (V86, Ring 3) werden per Zeitgeber umgeschaltet.
  Das vermeidet auf einem Prozessor die meisten Wettläufe und braucht kaum Sperren.
- Interrupts sind im Kern **offen**, außer in kurzen, gekennzeichneten Abschnitten. Lange Schleifen (freie Cluster zählen) geben regelmäßig ab.
- Verschachtelte V86-Aufrufe (BIOS, INT-8-Kette, INT 24h) bleiben je Faden streng geschachtelt. Fäden hängen nur noch über Sperren und Aufträge zusammen.
- Jeder Faden, der V86-Ebenen aufbaut, hat einen **eigenen Hilfsstapel** im unteren Speicher seiner Maschine. Heute gibt es dort nur einen.
- Interrupt und Nacharbeit laufen auf einem eigenen Stapel, damit nicht jeder Fadenstapel Platz dafür braucht.
- Stapelgröße: Start mit 16 KB je DOS-Maschine, 8 KB je Kernfaden [S]. Vor dem Festlegen den Verbrauch mit Füllmuster messen; heute sind es 32 KB für alle.
- **Beenden ist zweistufig.** Ein Fehler markiert das Programm und beendet nur die oberste V86-Ebene. Darunter wartende Kernebenen laufen zu Ende oder brechen ihren Auftrag ab und warten auf dessen Fertigmeldung.
  Erst auf der untersten Ebene, ohne Sperre und ohne Auftrag, werden Dateien und Speicher freigegeben. Eine Ebene mit Sperre oder Auftrag wird nie übersprungen. Das gilt auch für Strg+C, INT 24h „Abbruch“ und 4Ch aus einem Behandler.
- **Grenze:** Alle RD2-Programme teilen sich Maschine 0 und damit einen Faden. Wartet eines auf eine defekte Diskette, stehen die anderen weiterhin; Mauszeiger, Klang, Treiber und andere Maschinen laufen.
  Abhilfe wäre ein Dateidienst für RD2, der sofort zurückkehrt und später fertig meldet. Das ist ein eigenes Vorhaben.

### 5.2 Drei Kontexte

| Kontext | Interrupts | Erlaubt | Verboten |
|---|---|---|---|
| **I** Interrupt | gesperrt | Gerät quittieren, merken, Nacharbeit einreihen, Auftrag fertig melden | warten, Speicher holen, BIOS, Dateien |
| **N** Nacharbeit, Zeitgeber, Fertigmeldungen | offen, nie verschachtelt | neue Aufträge absenden, Speicher aus festem Vorrat | warten, BIOS, Dateien |
| **W** wartefähig (Faden) | offen | alles | unter einer Sperre auf Arbeit warten, die dieselbe Sperre braucht |

Jeder Dienst nennt seine erlaubten Kontexte. Der Kern prüft das bei **jedem** Aufruf, auch in der ausgelieferten Fassung.

**N kann W an jeder Stelle unterbrechen.** Daten, die beide benutzen, ändert W nur bei aufgehaltener Nacharbeit. Prüfen und Schlafenlegen ist ein einziger, unteilbarer Dienst; sonst ginge eine Fertigmeldung dazwischen verloren.

### 5.3 Sperren
- **Dateisystem:** eine Sperre je Laufwerk.
- **Zwischenspeicher:** keine Sperre, die über ein Warten gehalten wird, sondern „in Arbeit“ je Sektor. Verdrängt werden nur saubere Sektoren. Ungeschriebenes schreibt der Faden des jeweiligen Laufwerks; je Laufwerk bleibt ein Mindestanteil frei. So hält eine Diskette keine Festplatte auf.
- **BIOS:** eine Sperre für INT 13h und alles, was dieselbe Hardware benutzt, auch wenn ein Programm es aufruft. Zugriffe über eigene Treiber nehmen sie **nie**.
  - **Aufrufe, die unbegrenzt warten, nehmen sie nie**, vor allem INT 16h. Der Kern bildet das Warten auf Tasten selbst nach. Sonst stünde jede BIOS-Platte bis zum nächsten Tastendruck.
  - Plattenaufrufe laufen **immer in Maschine 0**, denn nur ihre BIOS-Daten passen zur Hardware. INT 13h anderer Maschinen nimmt der Kern an und kopiert um.
  - Während die Sperre gehalten wird, gehen die IRQs des BIOS (Diskette 6, Platte, Karte) und der Zeitgeber an die Ebene, die sie hält.
  - BIOS-Aufrufe laufen immer mit **echter** Interruptsperre, unabhängig von der Schutzstufe. Sonst könnte ein IRQ mitten in die DMA-Programmierung der Diskette fallen.
- **Feste Reihenfolge:** Laufwerk, dann BIOS. Der Prüfmodus meldet Verstöße.

**Programmcode unter Sperren**
- INT 24h und INT 28h laufen erst, wenn alle Sperren frei sind. Danach wird der Zustand neu geprüft.
- **Interruptbehandler lassen sich nicht so lange aufhalten**, sonst stehen Maus und Musik. Sie laufen als Ebene obendrauf, auch während der Faden wartet und eine Sperre hält. Dafür gilt:
  1. InDOS ist gesetzt, solange der Faden eine Laufwerkssperre hält.
  2. **Eine solche Ebene wartet nie auf eine Sperre.** Ist sie belegt, bekommt der Aufruf einen Fehler („Laufwerk belegt“).
  3. INT 13h nimmt keine Laufwerkssperre, sondern reiht sich beim Controller ein. Betroffene Sektoren im Zwischenspeicher werden nur als veraltet vorgemerkt, nie sofort verworfen. Ist das BIOS belegt: Fehler „nicht bereit“.
  4. Kein Zeiger in den Zwischenspeicher überlebt ein Warten oder einen BIOS-Aufruf. Uhrzeit und Datum für Dateien kommen aus der Kernuhr.
  5. Fremde Aufrufe werden am Rahmen erkannt, nicht an einem Zähler.

### 5.4 Zeit
- Der Kern bekommt eine eigene, nie rückwärts laufende Uhr. Quelle: TSC, wenn der Prozessor ihn meldet und er laufend zu einem zweiten Zeitgeber passt, sonst Zähler 0.
- Zähler 0 läuft dazu in Betriebsart 2. In Betriebsart 3, wie sie das BIOS einstellt, ist der Zählerstand doppeldeutig.
- Zeitgeber für Treiber: Struktur gehört dem Aufrufer, einmalig oder wiederholt, Angabe in ms. `loeschen` und `loeschen_und_warten` sind getrennte Dienste.
- Stellt ein Programm im V86-Modus den Zeitgeber um, sieht der Kern das über eine Portfalle und rechnet um. **Bei DPMI-Programmen der Stufe „Schnell“ geht das nicht** (7.2). Dort hängen Fristen am TSC oder an der Echtzeituhr.
- Die Echtzeituhr als Ersatz verlangt, dass der Kern 70h/71h je Maschine nachbildet und INT 15h/83h und 86h selbst beantwortet.
- Keine dauerhaft hohe Taktrate. Laut Windows-DDK kostete 1 ms auf manchen Rechnern 10 % Leistung.
- Bevor eine Frist als abgelaufen gilt, fragt der Kern den Controller ab. Ein Programm mit gesperrten Interrupts darf keinen falschen Fehler auslösen.

## 6. Treiberschnittstelle 2.0

### 6.1 Regeln für dauerhafte Verträglichkeit
1. Jede **Anmeldestruktur** beginnt mit `{ u16 groesse; u16 fassung; }`. Der Kern kopiert `min(Größe des Treibers, eigene Größe)` in eine genullte Kopie und verlangt nur die Mindestgröße der ersten Fassung.
   **Ist die Struktur länger als bekannt, müssen die überzähligen Bytes null sein.** Sonst lehnt der Kern mit „neuere Fassung nötig“ ab, statt einen Wunsch wie „schreibgeschützt“ still zu übergehen. Aufträge folgen eigenen Regeln (6.5).
2. Neue Felder nur am Ende. Null heißt immer „nicht angegeben“. Reservierte Felder müssen null sein, der Kern prüft das.
3. Nur feste Breiten und feste Ausrichtung. Der Bau prüft jede Strukturgröße.
4. **Dienste sind nach Gebieten getrennt:** `schnittstelle(gebiet, fassung)` liefert eine Tabelle oder 0. So wächst USB, ohne Netz zu berühren.
5. **Eingefroren wird je Gebiet, nicht alles auf einmal.** Ein Gebiet ist „vorläufig“ oder „fest“. Vorläufige Gebiete dürfen brechen, der Lader verlangt dort genau gleiche Fassung.
6. Fest wird ein Gebiet erst, wenn **mindestens zwei verschiedenartige Treiber** es benutzen und einer davon auf echter Hardware lief.
7. Je fester Fassung bleibt ein **fertig übersetzter** Testtreiber im Testbestand. Er wird nie neu übersetzt und läuft bei jedem Bau mit.
8. Muss etwas unverträglich werden, bekommt es eine neue Gebietsnummer oder Hauptfassung. Die alte bleibt daneben bestehen.
9. Treiber sehen nie Zeiger auf Kernstrukturen, nur Nummern.

### 6.2 Dateikopf und Laden
Der heutige Kopf (harmloser DOS-Treiber vorn) bleibt. Dazu kommen: Kennung `RDK2`, Name, Hersteller, Treiberfassung, benötigte Gebiete mit Mindestfassung, tatsächlicher Bedarf an BSS (statt fest 64 KB), Prüfsumme und eine **Passliste** (PCI-Nummern oder -Klasse, USB-Klasse, PnP-Kennung, „nur auf Wunsch“).

- **Der Kern öffnet nicht jede Datei.** `mktlst.py` übernimmt die Passlisten in das vorhandene Verzeichnis `TREIBER.LST`. Rangfolge und Teststand gelten wie in `HARDWARE.md`; eine zweite Bewertung daneben gibt es nicht.
- **Startfolge:** Startlaufwerk über das BIOS, `TREIBER.LST` lesen, passende Treiber laden, danach neue Laufwerke anhängen. `DEVICE=` hat Vorrang und kann einen Treiber auch sperren.

### 6.3 Lebenslauf eines Treibers

```c
typedef struct {                    /* Entwurf, noch nicht festgelegt */
    u16 groesse, fassung;
    int  (*pruefe)(GERNR g);        /* W: 1 = passt; aendert nichts, behaelt nichts */
    int  (*start)(GERNR g);         /* W: Geraet uebernehmen */
    void (*weg)(GERNR g);           /* N: Geraet ist abgezogen, keine Zugriffe mehr */
    int  (*ruhe)(GERNR g, u32 ms);  /* W: Auftraege beenden, Cache leeren, Interrupt aus, DMA aus */
    int  (*weiter)(GERNR g);        /* W: nach ruhe */
    void (*ende)(GERNR g);          /* W: danach nimmt der Kern alles zurueck und meldet Reste */
    void (*abfragen)(GERNR g);      /* I: wie Interrupt; nie, waehrend Code desselben Treibers unterbrochen ist */
    int  (*schalter)(GERNR g, const char *name, const char *wert);
} KTREIBER2;
```

- **Fehlt ein Rückruf**, gilt ein festgelegtes Verhalten (zum Beispiel: ohne `ruhe` kein Entladen im Betrieb).
- **Fristen setzt der Kern**, nicht der Treiber.
- **`weg`** sperrt zuerst neue Aufträge und bricht laufende ab. Erst wenn kein Rückruf und kein `start` mehr läuft, folgt immer `ende`.
- Absenden, Abbrechen und Zurücksetzen stehen in der Tabelle des jeweiligen Gebiets, nicht hier.

**Eine Abschlussroutine für alle Wege:** INT 19h, Strg+Alt+Entf (vor dem BIOS erkannt), Neustart über Port 64h und 92h, Sprung nach FFFF:0, Ausschalten per APM (INT 15h/5307h) und ein Dienst für RD2.
Reihenfolge: Programme, Dateisysteme, Klassen, Controller, Busse. **DMA ist aus, bevor der Rechner neu startet.** Hält ein Treiber seine Frist nicht ein, geht es trotzdem weiter.
RD2 startet heute an mehreren Stellen direkt über Port 64h neu; diese Stellen benutzen dann den Dienst. Strg+Alt+Entf bleibt der Neustart.

### 6.4 Geräteliste und Besitz
- Flache Tabelle statt Objektbaum: Nummer, Elterngerät, Bus, Kennungen, Klasse, Zustand, Treiber, Ressourcen; etwa 64 Bytes je Gerät [S].
- Jeder Port, IRQ, DMA-Kanal, Speicherbereich, Zeitgeber und Auftrag trägt einen Besitzer: Treiber, DOS-Maschine, BIOS oder frei. Doppelte Vergabe wird abgelehnt und mit Namen beider Besitzer protokolliert.
- 16-Bit-Treiber in RD2 (Sound Blaster, NE2000 über `RDTREIB`) melden ihre Ressourcen über INT 2Fh/D7h ebenfalls an. Heute kann derselbe IRQ doppelt vergeben sein [A].
- **Besitzeinheit ist der Anschluss** (IDE-Kanal, SCSI-Karte, USB-Controller), nicht die einzelne Platte. Ein Treiber übernimmt alle Geräte daran oder keins. Sonst greifen BIOS und Treiber gleichzeitig auf denselben Kanal zu, mit DMA droht Datenverlust.
  Vor jedem Rückfall auf das BIOS wird der Kanal ruhiggestellt und zurückgesetzt.
- Solange ein CD-Laufwerk über `RDCD.COM` läuft, nutzt ATA auf diesem Kanal kein DMA und gibt während eines Auftrags nicht ab.
- **ISA wird nie blind abgesucht.** Nur mit Eintrag, PnP-Angabe oder auf ausdrücklichen Wunsch, ab Etappe 4 mit Startvermerk (10.4).

### 6.5 Aufträge
Ein Auftrag besteht aus einem gemeinsamen **Kopf** und einem **Teil je Gebiet** mit eigener Fassung. So ändert ein neues Feld für USB nichts an Platten.

```c
typedef struct {                    /* Kopf, Entwurf */
    u16 groesse, fassung;
    u16 gebiet, befehl; GERNR geraet; u32 merkmale;
    u32 richtung;                   /* keine, vom Geraet, zum Geraet */
    KSTUECK *liste; u16 stuecke, stueckgroesse;   /* je Stueck: Adresse im Kern, Busadresse, Laenge */
    u32 laenge, fertig;             /* in Bytes: verlangt, tatsaechlich */
    u32 frist_ms; i32 ergebnis; void (*rueckruf)(void *auftrag); void *nutzer; void *teil;
} KAUFTRAG;
```

| Teil | Felder |
|---|---|
| Platte, CD | Blocknummer als zwei u32, Blockgröße |
| SCSI | Befehl, Befehlslänge, Status, Sense mit Länge |
| USB | Endpunkt, Steuerpaket, Abfrageabstand, „kurzes Paket erlaubt“; für isochron Startrahmen und Länge und Ergebnis je Paket |
| Seriell, Drucker, Netz | nach Bedarf. Empfang im Netz und Eingaben sind **keine** Aufträge, sondern Ereignisse vom Treiber an den Kern |

1. **Aufträge legt der Kern an und gibt sie frei** (`auftrag_holen(gebiet, fassung)`). Sie werden nie kopiert. Kernfelder liegen außerhalb der sichtbaren Struktur.
2. Absenden kehrt sofort zurück. Synchrone Aufrufe sind nur eine Hülle: absenden, warten, Ergebnis.
3. **Genau eine Fertigmeldung, und erst, wenn alle Unteraufträge fertig sind.** Das gilt auch bei Abbruch und gezogenem Stecker. Eine zweite wird verworfen und protokolliert.
4. Abbrechen ist eine Bitte. **Der Puffer gehört dem Gerät bis zur Fertigmeldung.**
5. Meldet ein Gerät auch nach allen Fehlerstufen nicht fertig, schaltet der Kern dessen DMA ab und beendet den Auftrag erst dann selbst. Lässt sich DMA nicht sicher abschalten, bleiben Puffer und Auftrag bis zum Neustart gesperrt.
6. Die Fehlerstufen liegen im Kern: wiederholen, abbrechen, Gerät, Bus, Controller zurücksetzen, abmelden.
7. Wiederholt wird nur, was gefahrlos ist: Plattenzugriffe ja, Drucken nein.
8. **Jede Schicht hat je Gerät einen eigenen festen Vorrat** für mindestens einen vollständigen Schreibvorgang. Er wird bei `start` angelegt, ohne ihn scheitert `start`. Ein gemeinsamer Vorrat könnte sich selbst verklemmen.
9. Für PIO-Platten gibt es einen kurzen Weg ohne Umwege, damit der 386 nichts verliert.

### 6.6 Gebiete

| Nr. | Gebiet | Inhalt | Beweis durch |
|---|---|---|---|
| 1 | Grund | Protokoll, Zeit, Zeitgeber, Nacharbeit (auch aufhalten), Fäden, unteilbares Warten, Sperren | alle |
| 2 | Speicher | holen, freigeben, DMA nach Anforderung (Größe, Ausrichtung, höchste Adresse, Grenze, Stückzahl), Abgleich vor und nach DMA, Gerätespeicher | alle |
| 3 | Geräte | Liste, Besitz, IRQ, Ports, ISA-DMA | alle |
| 4 | PCI | Suche, Konfigurationsraum, Bereiche mit Länge, Unterkennung | IDE-DMA, UHCI, 53C8xx |
| 5 | Platte | Sektorgröße, Leeren, Schreibschutz, Wechsel, BIOS-Zuordnung wahlfrei | ATA, SCSI-Schicht |
| 6 | SCSI | Befehl absenden, Ziel, LUN, Fehlerstufen | USB-Speicher, ATAPI, 53C8xx |
| 7 | USB | Gerät, Endpunkte, vier Übertragungsarten, Ein- und Abstecken | Speicher, HID, Drucker |
| 8 | Eingabe | Tasten als Kennung und Zustand, Bewegung, Rad, Achsen | USB-HID, PS/2 |
| 9 | Netz | Rahmen senden und empfangen, Verbindung, Mehrfachempfang | NE2000, zweite Karte |
| 10 | Drucker | Datenstrom, Zustand, Abbruch | LPT, USB-Drucker |
| 11 | Seriell | Datenstrom, Leitungen, Rate | 16550 |
| 12 | Ton | nur reserviert | später |
| 13 | Bild | nur reserviert | später |
| 14 | DOS-Maschine | Ports abfangen, virtuelle IRQs, INT-Dienste, Programmspeicher geprüft kopieren | 8042, PIC, LPT |

- **Gebiet 14 führt überall eine Maschinennummer**, auch solange es nur Maschine 0 gibt. `dienst2f` und `KREGS` aus Fassung 1.1 gehen darin auf.
- Isochrone USB-Übertragung ist ein eigenes Untergebiet und bleibt vorläufig, bis ein echter Treiber sie benutzt.
- Ton und Bild werden erst entworfen, wenn ein echter Treiber ansteht. Heute arbeiten sie in RD2 mit eigenen, bewährten Schnittstellen weiter.

### 6.7 Umgang mit Fassung 1.x
**Entschieden am 30.12.2026:** Seit der Testfassung vom 29.12. sind `.K32` veröffentlicht. Treiber mit dem Kopf `RDK1` bleiben ladbar, 2.0 kommt als Kopf `RDK2` und Gebiete daneben (docs/KERN32.md). Der folgende Absatz war der Stand davor.

Es gibt noch keine veröffentlichten `.K32`. `ATA`, `NE2000` und `USB` werden zusammen umgestellt (`USB` zunächst unzerlegt), 1.x entfällt dann. So gibt es keine Etappe ohne USB. Vor dem ersten Push oder einer Testfassung ist das neu zu bewerten. Eine Übergangsschicht würde nur Altlasten einfrieren.

## 7. DOS-Maschinen und Verträglichkeit

### 7.1 Eine Struktur je Maschine
Alles, was heute global ist, zieht in eine Struktur `DOSM`: PSP, DTA, aktuelles Laufwerk und Verzeichnisse, letzter Fehler, InDOS, Handles, XMS, DPMI-Programme, Porttabelle, virtueller PIC, Zeitgeber, Bildzustand, FPU, Seitenverzeichnis.
Dateisystem und Zwischenspeicher liegen **einmal** im Kern.

- **Maschine 0** ist RD2 samt seinen Programmen, linear gleich physisch wie heute. Hier laufen auch alte DOS-Treiber.
- **Weitere Maschinen** haben ein eigenes erstes Megabyte. Der Weg von OS/2 und NT, nicht der von Windows: keine gemeinsam benutzten, kopierten DOS-Daten.
- **Fremde DOS-Programme laufen langfristig nicht in Maschine 0.** Sonst reißt ein Absturz die Oberfläche mit.
- **Koprozessor:** Zustand beim Wechsel der Maschine sichern; ohne 387 meldet der Kern das richtig (F22). Treiber rechnen nicht mit Gleitkomma.
- Für mehrere Maschinen wirken Dateisperren (INT 21h/5Ch), Öffnen mit Freigabeart und Laufwerkssperren (440Dh) wirklich. Heute meldet der Kern bei Laufwerkssperren nur Erfolg [Q].

### 7.2 Schutzstufen je Programm

| Stufe | Technik | Vorgabe für |
|---|---|---|
| **Schnell** | IOPL 3 wie heute. Im V86-Modus sind nur Ports gesperrt, die ein Treiber besitzt | RD2 und seine Module auf allen Rechnern; Vollbild auf 386, 486 und Pentium-Klasse ohne VME |
| **Geschützt** | IOPL 0, Interruptsperre nur vorgespielt; auf dem Pentium mit VME fast ohne Kosten | Vollbild auf Pentium mit VME; Fenster und Hintergrund überall |
| **Allein** | Kern hält Treiber an und startet klassisches DOS neu, danach zurück zu RD2 | VCPI, eigene Schutzmodusprogramme, zeitkritische Demos |

- **Wichtige Grenze von „Schnell“:** Im Schutzmodus wirkt die Portsperre bei IOPL 3 nicht. DPMI-Programme, also viele große Spiele, haben dort **alle** Ports: keine Sperre für Plattencontroller, kein virtueller 8042, kein Mitlesen des Zeitgebers.
  Der Kern quittiert ihre IRQs dann nicht selbst, sonst würde doppelt quittiert. Ob DPMI-Programme auf 386 und 486 besser mit IOPL 0 und einzeln freigegebenen Ports laufen, entscheidet die Messung in Etappe 6.
- **RD2 bleibt „Schnell“.** Die 3D-Treiber sperren Interrupts mit `PUSHFD`/`CLI`/`POPFD`; unter IOPL 0 blieben sie danach gesperrt. Kartenspeicher über INT 31h/0800h bleibt erlaubt, gesperrt werden Hauptspeicher und Bereiche mit Treiberbesitzer.
- `POPF` und `IRET` ändern im Schutzmodus bei IOPL 0 die Interruptsperre still nicht. DOS/4GW, PMODE/W, DOS/32A und CWSDPMI-Programme müssen vor der Vorgabe „geschützt“ einzeln geprüft sein.
- Sperrt ein geschütztes Programm Interrupts länger als etwa 60 ms, nimmt der Kern ihm trotzdem die Zeitscheibe ab und protokolliert. Beendet wird nur auf Wunsch.
- VME per CPUID erkennen, abschaltbar halten. Es braucht 32 Bytes vor der Porttabelle, das ist beim Aufbau der TSS zu berücksichtigen.

### 7.3 Ports

| Gerät | Vorgehen |
|---|---|
| Tastatur 60h/64h | virtueller 8042 je Maschine mit Warteschlange und Abstand zwischen Bytes. So sehen alte Programme auch eine USB-Tastatur |
| PIC 20h, A0h | virtuell je Maschine; das echte Quittieren macht der Kern. Seltene Betriebsarten weglassen und protokollieren |
| Zeitgeber 40h bis 43h | nachgebildet oder direkt, je Programm; während BIOS-Aufrufen direkt |
| Plattencontroller | gesperrt, sobald ein Treiber ihn besitzt |
| Port 92h, A20 | abgefangen, A20 bleibt für den Kern immer an |
| DMA-Controller | in Maschine 0 direkt, sonst umrechnen oder Zwischenpuffer |
| CMOS 70h/71h | abgefangen, sobald der Kern die Echtzeituhr benutzt; Auswahl je Maschine gemerkt |
| VGA, Sound, Joystick 201h | heiße Ports **nicht** abfangen; Besitz regeln. Text im Fenster, Grafik im Vollbild, Grafik im Hintergrund anhalten |

Kosten: Eine Falle kostet auf dem 386 nach Handbuch rund 180 Takte nur für Hin- und Rückweg, bei 16 MHz etwa 11 µs [S]. Deshalb wird jeder Port einzeln begründet und gemessen.
Je Maschine genügt eine Tabelle für die Ports 0 bis 3FFh (128 Bytes). Höhere Ports teilen sich eine.

### 7.4 Interrupts an Programme
- Je Leitung eine Liste: beliebig viele Treiber, dahinter **höchstens ein** V86-Ziel (BIOS, eine Maschine oder „Vordergrund“). Meldet sich kein Treiber, wird die Leitung bei Pegel maskiert und dem V86-Ziel zugestellt, bis dieses quittiert oder eine Frist abläuft.
- Solange eine Leitung maskiert ist, fragt der Zeitgeber alle Treiber daran direkt ab. So bleibt USB nicht taub, wenn eine SCSI-Karte mit BIOS dieselbe Leitung benutzt.
- Unbekannte ISA-IRQs gehen an die Maschine, die sie freigibt. So funktionieren alte Karten mit eigener Software weiter.
- **Nach dem EOI ist eine Leitung wieder frei**, wie beim echten PIC. Nicht erst nach dem IRET: RD2 schaltet seine Programme im Zeitgeber-Behandler um, der Rahmen bleibt dabei liegen. Gebremst werden nur Schübe nachgeholter Interrupts.
  Die Rücksprungadresse auf dem Programmstapel bleibt unverändert, denn RD2 wertet sie aus. **Pflichttest: zwangsweises Umschalten der RD2-Programme.**
- **Hooks bleiben sichtbar:** Hat ein residentes Programm INT 13h, 21h, 25h, 26h oder 2Fh verbogen, läuft der Aufruf durch seine Kette, sonst direkt im Kern.

### 7.5 Lücken gegenüber DOS, nach Nutzen geordnet

| Rang | Thema | Bemerkung | Umfang |
|---|---|---|---|
| 1 | Absturz beendet nur das Programm (F6 bis F9) | Voraussetzung für alles | klein bis mittel |
| 2 | `.SYS`-Zeichentreiber, danach Blocktreiber | Notweg für alte Hardware (ASPI, Scanner, CD) | mittel, groß |
| 3 | UMB und EMS | mit Paging im Kern gut machbar; viele Spiele brauchen EMS | mittel |
| 4 | INT 2Fh/12xxh, 5D0xh, SHARE, 5Ch | für MSCDEX-ähnliche Programme, Netz und Datenbanken | mittel |
| 5 | FCB-Funktionen | sehr alte Programme | mittel |
| 6 | 4B05h, 5803h, 53h, 1Bh, 1Ch, übrige IOCTL, `FILES`, `COUNTRY`, `LASTDRIVE`, andere Codepages als 437 | Einzelheiten | klein je Punkt |
| 7 | VDS (INT 4Bh) | nötig für Busmaster-`.SYS` | klein, solange Maschine 0 gleich physisch ist |
| 8 | Lange Dateinamen (INT 21h/71h) | betrifft auch RD2-Oberfläche | groß |
| 9 | VCPI | **nicht** im normalen Betrieb: Es gibt dem Programm den ganzen Rechner. Weg: „Allein“ | |

### 7.6 Einstellungen je Programm
Höchstens zehn sichtbare Schalter: Fenster/Vollbild/Allein, Schutzstufe, Zeitgeber, Hintergrund, Leerlauf, Speichergrenzen, DOS-Fassung, Tonbesitz, Startdateien, RD2 verbergen.
Dazu eine Textdatei mit bekannten Programmen, erkannt an Name **und** Größe. Treiber können eigene Schalter als Name und Wert ergänzen; Unbekanntes bleibt erhalten und wird übergangen.

### 7.7 Verträglichkeit wird gemessen
- **Funktionsvergleich:** ein Testprogramm ruft jede INT-21h-Funktion mit gültigen und ungültigen Werten auf FreeDOS und auf RDKERN auf und vergleicht Register, Fehler und Datenträger. Abweichungen kommen in eine Liste: Fehler oder begründet.
- **Programmliste:** freie Programme und eigene Software, je Eintrag Ergebnis, Einstellung, Rechner, Karte, BIOS.
- Beides wird veröffentlicht. So steht statt „100 %“ eine überprüfbare Zahl.

## 8. Speicher

- **Seitenvergabe** für zusammenhängende Bereiche mit höchster Adresse und Grenze, darüber eine **Kleinvergabe** für Stücke unter 4 KB. Heute kostet jedes kleine Stück 4 KB [Q].
- **Tatsächlicher BSS-Bedarf** statt 64 KB je Treiber [Q]. Bei vier Treibern spart das auf kleinen Rechnern bis zu rund 250 KB [S].
- **Eiserne Reserve** des Kerns für Schreiben, Fehlermeldung und Beenden eines Programms.
- **Eine Kasse** für XMS, EMS, DPMI, UMB und Maschinen mit Obergrenze je Programm. Das setzt Regel 4 aus `PLAN_SPEICHER.md` auf Kernebene um. Treiberspeicher liegt außerhalb dessen, was Programme über XMS oder INT 15h erreichen.
- **Zwischenspeicher wächst und schrumpft** mit dem freien Speicher, statt fest 256 oder 512 KB.
- **Umkopierpuffer** unter 16 MB einmal beim Start anlegen, nur wenn eine ISA-Karte mit DMA gemeldet ist.

Heute auf 4 MB gerechnet: rund **940 KB** für Kern (155), Zwischenspeicher (272), Kernseiten (384), DPMI-Tabellen (48), Seitentabellen (12) und ATA (68) [S]. Der größte Posten sind Kernseiten, die künftig erst bei Bedarf geholt werden.

| Rechner | Ziel [S, zu messen] |
|---|---|
| 386, 3 bis 4 MB | alles oben Genannte zusammen höchstens 768 KB; eine DOS-Maschine; keine USB- und SCSI-Module |
| 8 MB | eine zusätzliche DOS-Maschine |
| 16 MB und mehr | mehrere DOS-Maschinen, größerer Zwischenspeicher |

**Dateigröße:** `RDKERN.SYS` hat 64.190 von 65.536 erlaubten Bytes [Q]. Laut Kommentar im Startcode trägt der Lader 128 KB. Die Grenze muss steigen; vorher ist der Platz auf der Startdiskette zu prüfen.

## 9. Dateisystem und Datensicherheit

**Zwei Regeln:** Nie auf etwas zeigen, das noch nicht geschrieben ist. Nie etwas neu verwenden, solange auf dem Datenträger noch ein alter Zeiger darauf besteht.

| Vorgang | Schreibreihenfolge | Schlimmster Rest nach Stromausfall |
|---|---|---|
| Anlegen, Anhängen | Daten, neues Kettenende, Verweis darauf, Verzeichnis | verlorene Cluster |
| Löschen | Verzeichnis, dann FAT | verlorene Cluster |
| Kürzen | Verzeichnis, neues Kettenende, Rest frei | verlorene Cluster |
| Überschreiben | erst alten Inhalt wie beim Kürzen lösen | wie oben, alter Inhalt weg |
| Verschieben | neuer Eintrag, dann alter; der alte bleibt, wenn der neue nicht geschrieben werden konnte | zwei Einträge auf dieselbe Datei |
| Ordner anlegen, verlängern | genullter Inhalt, Kettenende, Verweis, Eintrag oben | verlorener Cluster |

**Umsetzung**
- **Schranke** im Zwischenspeicher: Was davor liegt, ist geschrieben, bevor etwas danach geschrieben wird, auch beim Verdrängen. Wird ein Sektor geändert, der noch zu einem früheren Abschnitt gehört, schreibt der Kern zuerst diesen Abschnitt. Einen Sektor in zwei Abschnitten gibt es nie.
- **Freigegebene Cluster** werden erst wieder vergeben, wenn Verzeichnis und FAT geschrieben sind. Das gilt auch für Daten, die am Zwischenspeicher vorbeigehen.
- **Plattencache:** An jeder Schranke zwischen FAT und Verzeichnis wird er geleert. Kennt die Platte den Befehl nicht, wird ihr Schreibcache abgeschaltet. Geht auch das nicht, meldet RD2 das Laufwerk als „ohne Schutz bei Stromausfall“. Die Kosten sind zu messen.
- **Doppelter Eintrag nach Verschieben** ist die einzige erlaubte Ausnahme. Nach unsauberem Ende wird vor dem ersten Schreiben darauf geprüft; bis zur Klärung ist das Laufwerk nur lesbar. Würde man einen der beiden löschen, wären die Daten des anderen frei.
- **Leeren** beim Schließen, nach kurzer Ruhe (Vorschlag 2 s), vor Programmstart, Neustart, Ausschalten und Auswerfen.
- **Schreibfehler:** Lässt sich ein Sektor endgültig nicht schreiben, wird das Laufwerk nur noch lesbar und RD2 meldet es. Ungeschriebenes dieses Laufwerks wird nach der Meldung verworfen, betroffene offene Dateien bekommen den Fehler. Je Laufwerk gibt es eine Obergrenze für Ungeschriebenes.
- **Kennzeichen „unsauber“** in FAT16 und FAT32 setzen; vorher prüfen, wie MS-DOS, FreeDOS und Windows 9x darauf reagieren. FAT12 hat keines, auf Disketten entfällt diese Erkennung.
- Prüfung des Laufwerks **anbieten**, zuerst nur lesend.
- Aufträge bis mindestens 64 KB, damit DMA sich lohnt. PIO gibt je Datenblock ab. Laufwerke werden nach dem Laden der Treiber neu gesucht, **ohne bestehende Buchstaben zu verschieben**.
- Kein Journal: Es bräche die Verträglichkeit mit DOS.

## 10. Stabilität und Fehlerverhalten

### 10.1 Wer stürzt, wer bleibt

| Fehler in | Folge |
|---|---|
| DOS- oder DPMI-Programm **in eigener Maschine** | Programm endet, seine Dateien werden geschlossen, Speicher, IRQ, DMA und Ports freigegeben, Bildmodus, Tastatur, Zeitgeber und PIC auf bekannten Stand. Meldung mit Adresse |
| DOS-Programm **in Maschine 0** (bis Etappe 9, auf 3 bis 4 MB immer) | wie oben. Der Kern prüft danach seine Einsprünge und die Speicherkette; sind sie beschädigt, startet RD2 neu |
| RD2 selbst (Maschine 0) | Dateisystem wird geschrieben, RD2 startet neu. **Ungespeicherte Daten der RD2-Programme sind verloren** |
| Treiber für Netz, Drucker, Eingabe, Ton | Treiber wird gesperrt, Interrupt und DMA aus, offene Aufträge mit Fehler beendet, ein Neustartversuch |
| Plattentreiber oder Kern | **keine Schreibzugriffe mehr**, Absturzbericht, Neustart. Weiterschreiben nach einem solchen Fehler ist gefährlicher als Anhalten |

### 10.2 Schutzmaßnahmen

| Maßnahme | 386 | ab 486 |
|---|---|---|
| Schutzseite unter jedem Kernstapel, Doppelfehler mit eigenem Stapel (Task-Gate) | ja | ja |
| Kern- und Treibercode nur lesbar | wirkt nicht, stattdessen Prüfsumme im Leerlauf | ja, mit WP |
| Adressen aus Programmen nur über geprüfte Kopierdienste | ja, prüft die Seitenrechte selbst, weil der 386 sie im Kern nicht beachtet | ja |
| Kontext, Größen, Besitzer, doppelte Fertigmeldung, Wächterwerte um Speicher | immer | immer |

Vor dem Einschalten von WP sind alle Stellen zu prüfen, an denen der Kern in schreibgeschützte Seiten von Programmen schreibt.

### 10.3 Prüfmodus
`RDKERN=PRUEF` (ab 8 MB): freigegebenen Speicher füllen, Schutzseite an jedem Block, Laufzeit im Interrupt messen, Reste beim Entladen melden, Sperrreihenfolge prüfen.
Stufe 2 nur für Tests: die n-te Speicheranforderung scheitert, Aufträge kommen verspätet oder werden abgebrochen.
**Jeder mitgelieferte Treiber muss den Prüfmodus fehlerfrei bestehen.**

### 10.4 Start und Absturz
- **Startvermerk:** Vor jedem Treiber wird „versuche X“ gesichert. Hängt der Rechner, wird genau X beim nächsten Start übergangen, gemeldet und lässt sich mit einem Klick wieder erlauben. Als gelungen gilt ein Start, wenn die Oberfläche steht.
- **Abgesicherter Start:** Taste oder zwei Fehlstarts. Keine `.K32`, alles über BIOS, VGA.
- **Läuft RD2 nur von Diskette**, wird kein Startvermerk geschrieben. Dort hilft nur die Taste.
- **Absturzbericht** in einen beim Einrichten fest angelegten, zusammenhängenden Bereich, am Dateisystem vorbei. Geschrieben wird nur, wenn die Prüfsumme der gemerkten Lage stimmt, und nur über einen kleinen eigenen PIO-Weg nach Zurücksetzen des Kanals. Geht das nicht, bleiben Bildschirm und Protokoll im Speicher. Inhalt: Fassung, Treiber, Register, Stapel, letzte Meldungen, keine Dateiinhalte.
- **`panik` ist lesbar**, auch aus dem Grafikmodus.
- **Protokoll als echter Ring** (letzte statt erste 16 KB). COM1 nur auf Wunsch.
- **Der Nutzer sieht, was läuft:** „C: über ATA mit DMA“ oder „C: über BIOS, weil …“.

### 10.5 Einrichten, Aktualisieren, Rückweg
- `INSTALL` bietet den neuen Kern oder FreeDOS an. Heute wird der Kern von Hand kopiert.
- **Der vorige Kern bleibt als eigene Datei erhalten.** Das Startstück prüft Länge und Prüfsumme und startet auf Tastendruck den vorigen.
- Aktualisieren: neue Datei schreiben, prüfen, erst dann umbenennen.
- Eine Startdiskette mit FreeDOS wird immer angeboten. **Rückweg und Startdiskette gibt es vor dem ersten Lauf auf echter Hardware.**
- Kern, Treiber und RD2 nennen ihre Mindestfassung und lehnen Unpassendes mit klarer Meldung ab.

## 11. Geräte: Vorgehen je Gruppe

### 11.1 IDE und Chipsatz
- Das BIOS richtet Chipsatz und Zeitwerte ein, RD2 übernimmt sie. Eigene Chipsatztreiber nur bei belegtem Nutzen.
- IDE-DMA nur, wenn Chipsatz bekannt **und** Platte meldet es **und** Probelesen stimmt mit PIO überein. Nach wiederholten Fehlern dauerhaft PIO, vermerkt für den nächsten Start.
- Ausnahmen in einer Liste. Linux vermerkt etwa Hänger beim PIIX4 mit DMA ohne UDMA.
- PCI-IRQs so lassen, wie das BIOS sie vergeben hat. `$PIR` nur, wenn ein Gerät keinen hat.

### 11.2 SCSI
Die SCSI-Schicht enthält Platte, Wechselplatte und CD einmal für alle: SCSI-Karten, ATAPI und USB. IDE-Platten behalten den direkten Weg.

| Rang | Familie | Warum |
|---|---|---|
| 1 | NCR/Symbios 53C8xx **oder** AMD 53C974 | beide in QEMU prüfbar |
| 2 | Adaptec AHA-154x, BusLogic | ISA-DMA unter 16 MB; laut Suchtreffern in 86Box |
| 3 | Adaptec AIC-7xxx | verbreitet, aber nur auf echter Hardware prüfbar |
| Rückfall | BIOS der Karte, später `.SYS` mit ASPI | |

### 11.3 USB
- `USB.K32` 1.1 wird zerlegt: USB-Kern mit Hubs; Controller UHCI, OHCI, EHCI, xHCI; Klassen Speicher, Eingabe, Drucker. Der Hardwareteil soll weitgehend erhalten bleiben.
- **Ablauf:** erst Übergabe vom BIOS bestätigen, dann Adressbereiche ausmessen. Bei Neustart zurückgeben. Windows 98 hängte sich hier auf manchen Rechnern auf.
- **Start vom USB-Stick:** Mit der Übernahme verliert das BIOS die Startplatte. Vorher schreibt der Kern alles weg und hat alle USB-Module im Speicher; danach erkennt er den Stick an Inhalt und Seriennummer wieder und behält den Buchstaben. Ist das nicht sicher, bleibt der Controller beim BIOS.
- **Der BIOS-Weg der USB-Tastatur bleibt an, bis der eigene Tastaturweg bereitsteht.** Damit ändert sich auch die heutige Rückfrage vor der ersten Suche.
- Tastatur und Maus zuerst im Boot-Protokoll; Rad und Zusatztasten danach. Tastenwiederholung macht der Kern.
- Besonderheiten einzelner Geräte stehen in einer Datei, nicht im Code.
- Drucker: Bei PCL, ESC/P und PostScript reicht ein Datenstrom. Reine Windows-Drucker brauchen je Modell einen eigenen Umsetzer und sind nicht geplant.

### 11.4 Eingabe, Drucker, Ton, Netz
- **Eingabe:** ein Ereignisstrom im Kern; RD2, INT 16h, INT 33h und der virtuelle 8042 bedienen sich daraus.
- **Drucker:** LPT und USB hinter derselben Klasse; INT 17h führt dorthin, wahlweise auch die LPT-Ports.
- **Ton:** zuerst nur Besitz regeln (Sound Blaster gehört RD2 oder einem DOS-Programm). Nachbildung für PCI-Karten ist ein eigenes Vorhaben.
- **Netz:** NE2000 umstellen, doppelte 16-Bit-Fassung nur noch für DOS. Zweite Karte mit Busmaster, zum Beispiel RTL8139 oder PCnet, als Gegenprobe.

## 12. Tempo: Ziele und Messung

Jeder Wert wird mit Rechner, Karte und BIOS notiert. Vergleich: heutiger Kern und FreeDOS auf demselben Rechner.

| Messung | Ziel [V] |
|---|---|
| Datei lesen und schreiben über PIO | nicht langsamer als der heutige Kern (Abweichung höchstens 3 %) |
| Datei lesen mit IDE-DMA (Pentium) | mindestens gleich schnell, deutlich weniger Prozessorlast |
| INT 21h ohne Plattenzugriff | höchstens 10 % langsamer als der heutige Kern |
| Längste Interruptsperre im Kern | unter 1 ms, auf dem 386 unter 2 ms |
| Längste Zeit im Kern ohne Abgabe | unter 2 ms, auf dem 386 unter 5 ms |
| Speicher auf 4 MB | wie Abschnitt 8 |
| Maus und Musik während einer großen Kopie | keine Aussetzer |

**Zuerst messen, dann festlegen:** Kosten einer Portfalle, eines INT 21h, eines Fadenwechsels und der Weg vom IRQ zum DOS-Behandler. Dazu fanden sich keine brauchbaren Zahlen für einen Kern dieser Art.

## 13. 8088 und 286

- Diese Rechner behalten den 16-Bit-Weg. Fäden, Schutz und die Schichten aus Abschnitt 4 gibt es dort nicht.
- **Gemeinsam bleiben:** Chip-Code in getrennten Dateien ohne Kern- und Zeigerannahmen (CH375, NE2000), Gerätekennungen, Fehlernummern, Dateiformate.
- Der Bau prüft, dass gemeinsamer Code für 8086 **und** 386 übersetzt.
- Der ISA-USB-Treiber wird als kleiner DOS-Blocktreiber gebaut. Erster echter Test: Commodore PC10-III (8088).

## 14. Tests

| Nr. | Test | Deckt auf |
|---|---|---|
| T1 | **Stromausfall:** alle Schreibzugriffe mitschreiben, Abbild nach jedem k-ten prüfen; zweiter Lauf ordnet Zugriffe zwischen zwei Leerbefehlen um; dritter mit Schreibfehlern | F1 bis F3, F16, F17 |
| T2 | **Bösartige Programme:** verbotene Befehle, zerstörte Speicherkette, `CLI`-Schleife, Schreiben auf Kernadressen, XMS-Überlauf | F6 bis F9, F15, F20, F23 |
| T3 | **Funktionsvergleich** INT 21h gegen FreeDOS | Verträglichkeit |
| T4 | **n-te Anforderung scheitert** bei jedem Treiberstart | F13, Aufräumen |
| T5 | **Fehlertreiber:** meldet nie, doppelt oder verspätet fertig; QEMU `blkdebug` | Fehlerstufen |
| T6 | **IRQ:** Dauerfeuer, Programm sperrt 2 s, Umschalten der RD2-Programme; ab Etappe 5 geteilte Leitung mit UHCI, Netz und SCSI über BIOS | Zeit, Zustellung |
| T7 | **Alte Treiber:** aufgehobene Fassung je Gebiet | Abschnitt 6.1 |
| T8 | **Dauerlauf** über Nacht: Kopieren, Netz, Ein- und Abstecken, Neustarts; Speicherstand vorher gleich nachher | Lecks |
| T9 | **Mehrere Platten:** drei und vier, gleiche Platten, INT 13h mit CHS, Master und Slave gemischt | F5, Besitz je Kanal |
| T10 | **Rechnerstufen:** 386 mit 4 MB und ohne 387 in 86Box, 486 mit 8 MB und Pentium mit 32 MB in QEMU, je mit und ohne Prüfmodus. QEMU kennt keinen 386 | alles, F22 |
| T11 | **Echte Hardware** nach festem Zettel: Pentium MMX, dazu möglichst ein 386 oder 486 | was QEMU nicht zeigt |
| T12 | **Residente Programme:** INT 13h aus dem Zeitgeber während Kopie und Diskettenzugriff; Zeitabfrage mit Nebenwirkung | F4, F19, Abschnitt 5.3 |
| T13 | **Neustart und Ausschalten** auf jedem Weg aus 6.3, mit laufendem DMA | Abschlussroutine |
| T14 | **Einzeltests** für Stapelüberlauf, COM1 mit serieller Maus, Mitternacht, Protokollring | F10 bis F12, F14 |

QEMU bildet Zeitverhalten, Chipfehler und Kohärenz nicht verlässlich nach. **Kein Gebiet wird ohne echten Rechner fest.**

## 15. Etappen

Jede Etappe ist für sich brauchbar, wird einzeln freigegeben und lässt sich zurücknehmen. Bis Etappe 6 bleibt FreeDOS mit `RD2.EXE` der Notweg.

| Nr. | Inhalt | Fertig, wenn | Umfang |
|---|---|---|---|
| **0** | Stand 1.1 einchecken. Fehler F1 bis F23, je mit Test. Protokollring, Messprogramm | T1, T2, T9, T12, T14 grün, Speicher nach Fehlstart unverändert | groß |
| **1** | Rückweg auf vorigen Kern, Startdiskette. **Erster Start auf dem Pentium**, Messwerte aus Abschnitt 12 außer DMA | RD2 läuft eine Stunde mit Kopieren, Maus, Ton; Werte notiert | klein bis mittel |
| **2** | Unterbau: Fäden, Kontexte, Zeit samt Portfalle am Zeitgeber, Sperren, zweistufiges Beenden, Besitzliste, Struktur `DOSM` (nur Maschine 0), Kleinvergabe | alle bisherigen Tests gleich, T12, Tempo in den Grenzen | groß |
| **3** | Prüfmodus. Abschlussroutine. Schnittstelle 2.0 vorläufig: Gebiete 1 bis 5, 9 und 14. ATA mit PIO, dann DMA; NE2000 und `USB.K32` (unzerlegt) umgestellt | T4, T5, T6 ohne geteilte Leitung, T13 | groß |
| **4** | Startvermerk, abgesicherter Start, Absturzbericht, Laden über `TREIBER.LST`, `INSTALL` | absichtlich hängender Treiber wird übergangen | mittel |
| **5** | SCSI-Schicht, USB zerlegt: Speicher, Tastatur, Maus. PS/2-Treiber, virtueller 8042. ATAPI-CD, ein SCSI-Controller | T6 vollständig, jede Klasse mit zwei Vertretern | groß |
| **6** | Schutzstufen, virtueller PIC und Zeitgeber, VME, Messung DPMI mit IOPL 0 | T2 mit `CLI`-Schleife auf dem Pentium | groß |
| **7** | **Gebiete 1 bis 8 festschreiben** (ohne isochron), SDK, Mustertreiber, Doku, Lizenzsatz für fremde Treiber | Bedingungen aus 6.1 erfüllt, echte Hardware | klein |
| **8** | DOS-Lücken: `.SYS`, UMB, EMS, 2Fh/12xxh, SHARE, FCB, „Allein“ | T3 ohne ungeklärte Abweichung | groß |
| **9** | Weitere DOS-Maschinen, Text im Fenster, Vollbildwechsel | zwei Programme gleichzeitig, eins stürzt, das andere läuft | groß |
| **10** | Drucker, Seriell, zweite Netzkarte, lange Dateinamen, weitere SCSI-Karten | je Gebiet wie 6.1 | je einzeln |

**Warum diese Reihenfolge**
- Datenverlust und Abstürze zuerst (0), dann echte Hardware (1). Auf Vermutungen baut nichts weiter auf.
- Fäden vor der Schnittstelle: Umgekehrt müssten alle Treiber zweimal angepasst werden.
- Festschreiben erst nach den Schutzstufen: Erst dann ist bewiesen, dass Maschinennummer, Ports und virtuelle Interrupts richtig in Gebiet 14 stehen. Gebiet 14 selbst bleibt bis nach Etappe 9 vorläufig.
- Der ISA-USB-Treiber für den 8088 hängt an nichts davon und kann jederzeit dazwischen gebaut werden.

**Stand Etappe 0 (25.12.2026):** Fehler F1 bis F23 bearbeitet und mit Tests belegt (Abschnitt 2), Protokollring vorhanden, Speicher nach Fehlstart eines Treibers
unverändert (`boese`, Fall `leck`). Dazu sammelt der Kern FAT- und Verzeichnisänderungen über viele Dateien, damit das Leeren der Platte wenig kostet (E10). **Offen:** einchecken,
Messprogramm, echte Hardware und die Reste aus der Tabelle in Abschnitt 2.
Eine Durchsicht des Zusammenspiels fand acht weitere Fehler, sieben davon durch Etappe 0 neu oder schlimmer geworden: Kette doppelt freigegeben nach einem Schreibfehler auf
einem anderen Laufwerk, kein Leeren mehr nach einem Sprung aus INT 24h, Halt bei zu tiefer Schachtelung, BIOS-Laufwerke tot nach einem Programmende in INT 13h, Fehler beim Leeren nur an
einem von zwei Laufwerken gemeldet, überschriebener Stapel eines DPMI-Rückrufs, InDOS 0 während der Kern schreibt, falsche Aufgabe nach einem Wechsel in INT 8. Dazu AX=7305h auf
unformatierter Partition und ein Interrupt, der neben dem Takt für immer liegen blieb, etwa die Tastatur (beide alt). Alle behoben, Test `zusammen`. **Nicht durch Tests belegt:** die Sperre des Zeitgeberwegs nach einem Kernfehler und das Zu-Ende-Schreiben ohne fremde Haken.

**Abbruchregel:** Verfehlt eine Etappe ihr Ziel oder kostet sie auf dem 386 mehr als erlaubt, wird der Entwurf geändert, nicht der Test.

## 16. Risiken

| Risiko | Gegenmaßnahme |
|---|---|
| Umbau auf Fäden bringt schwer findbare Fehler | nur eine Maschine zuerst, Prüfmodus, Dauerlauf, alter Kern bleibt zum Vergleich |
| Kern wird für 4 MB zu groß | Module nur bei Bedarf, Speicherziel je Etappe gemessen |
| Schnittstelle wird zu groß oder zu früh fest | Gebiete, vorläufig/fest, zwei Vertreter |
| Keine Hardware zum Prüfen | BIOS-Weg bleibt, Doku nennt „geprüft auf“ und „nur Emulator“ |
| Verträglichkeit sinkt durch Schutz | Schutzstufe je Programm, Messung nach jeder Etappe |
| Doppelte Pflege von DOS- und Kernfassung | `RD2.EXE` und Module bleiben gemeinsam, nur Treiber sind getrennt |

## 17. Offene Entscheidungen

| Nr. | Frage | Empfehlung |
|---|---|---|
| E1 | Fassung 1.x der Schnittstelle weiterführen? | nein, noch ist nichts veröffentlicht |
| E2 | Grenze für `RDKERN.SYS` anheben? | ja, zunächst auf 96 KB, wenn die Startdiskette es zulässt |
| E3 | Etappe 0 vor allem anderen? | ja |
| E4 | Schutz oder Tempo als Vorgabe auf 386 und 486? | Vollbild schnell, Fenster geschützt |
| E5 | VCPI im normalen Betrieb? | nein, stattdessen „Allein“ |
| E6 | Gibt es außer dem Pentium einen 386 oder 486 zum Testen? | wäre für Etappe 1 und 2 wichtig |
| E7 | Welche DOS-Programme müssen unbedingt laufen? | eigene Liste als Grundstock für 7.7 |
| E8 | Lange Dateinamen vorziehen? `PLAN_V86.md` sieht sie vor den DOS-Fenstern vor | nein, nach Etappe 9 |
| E9 | Dürfen fremde `.K32` unter anderer Lizenz stehen? `LIZENZ.md` regelt bisher nur Programme | vor Etappe 7 entscheiden, danach schwer zu ändern |
| E10 | Sicherheit gegen Stromausfall auch, wenn Schreiben dadurch langsamer wird? | ja; Kosten in Etappe 0 messen |

**Noch zu klären, vor dem jeweiligen Bau:** HID-, ISA-PnP- und PCI-BIOS-Unterlagen im Volltext; Verhalten der DOS-Fassungen beim Kennzeichen „unsauber“; Fehler einzelner Prozessoren bei VME; welche alten Platten den Befehl zum Leeren des Caches kennen.

## 18. Nicht geprüft

Verhalten echter BIOS, VME-Fehler einzelner Prozessoren, Regeln der USB-Controller im Einzelnen, Datenblätter von Zeitgeber und Echtzeituhr im Volltext, alle Speicher- und Zeitwerte mit [S].

## 19. Quellen (Auswahl)

Ein Teil der Seiten wurde über ein zusammenfassendes Abrufwerkzeug oder nur als Suchauszug gelesen. Übernommen wurden nur Fakten und Prinzipien, kein Quelltext.

- Windows 95 und DOS: https://devblogs.microsoft.com/oldnewthing/20071224-00/?p=24063 ; kritischer Abschnitt: https://devblogs.microsoft.com/oldnewthing/20090102-00/?p=19623 ; `CLI`: https://devblogs.microsoft.com/oldnewthing/20151204-00/?p=92281
- Sichere Übernahme von DOS-Treibern: https://learn.microsoft.com/en-us/previous-versions/cc751098(v=technet.10) ; Startvermerk: https://learn.microsoft.com/en-us/previous-versions/technet-magazine/cc137733(v=msdn.10)
- Windows-DDK, Ende einer VM: https://fragglet.github.io/dos-help-files/vdag31qh.hlp/Crash_Cur_VM.html ; Taktrate: https://fragglet.github.io/dos-help-files/vdag31qh.hlp/VTD_Begin_Min_Int_Period.html
- USB unter Windows 95 und 98: https://jeffpar.github.io/kbarchive/kb/247/Q247969 ; https://ftp.zx.net.nz/pub/archive/ftp.microsoft.com/MISC/KB/en-us/250/635.HTM
- OS/2, DOS-Maschinen: https://www.os2.kr/komh/os2books/gg243731/144_L2_DeviceDriverArchitec.html ; Interrupts: https://www.os2.kr/komh/os2books/gg243731/150_L3_HardwareInterruptSim.html
- NT-Treiber: https://learn.microsoft.com/en-us/windows-hardware/drivers/storage/storage-port-drivers ; Prüfmodus: https://learn.microsoft.com/en-us/windows-hardware/drivers/devtest/driver-verifier-options ; Strukturen mit Fassung: https://learn.microsoft.com/en-us/windows-hardware/drivers/network/overview-of-ndis-support-for-header-versions
- Linux: https://docs.kernel.org/driver-api/usb/URB.html ; https://docs.kernel.org/scsi/scsi_eh.html ; https://docs.kernel.org/driver-api/driver-model/devres.html ; https://docs.kernel.org/block/writeback_cache_control.html ; https://docs.kernel.org/process/stable-api-nonsense.html
- BSD: https://man.netbsd.org/bus_dma.9 ; https://man.netbsd.org/scsi.4 ; https://docs.freebsd.org/en/books/arch-handbook/scsi/ ; https://people.freebsd.org/~jhb/papers/bsdcan/2007/article/node5.html
- MINIX und Nooks: https://download.vusec.net/papers/login-2010.pdf ; https://www.read.seas.harvard.edu/~kohler/class/aosref/swift05improving.pdf
- Schreibreihenfolge: https://www.read.seas.harvard.edu/~kohler/class/aosref/ganger00soft.pdf
- Kosten von Portfallen: https://dosemu.sourceforge.net/docs/README-tech/1.2/port-io.html ; 386: https://css.csail.mit.edu/6.5660/2013/readings/i386/INT.htm ; VME: https://jacobfilipp.com/DrDobbs/articles/DDJ/1998/9803/9803p/9803p.htm
- IDE-Busmaster: https://pdos.csail.mit.edu/6.828/2005/readings/hardware/IDE-BusMaster.pdf
- Ports im Schutzmodus: https://www.felixcloutier.com/x86/in ; `POPF`: https://www.felixcloutier.com/x86/popf:popfd:popfq ; überzählige Bytes prüfen: https://docs.kernel.org/process/adding-syscalls.html
- UDI: https://en.wikipedia.org/wiki/Uniform_Driver_Interface
