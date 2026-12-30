# Plan: Hardwareverwaltung und Treiberdiskette

Stand 21.12.2026, nur Plan, noch nichts umgesetzt. Ersetzt den Weg über `KARTE.EXE` aus T5 von `docs/TREIBER2.md`
(verworfen, nicht committet).

## Entscheidungen (Karsten, 21.12.2026)

- Es gibt eine **Hardwareverwaltung** als Gegenstück zur Softwareverwaltung (`RD2AVERW`, `docs/SOFTWAREVERWALTUNG.md`).
- Treiber werden nur installiert, wenn Setup oder Hardwareverwaltung die Hardware erkennen oder sie von Hand gewählt wird.
- Treiber liegen auf einer **eigenen Diskette**, nicht auf den Disketten 1 bis 3.
- **Grundtreiber** bleiben dabei: CGA, HGC, VGA s/w (1 Bit) und Lautsprecher, dazu **VGA 16 Farben und EGA**.
  (Antwort „ja“ auf die Frage „VGA 16 Farben und EGA als Grundtreiber, oder nur die 1-Bit-Treiber?“; so verstanden,
  dass VGA16 und EGA Grundtreiber sind.)

Weitere Entscheidungen (Karsten, 21.12.2026, Antworten auf die offenen Punkte):
1. VGA 16 Farben und EGA bleiben als Grundtreiber auf der **Programmdiskette**.
2. Von Disketten ohne Installation: RD2 bittet um die **Treiberdiskette, wenn ein Treiber gebraucht wird**.
3. *(Seit 22.12.2026 überholt: SDK ganz hinten, Netz und Treiber bei 720 KB und 1,44 MB zusammen auf B, siehe SPEC.md Abschnitt 12.)* Das SDK bleibt auf **Diskette 4**, die Treiber bekommen ihre eigene Diskette.
4. Im 720-KB- und 1,44-MB-Satz ebenso: SDK auf einer eigenen Diskette 4, Treiber auf einer eigenen Diskette
   (so verstanden; die Nummerierung der Treiberdiskette in diesen Sätzen ist noch festzulegen).

## Was sich nicht sicher erkennen lässt

| Hardware | Grund | Folge |
|---|---|---|
| Covox und andere Klangwandler am Druckerport | nur Ausgabe, keine Antwort | nur von Hand |
| Druckermodell (Epson, ESC/P2, PCL) | am Port ist nur „da / nicht da“ zu sehen | nur von Hand |
| ISA-Karten an ungewohnten Ports (Sound-Blaster-Nachbauten mit Steckbrücken) | ohne Kennregister nur Durchprobieren, das andere Karten stören kann | Probe nur nach Rückfrage |
| SVGA-Chips vor VESA (ET4000, frühe Cirrus, Trident, Paradise) | chipeigene Registertricks, auf fremden Karten gefährlich | Probe nur nach Rückfrage |
| Netzwerkkarte ohne geladenen Paketreiber | NE2000 (ISA) an beliebigem Port nur riskant zu finden | Paketreiber nötig, sonst von Hand; PCI-Karten findet RD2 an ihrer Kennung |
| Monitor | alte Monitore melden nichts (kein DDC) | Modus „Behalten?“ mit Zeitgrenze bleibt Pflicht |
| Bus- und serielle Mäuse an ungewohnten IRQs, Gameport | nicht verlässlich | von Hand |

Gut erkennbar: alles auf PCI (S3, ViRGE, Voodoo, ATI, Matrox, nVidia), VGA/EGA/CGA/Hercules über das BIOS, VESA,
Sound Blaster über BLASTER= oder an den üblichen Ports, AdLib, Bochs-VBE, SideWinder.

## Erkennung steckt im Treiber

Jeder Treiber prüft schon heute in `init`, ob seine Hardware da ist. Die Hardwareverwaltung fragt deshalb jeden Treiber auf
der Treiberdiskette selbst; ein neuer Treiber bringt seine Erkennung mit, die Verwaltung muss nicht geändert werden
(Regel „Routinen gehören in RD2“).

Der Kopf `DRVHEAD` bleibt unverändert, damit alle vorhandenen Treiber weiterlaufen. Neu ist eine **freiwillige zweite
Ausfuhr** `ModProc(m, 2)`, die eine Beschreibung liefert:

```c
typedef struct {
    char  sig[4];          /* "RDHW" */
    WORD  version;         /* 0x0100 */
    BYTE  bereich;         /* HB_GRAFIK, HB_KLANG, HB_DRUCKER, HB_MAUS, HB_NETZ, HB_JOY, HB_3D */
    BYTE  erkennung;       /* HE_SICHER, HE_RISKANT (nur nach Rückfrage), HE_HAND (kann nicht erkennen) */
    char  name[32];        /* Anzeige, z. B. "S3 Trio64 und Vision" */
    char  schluessel[16];  /* RD2.INI [System]: welcher Eintrag, z. B. "Karte", "Sound", "Drucker" */
    char  wert[16];        /* welcher Wert, z. B. "S3.DRV", "SB" */
    WORD  (RDAPI *pruefe)(char FAR *text, WORD n);   /* 0 = da; text: was gefunden wurde, z. B. "Trio64V+, 2 MB" */
} HWBESCHR;
```

- Treiber ohne diese Ausfuhr gelten als `HE_HAND`, sie erscheinen nur zur Auswahl von Hand.
- `pruefe` darf nichts am laufenden Betrieb ändern (kein Moduswechsel, kein Rücksetzen). Das gilt auch, wenn derselbe
  Treiber gerade benutzt wird.
- Bei `HE_RISKANT` fragt die Verwaltung vorher („Diese Prüfung kann den Rechner anhalten. Trotzdem prüfen?“).
- Zu klären: ob `pruefe` reicht oder ob bei Klang auch Port/IRQ/DMA zurückkommen müssen (heute in `SB=`).

## H1: Festlegungen (21.12.2026)

`HWBESCHR` steht in `sdk/RD2DRV.H`. Gegenüber dem ersten Entwurf oben neu: `abschnitt` (Drucker steht in `[Drucker]`,
nicht in `[System]`) und `flags` (`HF_GRUND`, `HF_386`). `pruefe` ist getrennt von `init`, weil `init` heute Nebenwirkungen
hat (SB/AdLib setzen den FM-Chip zurück, Covox schreibt an den Druckerport).

### Treiberliste

| Datei | Bereich | Erkennung | RD2.INI | Diskette |
|---|---|---|---|---|
| CGA.DRV | Grafik | sicher (BIOS) | `[System] Grafik=CGA` | System, Grundtreiber |
| HGC.DRV | Grafik | sicher (Port 3BAh) | `Grafik=HGC` | System, Grundtreiber |
| VGAM.DRV | Grafik | sicher (BIOS 1A00h) | `Grafik=VGA` | System, Grundtreiber |
| SPEAKER.DRV | Klang | immer da | `[System] Sound=SPEAKER` | System, Grundtreiber |
| VGA16.DRV | Grafik | sicher | `Grafik=VGA16` | Programm, Grundtreiber |
| EGA.DRV | Grafik | sicher (BIOS 12h) | `Grafik=EGA` | Programm, Grundtreiber |
| EGAM, EGA4, EGA200, EGA320 | Grafik | sicher (wie EGA) | `Grafik=EGAM` usw. | Treiber |
| VGA4, MCGA | Grafik | sicher (wie VGA) | `Grafik=VGA4`, `MCGA` | Treiber |
| CGA4 | Grafik | sicher | `Grafik=CGA4` | Treiber |
| VESA, VESA800, VESA1024, SVGA16 | Grafik | sicher (INT 10h 4F00h, Modus vorhanden) | `Grafik=VESA` usw. | Treiber |
| RDFB.MOD | Teil der Kartentreiber | – | (wird mit jedem Kartentreiber kopiert) | Treiber, ab 386 |
| BOCHS.DRV | Grafik | sicher (Port 1CEh) | `Grafik=KARTE`, `Karte=BOCHS.DRV` | Treiber, ab 386 |
| S3.DRV (T6) | Grafik | sicher (PCI 5333h) | `Grafik=KARTE`, `Karte=S3.DRV` | Treiber, ab 386 |
| ADLIB.DRV | Klang | sicher (Zeitgeber des OPL, Port 388h) | `Sound=ADLIB` | Treiber |
| SB.DRV | Klang | sicher mit BLASTER= oder an 220h/240h; andere Ports riskant | `Sound=SB`, `SB=`; AWE32/AWE64: `RDAWE.MOD` richtet beim ersten Klang den EMU8000 ein, sonst bleibt FM stumm (Karte ohne Plug and Play: `E620` in `SB=`) | Treiber |
| COVOX.DRV | Klang | von Hand | `Sound=COVOX`, `Covox=1..3` | Treiber |
| EPSON9, ESCP24, PCL | Drucker | von Hand | `[Drucker] Treiber=EPSON9` usw. | Treiber |

SVGA16 prüft beim Einschalten außerdem, ob der Bildspeicher etwas annimmt. In QEMU meldet das BIOS Modus 102h, geschrieben wird aber nichts; RD2 nimmt dann den nächsten Treiber (Test `test/svga16.sh`).

- Bei einer Grafikart (`Grafik=`) hält die Hardwareverwaltung sich an die Rangfolge der automatischen Wahl in RDGDI;
  „sicher erkannt“ heißt nur, dass die Art auf dieser Karte geht.
- RDFB.MOD ist kein eigenes Gerät. Die Verwaltung kopiert es mit, sobald ein Kartentreiber installiert wird.
- Maus, Joystick, Netz, 3D haben heute keine `.DRV`-Dateien in diesem Sinn (RDMAUS ist ein eigenes Programm, der
  Joystick steckt im Kern, das Netz braucht einen fremden Paketreiber, 3D ist ein Eintrag in RD2.INI). Sie erscheinen in
  der Verwaltung mit der Erkennung aus RD2SETUP bzw. dem Kern, ohne Installieren/Entfernen.

### Disketten

Die Disketten heißen nach ihrem Namen, nicht nach der Nummer; Setup und INSTALL fragen nach dem Namen.

| Satz | Disketten |
|---|---|
| 360 KB | 1 RD2SYSTEM, 2 RD2 PROG, 3 RD2 NETZ, **4 RD2 TREIBER** (360 KB), 5 RD2 32 (1,44 MB, ab 386), **6 RD2 SDK** |
| 720 KB | A (System und Programme), **B (Netz und Treiber)**, C (RD2 32), **D SDK** |
| 1,44 MB | A (System, Programme, RD2 32), **B (Netz und Treiber)**, **C SDK** |
| CD, ZIP, USB | Ordner `TREIBER` und `SDK` |

Die Treiberdiskette ist eine 360-KB-Diskette (rund 90 KB Treiber), sodass auch ein XT sie lesen kann. Die Kartentreiber
liegen ebenfalls darauf, obwohl sie erst ab 386 laufen (`HF_386`). Bis 22.12.2026 blieben die Nummern 5 und 6 so, damit sich die
Texte „Diskette 5 (RD2 32)“ in Setup und INSTALL nicht ändern.

### Neu installieren mit Kartentreiber

RD2SETUP kennt die Kartentreiber nicht und schlägt bei jeder VGA-Karte VGA16 vor. Steht im Zielordner schon `Grafik=KARTE`, fragt
INSTALL seit 28.12.2026, ob der Treiber bleiben soll. Bei Ja bleibt die Einstellung, und `RDFB.MOD` und der Kartentreiber kommen neu von
der Treiberdiskette. Auch die übrigen gebrauchten Treiber einer früheren Installation werden erneuert, nicht mehr übersprungen.
Das Setup im Textmodus fragt das nicht: Es ist der Rettungsweg und bleibt bei den Grundtreibern.

## Hardwareverwaltung (RD2-Programm)

- Liste nach Bereichen: Grafik, Klang, Maus, Netz, Drucker, Joystick, 3D. Je Eintrag: Gerät, Treiber, Zustand
  (erkannt, von Hand gewählt, Treiber fehlt).
- Knöpfe:
  - **Erkennen**: alle Treiber im RD2-Ordner und auf der Treiberdiskette befragen (`HE_SICHER` sofort, `HE_RISKANT` nach Rückfrage).
  - **Treiber installieren...**: von der Treiberdiskette oder aus einem Ordner; kopiert die Datei in den RD2-Ordner (auf der Festplatte nach `RD2\TREIBER`, Module nach `RD2\SYSTEM`) und
    setzt den Eintrag in RD2.INI.
  - **Treiber entfernen**: löscht die Datei, setzt den Eintrag auf den Grundtreiber zurück (Grundtreiber lassen sich
    nicht entfernen).
  - **Von Hand wählen**: Liste aller Treiber eines Bereichs, auch `HE_HAND`.
- Eine Änderung an der Grafik geht wie heute über Neustart und „Behalten?“ (`OPTIONEN.EXE B`).
- Optionen → System → **„Hardware erkennen...“** öffnet die Hardwareverwaltung statt `RD2SETUP`.
- Den **Grafikmodus** eines Kartentreibers wählt man auf der Grafik-Seite der Optionen: Die Liste der Grafikart zeigt bei
  einem Kartentreiber dessen Modi (Bochs 9, S3 etwa 9 bis 12). Dafür liefert RDGDIX die Modi; die Art heißt dort schon
  „Karte“ (gnam in RDGDIX, bleibt aus T5).
- Platz: OPTIONEN.EXE hat 146 Bytes frei, RDGDIX 162 Bytes. RDGDIX wird für die Modusliste vermutlich größer
  (1 KB Systemdiskette).
- Wo das Programm liegt, ist zu klären (Programmdiskette, wenn dort nach dem Umzug der Treiber Platz ist).

## RD2SETUP

Bleibt für den Start ohne RD2 im Textmodus und für die Text-Installation. Es erkennt weiter nur, was RD2 zum Starten
braucht (Grafik bis VGA16/EGA/VESA, Maus, Tastatur, XMS) und schlägt die Grundtreiber vor. Klang, Netz, Drucker, 3D und
Kartentreiber erkennt danach die Hardwareverwaltung. Zu klären: ob RD2SETUP die heutige Erkennung von Klang und 3D behält,
bis die Hardwareverwaltung fertig ist.

## Treiberdiskette „RD2 TREIBER“

Heute liegen Treiber auf der Systemdiskette (19 KB: CGA, HGC, VGAM, SPEAKER), der Programmdiskette (101 KB: alle
Farbtreiber, AdLib, SB, Covox, Epson, ESC/P2, PCL) und der Diskette RD2 32 (BOCHS, RDFB).

| Bleibt | Wohin |
|---|---|
| CGA, HGC, VGA s/w, Lautsprecher | Systemdiskette (wie heute) |
| VGA 16 Farben, EGA | Grundtreiber, siehe Platzfrage unten |
| EGA200, EGA320, EGA4, EGAM, VGA4, CGA4, MCGA, SVGA16, VESA, VESA800, VESA1024 | Treiberdiskette |
| AdLib, SB, Covox | Treiberdiskette |
| Epson 9, ESC/P2, PCL | Treiberdiskette |
| RDFB, BOCHS, später S3 und weitere Kartentreiber | Treiberdiskette (nur ab 386 nutzbar) |

Module wie RDMIX, RDMUS, RDPRN sind keine Hardwaretreiber und bleiben, wo sie sind.

**Grundtreiber VGA16 und EGA:** bleiben auf der Programmdiskette (entschieden). Auf der Systemdiskette wäre kein Platz
(16 KB nötig, 7 KB frei).

**Größe:** Die Treiberdiskette passt auf eine 360-KB-Diskette (rund 85 KB 16-Bit-Treiber plus Kartentreiber). Die SDK-Diskette
bekam trotzdem eine eigene Diskette (seit 22.12.2026 die letzte des Satzes).

**Folgen:**
- Programmdiskette rund 85 KB frei.
- 360-KB-Satz: eine Diskette mehr. 720-KB- und 1,44-MB-Satz: seit 22.12.2026 Treiber mit auf der Netzdiskette, SDK als letzte Diskette.
  CD, Festplatten-ZIP und USB: Ordner `TREIBER`.
- INSTALL und Text-Installation kopieren nur noch die Grundtreiber und die erkannten oder gewählten Treiber.
- `tools/budget.txt` bekommt eine neue Diskettenklasse (Vorschlag `H`), `mkset.sh`, `mkverteil.sh`, INSTALL und viele
  Tests müssen angepasst werden; die Tests bauen ihre Disketten heute nach der Spalte „Diskette“.

**Von Disketten ohne Installation (entschieden):** Braucht RD2 einen Treiber, der nicht im RD2-Ordner liegt, bittet es um
die Treiberdiskette („RD2 TREIBER“) und lädt ihn von dort. ModLoad merkt sich schon heute Diskettenname und Seriennummer;
zu klären ist, wie die Bitte aussieht, bevor die Grafik läuft (Textmodus) und danach (Meldung).

## H2: Umsetzung (21.12.2026)

- `tools/budget.txt`: Klasse **H** (RD2 TREIBER, 360 KB) für alle Treiber außer den Grundtreibern. Grundtreiber
  bleiben: CGA, HGC, VGAM, SPEAKER auf der Systemdiskette, VGA16 und EGA auf der Programmdiskette.
- `tools/mkset.sh`: neue Diskette `RD2_4.IMG` (bis 22.12.2026 `RD2_6.IMG`) „RD2 TREIBER“ mit Ordner `\TREIBER`. Auf der SDK-Diskette liegen die
  größeren Beispiele jetzt gepackt in `SDK\BEISPIEL\MEHR.ZIP`, sonst war sie voll.
- `tools/mkverteil.sh`: seit 22.12.2026 1,44 MB A, B mit Treibern, **C SDK**; 720 KB A, B mit Treibern, C, **D SDK**;
  CD, USB und ZIP mit Ordner `TREIBER`.
- Kern (`src/kern/MOD.C`): fehlt ein Treiber im RD2-Ordner, lädt `ModLoad` ihn aus `<Laufwerk>:\TREIBER\`. Auf
  Diskette bittet RD2 um „RD2 TREIBER“ und danach um die vorige Diskette.
- Gefragt wird nur bei Treibern (`*.DRV`, `RDFB.MOD`) und nur, wenn der Treiber fest gewählt ist. Fehlende
  Zusatzmodule (etwa RDSYMB) und das Durchprobieren bei `Grafik=AUTO` oder in der Liste der Optionen fragen nicht:
  RDGDI ruft dafür `ModLoad("?NAME")` auf, das `?` heißt „nicht nach der Treiberdiskette fragen“.
- INSTALL und RD2SETUP (Textweg): kopieren nur die Treiber, die in `RD2.INI` gewählt sind (`Grafik=`, `Karte=`,
  `Sound=`, `[Drucker] Treiber=`), von der Treiberdiskette oder aus `TREIBER`.
- Tests: `install`, `install_text`, `verteil` kennen die Frage nach der Treiberdiskette; neu `test/treiberdisk.sh`
  (Treiber zur Laufzeit von der Treiberdiskette).
- Kosten: RD2.EXE und INSTALL.EXE je +1 KB auf der Systemdiskette (frei dort jetzt 4 KB). Programmdiskette 90 KB frei.
- Zu klären: Eine Diskette, die das Laufwerk nicht lesen kann (im Test: 360-KB-Abbild im 1,44-MB-Laufwerk von QEMU),
  führt nicht zur erneuten Bitte um „RD2 TREIBER“, sondern RD2 gibt den Treiber auf. Auf echter Hardware nicht geprüft.

## H3: Umsetzung (21.12.2026)

- `src/drv/HWB.H`: Vorlage `HWB(...)` am Ende eines Treibers. `ModProc(m, 2)` ist `HwBeschr`, der Aufruf liefert den Zeiger
  auf `HWBESCHR` (wie `DrvTab` bei `ModProc(m, 1)`).
- Mit Beschreibung: alle Treiber der Treiberdiskette und VGA16, EGA (Grundtreiber, `HF_GRUND`).
  - Grafik: `pruefe` ist die Erkennung aus `init`, ohne Moduswechsel; der gespeicherte alte Modus bleibt, falls derselbe
    Treiber gerade läuft. BOCHS meldet „Bochs VBE“, `HF_386`.
    Seit 27.12.2026 sucht BOCHS nur, wenn das PCI-BIOS eine passende Karte nennt (QEMU, VirtualBox, QXL, virtio,
    VMware): 1CEh/1CFh gehören auf alten Rechnern anderen Karten. Auf einem ISA-Rechner (QEMU `isapc`) hilft
    `Karte=BOCHS.DRV` von Hand.
  - AdLib: Zeitgeber des OPL (still). SB: Port aus `BLASTER=` oder 220h/240h (Rücksetzen des DSP ist still), Text ist der
    Wert für `SB=`, etwa `A220 I5 D1 H5`. Läuft SB schon, meldet er nur die laufenden Werte und fasst die Karte nicht an.
  - Covox und die drei Druckertreiber: nur von Hand (`HE_HAND`, ohne `pruefe`).
- Ohne Beschreibung: CGA, HGC, VGAM, SPEAKER (Systemdiskette, dort ist kein Platz; HGC hat 8 Bytes Luft). Die Verwaltung
  kennt sie fest; für Grafik nimmt sie ohnehin die Erkennung aus RDGDI. RDFB.MOD ist kein eigenes Gerät.
- Kosten: rund 160 Bytes je Treiber, SB 1 KB (Grenze 6 KB, nur Treiberdiskette). System- und Programmdiskette unverändert.
- Test `test/hwbeschr.sh` mit `HWTEST.EXE`: QEMU mit std-VGA, SB16 und AdLib, mit und ohne `BLASTER=`, und mit Cirrus
  ohne Klang.
- Zu klären: IRQ und DMA des SB ohne `BLASTER=` sind nicht geprüft (Vorgabe 5 und 1). `pruefe` bei laufendem Treiber
  (SB spielt, Grafiktreiber aktiv) ist nicht im Test. Nichts auf echter Hardware geprüft.

## Liste der Treiber `TREIBER.LST` (H3b, 21.12.2026)

Grund: Alle Treiber von Diskette zu laden, um sie zu fragen, dauert auf dem XT geschätzt 10 bis 20 Sekunden (rund 120 KB,
19 Dateien; nicht gemessen) und wächst mit jedem Treiber. Fast alle davon passen ohnehin nicht (Kartentreiber auf dem XT).

- `HWBESCHR` Fassung 0x0101 hat eine **Bedingung** (`bed`, `bed1`, `bed2`), die Setup und Hardwareverwaltung selbst
  prüfen: `HV_KEINE`, `HV_VGA`, `HV_EGA`, `HV_VBE`, `HV_PCI` (Hersteller, Gerät). Dazu zählt `HF_386`.
- `tools/mktlst.py` liest beim Bau die Beschreibungen aus allen `*.DRV` und schreibt `out/TREIBER.LST`
  (Kopf `RDTL`, je Treiber Dateiname und die 88 Bytes der Beschreibung ohne den Zeiger auf `pruefe`; heute 20 Treiber,
  2030 Bytes). Die Liste liegt in `TREIBER\` auf der Treiberdiskette und in allen Verteilformen.
- Ablauf beim Erkennen (H4): nur `TREIBER.LST` lesen, Bedingung und CPU prüfen; passt sie nicht, wird der Treiber nicht
  gelesen. Passt sie, wird er geladen und `pruefe` gerufen (außer bei `HE_HAND`). Die Routine dafür kommt als RD2-Funktion,
  nicht doppelt in Setup und Verwaltung.
- Heutige Bedingungen: VGA16, VGA4, MCGA `HV_VGA`; EGA, EGA4, EGA200, EGA320, EGAM `HV_EGA`; VESA, VESA800, VESA1024,
  SVGA16 `HV_VBE`; CGA4, BOCHS, AdLib, SB `HV_KEINE`. `HF_386` haben BOCHS und seit 27.12.2026 auch VESA, VESA800 und VESA1024 (mit 386-Befehlen übersetzt; RDGDI lädt sie auf kleineren Rechnern auch dann nicht, wenn sie in RD2.INI stehen). S3 hat `HV_PCI` mit 5333h. Genaue Chips nennen seit 24.12.2026 die Kennungen (`HWKENN`).
- Test `test/treiberliste.sh` (ohne Emulator).

## H4: Umsetzung (21.12.2026)

- **`RDHW.MOD`** (`src/hw/RDHW.C`, Programmdiskette, verwerfbar) bietet sechs Ausfuhren (Typen in `sdk/RD2DRV.H`; 5 ist die 3D-Auswahl, 6 `HwHolen` kopiert einen Treiber mit Prüfung):
  1. `HwSuche(quelle, f, max, art)`: liest `<quelle>\TREIBER.LST`, prüft CPU und Bedingung selbst und lädt einen
     Treiber nur, wenn beides passt. `HE_HAND` wird nie geladen, `HE_RISKANT` nur mit `HA_RISKANT`.
     Ergebnis je Treiber in `HWFUND`: `HS_DA`, `HS_NICHT` oder `HS_OFFEN`, dazu `HI_DATEI` (liegt im RD2-Ordner) und
     `HI_GEWAEHLT` (steht in `RD2.INI`).
  2. `HwInstall(quelle, f)`: kopiert den Treiber und setzt den Eintrag in `RD2.INI`.
     - Grafik: alte Werte in `GrafikAlt`/`ProfilAlt`, damit die Rückfrage „Behalten?“ nach dem Neustart greift.
     - Kartentreiber: dazu `RDFB.MOD`, `Grafik=KARTE`, `Profil=KOMFORT`.
     - Sound Blaster: dazu `SB=` mit dem Text der Prüfung (etwa `A220 I5 D1`).
  3. `HwEntfernen(f)`: löscht den Treiber. Grundtreiber und der gewählte Treiber werden verweigert (`RD_ERR_BUSY`).
  4. `HwModi(datei, m, max)`: Modi eines Kartentreibers.
- BIOS-Aufrufe in RDHW gehen über `#pragma aux` statt `int86()`, weil Module mit SS ≠ DS laufen (wie in `GFX1.C`).
  Mit `int86()` fand die erste Fassung weder VGA noch EGA noch VESA.
- **`HWVERW.EXE`** (`apps/hwverw`, Programmdiskette), Fenster „Neue Hardware suchen“ (Umbau 24.12.2026): zeigt nur Gefundenes mit
  eigenem Treiber und Gewähltes, den Rest über „Alle Treiber zeigen“. Dort lässt sich ein Treiber auch entfernen.
  - Zeichen in der Liste: `*` gewählt, `+` installiert, `>` gefunden.
  - Die Quelle wird in `RD2.INI [Hardware] Quelle=` gemerkt, Vorgabe `A:\TREIBER`. Auf A: oder B: bittet das Programm
    um die Treiberdiskette.
  - Bei Grafik fragt es vorher, danach startet RD2 neu.
- **Optionen:** Der Knopf „Neue Hardware suchen...“ (Bereich System) startet `HWVERW.EXE`. Den Modus der Karte wählt man
  im Bereich Anzeige.
- **Test** `test/hwverw.sh` über den Testbetrieb von HWVERW (Befehlszeile `T`, `I`, `E`, `M`, `S`, `Q`).

Zu klären:
- Erledigt am 22.12.2026: Die Grundtreiber der Systemdiskette (CGA, HGC, VGA s/w, Lautsprecher) stehen in der Liste. Sie haben aus Platzgründen keine eigene Beschreibung, `RDHW.MOD` kennt sie fest. Ohne `TREIBER.LST` zeigt die Verwaltung wenigstens diese vier.
- Für riskante Prüfungen (`HA_RISKANT`) gibt es noch kein Bedienelement; heute ist kein Treiber riskant.
- Enter im Dialog schließt ihn, statt den gewählten Eintrag zu installieren.

## Optionen-Fenster (24.12.2026)

`OPTIONEN.EXE` (`apps/optionen`, Programmdiskette) enthält alle Einstellungen in einem Fenster: links sieben Bereiche
(Anzeige, Klang, Eingabe, Drucker, Netzwerk, Programme, System), rechts gleich die Einstellungen. Jede steht nur an einer Stelle.
Das frühere Verteilerfenster `ZENTRALE.EXE` (22.12.2026) entfällt.
- Aufruf: Symbol „Optionen“ (Logo A) auf dem Schreibtisch und RD-Menü „Optionen...“. Eine Zahl in der Befehlszeile (1 bis 7) wählt den Bereich.
- Eigene Programme gibt es nur noch, wo mehr als eine Einstellung dahintersteht, als Knopf im passenden Bereich
  (Lautstärke, Joystick, Netzwerk, Softwareverwaltung, Neue Hardware suchen). Was nicht installiert ist, wird ausgeblendet.
- Anzeige: Ist ein Kartentreiber da, stehen seine Modi mit in der Grafikliste (aus `RDHW.MOD`, `HwModi`). CGA und EGA fehlen in der Liste,
  sobald die Karte 480 Zeilen kann. Nach dem Neustart fragt RD2 „Behalten?“, sonst gelten wieder `GrafikAlt`, `ProfilAlt` und `ModusAlt`.
- Klang und Drucker: Fehlt der Treiber zur Auswahl, holen ihn die Optionen aus `RD2\TREIBER`, aus `[Hardware] Quelle=` oder von der
  Treiberdiskette. Wer dort abbricht, ändert nichts.
- INSTALL löscht ein altes `ZENTRALE.EXE` und richtet das Symbol auf `OPTIONEN.EXE`. RD2SETUP legt das Symbol nur mit einer neuen
  `PROGRAMM.LST` an.
- „Installation auf Festplatte...“ steht im RD-Menü nur noch, wenn RD2 von Diskette läuft.
- Logos und Symbole: `tools/logo/` (Logo A und B, Symbole der Bereiche), Tests `test/optionen_fenster.sh`, `test/optionen.sh`,
  `test/optionen_kbd.sh`, `test/drucker_opt.sh`.

## Treiberschnittstelle (24.12.2026)

Ziel: Weitere Geräte anbinden, ohne RD2 zu ändern, und mit demselben Quelltext später auch ohne DOS (`docs/PLAN_V86.md`).
Alte Treiber laufen unverändert weiter, alles Neue ist eine freiwillige Ausfuhr. Typen und Regeln stehen in `sdk/RD2DRV.H`,
die Makros in `src/drv/HWB.H`, das Muster ist `src/drv/NE2000.C`.

| Ausfuhr eines Treibers | Inhalt |
|---|---|
| `ModProc(m, 1)` DrvTab | Tabelle des Bereichs (`GFXDRV`, `SNDDRV`, `NETDRV` ...), wie bisher |
| `ModProc(m, 2)` HwBeschr | `HWBESCHR`: Name, Eintrag in `RD2.INI`, Prüfung (H3) |
| `ModProc(m, 3)` HwKenn | `HWKENN`: beliebig viele Kennungen (PCI oder ISA Plug and Play), jede mit Teststand |
| `ModProc(m, 4)` DrvDienst | nimmt die Dienste von RD2 entgegen (`RDDIENST`) |

### Dienste statt DOS und BIOS (`RDTREIB.MOD`)

- Ein Treiber mit `DrvDienst` ruft weder DOS noch BIOS und fasst Interruptvektoren, PIC, DMA-Baustein und
  PCI-Konfiguration nicht selbst an, nur die Ports seines Geräts. RD2 gibt ihm Funktionen für: DMA-tauglichen Speicher,
  Interrupts (auch geteilte), ISA-DMA, Wartezeiten und PCI.
- Der Lader (`TRLADEN`) lädt den Treiber, prüft die Tabelle und übergibt die Dienste vor `init()`. `TRFREI` gibt ihn frei und
  löst Interrupts, die er vergessen hat.
- Quittiert 1000-mal niemand einen Interrupt, wird die Leitung gesperrt. Eine neue Anmeldung öffnet sie wieder; hat sich ein anderes Programm
  später davorgehängt, bleibt sie offen.
- Meldet sich ein Treiber ab, während sich ein anderes Programm dahinter eingehängt hat, bleibt dessen Vektor stehen (27.12.2026). Die
  Leitung gilt weiter als belegt und wird frei, sobald das Programm geht. Nur am Ende von RD2 wird der alte Vektor in jedem Fall eingesetzt.
- Ab Fassung 0x0101 (29.12.2026) meldet ein Treiber mit `nimm` die Ports seiner Karte an, bevor er sie anfasst, und gibt sie in `done()` mit `gib` zurück.
  Der 32-Bit-Kern führt darüber Buch (docs/KERN32.md, Besitzliste): Hat dort schon ein Kerntreiber die Karte, etwa `NE2000.K32`, startet `NE2000.DRV`
  nicht. Leitungen und DMA-Kanäle meldet `RDTREIB.MOD` selbst an. Unter DOS gelingt `nimm` immer.
- `RDTREIB.MOD` wird erst mit dem ersten solchen Treiber geladen und bleibt dann bis zum Ende von RD2.
- Unter RD2V ohne DOS muss später nur `RDTREIB.MOD` ersetzt werden, nicht die Treiber.

### Maustreiber `RDMAUS.COM` (27.12.2026)

- **Interrupt:** erst quittieren, dann den Zeiger zeichnen. In 0Dh bis 12h zeichnet das BIOS, das dauert auf einem 8088 lange; Uhr und
  Tastatur laufen dabei weiter. Kommt inzwischen neue Bewegung, zeichnet der laufende Durchgang den Zeiger noch einmal. Ausnahme: Bei PS/2-Mäusen über das BIOS (mit `/N`, ohne zweiten Interruptcontroller oder wenn die Maus nicht direkt antwortet)
  quittiert das BIOS selbst, SeaBIOS in QEMU erst nach dem Zeichnen: Uhr und Tastatur laufen weiter, nachrangige Interrupts (COM, Diskette) warten so lange.
- **Umstecken (PS/2):** eine neu gesteckte Maus meldet `AAh 00h`. RDMAUS erkennt das nach einer Pause im Datenstrom und stellt Rad und
  Datenmeldung wieder ein. Meldet sie kein Rad, geht es mit drei Bytes weiter. Das gilt auch für Mäuse ohne Rad. Hängt die Maus am BIOS (siehe oben),
  bleibt sie nach dem Umstecken aus.
- **Suche an COM:** nur Ports, die sich wie ein UART verhalten und die niemand benutzt (Interrupts an, oder DTR mit Träger). Findet
  sich keine Maus, stehen Baudrate, Format, Interrupts und Leitungen danach wie vorher. Mit `/S1` bis `/M4` nimmt RDMAUS den Anschluss ohne Prüfung.
- **Suche nach der Busmaus:** ab dem AT wird an 23Ch bis 23Fh erst gelesen; steht dort nichts, wird nichts geschrieben. Auf XT-Rechnern
  wird weiter gesucht wie bisher (die Mausanschlüsse mancher Rechner lesen sich leer).
- Test: `test/rdmaus.sh` (`bios`, `umstecken`, `suche`), Busmaus `test/busmaus.sh`.

### Erkennen und Zuordnen (`RDGERAT.MOD`)

- **PCI:** alle Busse über das PCI-BIOS, auch hinter Brücken. Gelesen wird nur.
- **ISA Plug and Play:** nur Karten, die das PnP-BIOS schon eingerichtet hat. RD2 vergibt keine Ports und sucht nicht selbst, weil
  das ältere Karten stören kann. Eine nicht eingeschaltete Karte steht so im Bericht. Unter EMM386 oder ohne PnP-BIOS entfällt
  die Abfrage, der Bericht nennt den Grund.
- **Alte ISA-Karten** haben keine Kennung. Sie werden von Hand gewählt.
- **Zuordnung** ohne einen Treiber zu laden, über den Anhang von `TREIBER.LST` (`RDTX`, Kennungen, Version, nötige RD2-Fassung,
  Länge, Prüfsumme). Es gewinnt der genauere Treffer: genaue Karte (5), Chip (4), PnP kompatibel (3), Hersteller und Klasse (2),
  Klasse (1). Bei Gleichstand zählen Teststand, dann Version, dann der Dateiname.
- Ein Treiber, der ein neueres RD2 braucht, wird genannt, aber nicht als passend gezählt.
- **Teststand** je Kennung: ungeprüft, im Emulator geprüft, auf Hardware geprüft.
- Hinter `RDTX` steht seit dem 30.12.2026 der Abschnitt `RDTK` mit den Kerntreibern `*.K32`. Ihn liest nur der 32-Bit-Kern (`docs/KERN32.md`, „Treiber von selbst laden“).

### Prüfsumme und Bericht

- `RDHW.MOD` kopiert einen Treiber erst als `NAME.$$$`, vergleicht Länge und Prüfsumme (CRC-16) mit der Liste und ersetzt erst dann
  die alte Datei. Das schützt gegen beschädigte Disketten, nicht gegen gefälschte Treiber. Was nicht in der Liste steht, wird
  ungeprüft installiert.
- `HWVERW.EXE` zeigt Geräte ohne Treiber mit Kennung („! Netz: 10EC:8139“). Der Knopf „Bericht“ schreibt `GERAETE.TXT` in den
  RD2-Ordner: nur Kennungen, Ports, IRQ und Treiber, keine Pfade, Seriennummern oder Netzadressen.

### Netztreiber

- `RDTCP.MOD` nimmt weiter zuerst einen geladenen Paketreiber. Gibt es keinen und steht `[Netz] Adapter=NE2000.DRV` in `RD2.INI`,
  nimmt es diesen Treiber. `[Netz] EA=` ist der Port einer ISA-Karte (Vorgabe 300h). Bei einer eingerichteten PnP-Karte trägt ihn
  `RDHW.MOD` beim Installieren ein, eine PCI-Karte sucht der Treiber selbst.
- Der Treiber wird abgefragt und braucht keinen Interrupt. Vor einem DOS-Programm hält RD2 die Karte an und startet sie danach neu.
- Zurück zum Paketreiber: den Treiber in der Hardwareverwaltung entfernen oder in den Netzwerkeinstellungen eine andere Karte wählen.
- `NE2000.DRV`: NE2000 mit 16 KB (ISA) und PCI-Nachbauten wie RTL8029. NE1000 (8 Bit, 8 KB) geht nicht.
- `EL90X.DRV` (28.12.2026): 3Com 3C905B-TX (PCI 10B7:9055), dazu 905C-TX (9200), 980-TX (9800) und SOHO100-TX (7646), die Linux, FreeBSD und
  iPXE genauso bedienen. Alle vier gelten als **ungeprüft**, bis die 905B auf einem echten Rechner gelaufen ist. Nicht dabei: Karten mit T4 oder
  Glasfaser, die Kombikarte 905B-COMBO, Notebook-Karten und die alte 905 ohne B.
  - Die Karte liest und schreibt die Rahmen selbst im Speicher (Busmaster): 12 Empfangspuffer, zusammen etwa 20 KB unter 640 KB, bei Platzmangel 6 oder 3.
    Interrupts braucht sie nicht, RDTCP fragt sie ab.
  - Tempo und Duplex handelt der Baustein auf der Karte aus. Der Start wartet höchstens eine halbe Sekunde auf das Kabel. Ein späteres Umstecken
    merkt der Treiber binnen einer halben Sekunde und stellt Voll- oder Halbduplex passend ein.
  - Antwortet die Karte nicht mehr oder meldet sie einen Fehler auf dem PCI-Bus, richtet der Treiber sie neu ein. Hilft das achtmal nicht, gibt er
    vorerst auf und versucht es beim Senden gelegentlich wieder.
  - Neustart mit Strg+Alt+Entf: Dabei ruft niemand `done()`, und die Karte schriebe Rahmen in den Speicher des nächsten Systems. Solange ein
    Treiber einer Karte über `pcischr` den Bus gibt, nimmt `RDTREIB.MOD` ihn ihr deshalb bei dieser Tastenfolge vorher weg. Die Reset-Taste setzt
    auch den PCI-Bus zurück.
  - Der Teil zum Chip steht in `src/drv/EL90X.H` und ist derselbe wie in `EL90X.K32` (`docs/KERN32.md`).
- **Auskunft:** Ein Netztreiber kann statt `NETDRV` die längere Tabelle `NETDRVS` liefern (`sdk/RD2DRV.H`). Ihr `stand()` nennt Karte, Port, IRQ,
  Verbindung, Zähler und Register, nach einem gescheiterten Start auch, woran es lag.

### Netzkarte prüfen

`C:\RD2\PROG\NETPRUEF.EXE` spricht ohne RDTCP mit dem Netztreiber und zeigt auf einem Schirm: Karte, Port, IRQ, Adresse, Verbindung, Tempo und
Duplex, eigene IP, ARP und Ping zur Gegenstelle, Zähler und Fehlerregister. Ohne Eingabe nimmt es den Treiber aus `[Netz] Adapter`, sonst
`EL90X.DRV`, und als Ziel das Gateway. Es liegt auf der Diskette „RD2 32“ und in den Festplattenpaketen.

- Läuft das Netz schon, hält das Programm es an wie vor einem DOS-Programm und lässt es danach weiterlaufen.
- Die eigene IP kommt vom laufenden Netz, sonst aus `[Netz] IP`, sonst fragt das Programm per DHCP nach einem Angebot und benutzt es nur für die Prüfung.
- „kein Signal“: Kabel oder Gegenstelle. „Verbindung“ steht, aber `empfangen 0`: Rahmen kommen nicht im Speicher an. ARP antwortet, Ping nicht:
  Die Gegenstelle beantwortet vielleicht keine Pings.
- Der Kopf der Meldung sagt bei einem gescheiterten Start, wie weit der Treiber kam: keine Karte, keine Ports, antwortet nicht, Befehl hängt,
  EEPROM, Adresse, Speicher.
- Register bei `EL90X.DRV`, die leicht täuschen:
  - `ASIC` (hexadezimal) nennt den Baustein: 0008 bis 000F = 40-0483, 0018 bis 001F = 40-0476, sonst 40-0502 (nach dem Handbuch von 3Com). Beim 40-0483
    und 40-0476 setzt jedes Zurücksetzen des Senders auch den PHY zurück. „kein Signal“ für einige Sekunden nach dem Start ist dort möglich.
  - `PHY Status`: Bit 2 (0004h) ist die Verbindung, Bit 5 (0020h) das beendete Aushandeln. In `Medium` ist Bit 11 (0800h) immer gesetzt und sagt nichts.
  - `RxUeberlauf` zählt nur angebrochene Rahmen. Was die Karte bei vollem Puffer ganz verwirft, zählt sie nirgends: 0 beweist keinen verlustfreien Empfang.
  - „Verbindung“ ohne Tempo: Die Gegenstelle handelt nicht aus. Der Treiber nimmt dann Halbduplex.

Tests: `test/treiberliste.sh`, `test/geraete.sh`, `test/treibdienst.sh`, `test/netz.sh` (Paketreiber, ISA, PCI, falscher Port).
`test/el90x.sh` fährt `EL90X.DRV` und `EL90X.K32` gegen ein Registermodell der Karte (`test/net/EL90MOD.H`), weil kein Emulator sie nachbildet. Das Modell
ist nach dem Handbuch von 3Com gebaut, nicht nach dem Treiber. Es prüft auch, was die echte Karte nicht vertrüge, und muss absichtlich eingebaute Fehler
bemerken. Was das Handbuch verschweigt, weiß es nicht: Es ersetzt den Versuch mit der Karte nicht.

Zu klären:
- Auf echter Hardware läuft bisher nur `EL90X.DRV` (28.12.2026: Pentium, ASUS SP97-V, Award-BIOS 4.51PG, 3C905B). `NE2000.DRV` und `EL90X.K32` noch nicht.
- Frühe 905B (Aufdruck 40-0483-001 und -002) melden nach dem Handbuch manchmal viele Prüfsummenfehler. Die Abhilfe von 3Com ist nicht öffentlich beschrieben.
- Ein Bedienelement für riskante Prüfungen (`HA_RISKANT`) fehlt weiter.

## Reihenfolge

| Schritt | Inhalt |
|---|---|
| H1 | `HWBESCHR` in `sdk/RD2DRV.H`, Treiberliste, Nummerierung der Disketten (erledigt 21.12.2026) |
| H2 | Treiberdiskette: Klasse in `budget.txt`, `mkset.sh`, `mkverteil.sh`, INSTALL, Tests (umgesetzt 21.12.2026, siehe unten) |
| H3 | `HWBESCHR` in alle vorhandenen Treiber (umgesetzt 21.12.2026, siehe unten) |
| H3b | Liste der Treiber `TREIBER.LST` mit Bedingungen (umgesetzt 21.12.2026, siehe unten) |
| H4 | Hardwareverwaltung `HWVERW.EXE` mit `RDHW.MOD`, „Hardware erkennen...“ in den Optionen, Modusliste der Karte in der Hardwareverwaltung (umgesetzt 21.12.2026, siehe oben) |
| H5 | danach T6 `S3.DRV` als erster Treiber, der nur über diesen Weg kommt |
