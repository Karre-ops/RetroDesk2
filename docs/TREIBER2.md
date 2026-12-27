# Entwurf: Treiberfassung 2 (Kartentreiber, 16 und 32 Bit Farbe)

Stand 21.12.2026. Umgesetzt: T2 (RDGDI intern DWORD), T3 (`RDFB.MOD`, `BOCHS.DRV`, 8 Bit) und T4 (16 und 32 Bit, siehe unten), geprüft mit `test/karte.sh`. Branch `2D-und-3D-beschleunigen`, Grundlage `23a3f90`.

## Entscheidungen (Karsten, 21.12.2026)
- 16 und 32 Bit Farbe gibt es **nur mit Kartentreiber**. Einen allgemeinen VESA-Treiber für 16 oder 32 Bit gibt es nicht.
- Treiber weiterer Hersteller sollen folgen. Der erste echte Kartentreiber ist S3 (805, 928, 864, 964, alle Trio, dann alle ViRGE).
- Der gemeinsame Software-Weg liegt in **einem eigenen Modul** (`RDFB.MOD`). Kartentreiber bringen nur ihren Chipteil mit.
- Für die Karte, die QEMU nachbildet (Bochs-VBE), gibt es einen eigenen Kartentreiber `BOCHS.DRV`. Mit ihm werden 16 und 32 Bit automatisch getestet.
- 86Box gibt Karsten frei, die ROMs kommen von ihm. Damit werden die S3-Wege geprüft.

## Schichten

```
Programm ─ RD2-API (COLOR = RGB, unverändert)
             │
           RDGDI ── Fassung 1 ── CGA.DRV, HGC.DRV, VGA16.DRV, VESA*.DRV ... (unverändert, bis 256 Farben)
             │
             └──── Fassung 2 ── RDFB.MOD (Software-Weg 8/16/32 Bit, Ablage, Zeiger in Software)
                                   │
                                   └── Kartentreiber: BOCHS.DRV, S3.DRV, später weitere
```

- **Alte Treiber (Fassung 1)** laufen unverändert weiter, mit 1 bis 8 Bit. RDGDI rechnet intern mit DWORD und gibt ihnen wie heute ein WORD.
- **Kartentreiber (Fassung 2)** werden nicht direkt von RDGDI benutzt. RDGDI lädt `RDFB.MOD` und gibt ihm die Tabelle des Kartentreibers. RDFB liefert RDGDI eine Tabelle der Fassung 2 zurück.
- Was der Kartentreiber nicht kann (Eintrag 0 oder Kennzeichen fehlt), macht RDFB in Software. Läuft eine Wartezeit auf den Chip ab, schaltet RDFB den Chip für den Rest der Sitzung ab.
- `RDFB.MOD` und die Kartentreiber gibt es nur im Profil Komfort (ab 386, mit `-3` gebaut). Profil Schnell bleibt wie heute.

## Kartentreiber: Tabelle `KARTE`

```c
#define DRV_KARTE 6                               /* Kartentreiber, Fassung 2 (nur ueber RDFB) */

typedef struct {
    char  chip[24];                               /* "S3 Trio64V+", "Bochs VBE" */
    DWORD speicher;                               /* Bildspeicher in Bytes */
    DWORD fbphys, mmiophys;                       /* physische Adressen (0 = keine), fuer RD2/32 und *.3DT */
    WORD  pcihst, pcigeraet;                      /* PCI-Kennung (0 = kein PCI) */
    char  bios[40];                               /* lesbarer Text aus dem Karten-BIOS */
    WORD  flags;                                  /* KI_* */
} KARTEINFO;

typedef struct {
    WORD  w, h, bpp;                              /* bpp 8, 16 oder 32 */
    WORD  zeile;                                  /* Bytes je Zeile im Bildspeicher (auch fuer die Ablage darunter) */
    BYTE  rpos, rbit, gpos, gbit, bpos, bbit;     /* Lage der Farbanteile (16 Bit: 11/5, 5/6, 0/5; 32 Bit: 16/8, 8/8, 0/8) */
    WORD  nr;                                     /* Modusnummer des Treibers */
} KMODE;

#define KF_FUELL   0x0001                         /* fuell: Rechteck einfarbig */
#define KF_MUSTER  0x0002                         /* muster: Rechteck mit 8x8-Muster, zwei Farben */
#define KF_KOPIE   0x0004                         /* kopie: Bildspeicher -> Bildspeicher, jede Lage, jede Ueberlappung */
#define KF_EXPAND  0x0008                         /* expand: 1 Bit aus dem Speicher in zwei Farben (Text, Symbole) */
#define KF_LINIE   0x0010                         /* linie */
#define KF_ZEIGER  0x0020                         /* Zeiger in Hardware */
#define KF_ROP     0x0040                         /* Chip kann ROP_XOR und ROP_NOT (sonst nur ROP_COPY) */

typedef struct {
    DRVHEAD h;                                    /* typ DRV_KARTE, version 0x0200 */
    void  (RDAPI *info)(KARTEINFO FAR *ki);
    WORD  (RDAPI *modes)(KMODE FAR *m, WORD max);
    WORD  (RDAPI *setmode)(WORD nr);              /* Modus an, Chip einrichten; 0 = ok */
    void  (RDAPI *textmode)(void);
    void  (RDAPI *neu)(void);                     /* Chip neu einrichten (nach DOS-Programmen, Vollbild) */
    /* Speicherzugriff ohne Chip: 64-KB-Fenster bei fenster:0000, Bank n = Bytes n * schritt */
    WORD  fenster;                                /* Segment, meist A000h */
    WORD  schritt;                                /* Bankschritt in KB (64, 4 ...) */
    void  (RDAPI *bank)(WORD n);                  /* Bank umschalten, schnell (eigene Register statt INT 10h) */
    /* Chip (0 = kann es nicht, RDFB zeichnet in Software): */
    WORD  kf;                                     /* KF_* */
    WORD  (RDAPI *warte)(void);                   /* bis der Chip fertig ist; 0 = ok, sonst Zeitgrenze abgelaufen */
    void  (RDAPI *fuell)(short x0, short y0, short x1, short y1, DWORD farbe, WORD rop);
    void  (RDAPI *muster)(short x0, short y0, short x1, short y1, const BYTE FAR *m8, DWORD fg, DWORD bg, WORD rop);
    void  (RDAPI *kopie)(short sx, short sy, short w, short h, short dx, short dy);
    void  (RDAPI *expand)(short x, short y, short w, short h, const BYTE FAR *bits, WORD bpr, DWORD fg, DWORD bg, WORD rop);
    void  (RDAPI *linie)(short x0, short y0, short x1, short y1, DWORD farbe, WORD rop);
    /* Zeiger in Hardware (KF_ZEIGER): Form w x h, Masken UND dann XOR, Bit 7 links; Lage ist die linke obere Ecke */
    WORD  zeigermax;                              /* groesste Kante, 32 oder 64 */
    void  (RDAPI *zform)(WORD w, WORD h, const BYTE FAR *und, const BYTE FAR *xor_);
    void  (RDAPI *zlage)(short x, short y);
    void  (RDAPI *zan)(BOOL an);
    void  (RDAPI *vsync)(void);
    void  (RDAPI *durch)(short sx, short sy, short w, short h, short dx, short dy, DWORD farbe);   /* KF_DURCH 0x0080: ohne die Punkte dieser Farbe (22.12.2026, docs/VOLLBILD.md) */
    DWORD (RDAPI *linear)(void);                  /* linearen Bildspeicher einschalten, physische Adresse oder 0 */
} KARTE;
```

Regeln für Kartentreiber:
- Koordinaten dürfen unterhalb des sichtbaren Bilds liegen (y >= h): dort ist die Ablage. Der Chip muss sie dort genauso füllen und kopieren.
- Chipaufträge dürfen zurückkehren, bevor der Chip fertig ist. Vor jedem Zugriff der CPU auf den Bildspeicher ruft RDFB `warte`.
- Jede Warteschleife hat eine Zeitgrenze (BIOS-Takt, wie im USB-Treiber).
- `zlage` läuft auch im Maus-Interrupt: Indexregister sichern und zurückstellen, nicht warten.
- Der Treiber erkennt seine Karte in `h.init`. Erkennt er sie nicht, liefert er einen Fehler, und RDGDI nimmt den nächsten Kandidaten.
- Seit 27.12.2026: Auch ein Fehler aus `setmode` führt zum nächsten Kandidaten. `KARTE` und die drei VESA-Treiber mit 256 Farben lädt RDGDI nur ab 386.
- Erkennung ohne Schaden für fremde Karten: erst fragen, was nichts verändert (PCI-BIOS, VESA-BIOS), dann Register beschreiben, dabei Interrupts sperren, danach alles zurückstellen.

## RDFB: Tabelle für RDGDI (`GFXDRV2`)

Wie `GFXDRVV` heute, mit diesen Unterschieden:
- `h.version` = `0x0200`.
- Alle Farben sind DWORD im Format des Schirms (Punktwert, kein Index). RDGDI rechnet RGB einmal je Stift, Pinsel und Text um, mit den Angaben aus `KMODE`. Bei 8 Bit bleibt es die Farbnummer.
- Muster bekommen Vorder- und Hintergrundfarbe getrennt.
- `getpixel` liefert DWORD.
- `put` kennt als Quelle zusätzlich 16 und 32 Bit, dazu 4-Bit-Symbole mit einer Tabelle 16 → Punktwert.
- Umkehren (`ROP_NOT`, Zeiger in Software, Markierung): bei 8 Bit wie heute XOR `0Fh`, bei 16 und 32 Bit XOR mit Weiß.
- Ablage: RDFB verwaltet den Bildspeicher unter dem sichtbaren Bild selbst (Zeilen, erstes Passendes). `vrneu` und `vrfrei` wie heute, nur für alle Farbtiefen.
- Neu: `info` reicht `KARTEINFO` an RDGDI weiter (Systeminfo, `GetCaps`, RD2/32).

## Umsetzung T4 (21.12.2026): Farbnummern statt DWORD-Schnittstelle
Abweichend von `GFXDRV2` unten: RDGDI hatte nur noch 26 Bytes Platz in der Datei. Deshalb bleibt die Schnittstelle zwischen RDGDI und RDFB **Fassung 1** (Farben als WORD).
- RDFB vergibt Farbnummern 0..255. Hinter jeder Nummer steht der echte Punktwert in 16 oder 32 Bit. 0..15 sind fest die 16 Standardfarben (RDGDI nimmt 0 = schwarz, 15 = weiß direkt).
- Nummern ab 16 werden nach Bedarf vergeben. Nie neu vergeben werden die Nummern, die RDGDI gerade benutzt (Stift, Text, Hintergrund, Pinsel, Musterfarben). Deren Lage meldet RDGDI einmal beim Laden mit `palette(0xFFFF, 6, p)`.
- Bitmaps im Gerätebild sind echte 16 oder 32 Bit. Symbole legt RDKX bei 16/32 Bit als 8 Bit an (VESA-Farben), RDFB rechnet beim Zeichnen um. Dafür kann RDFB `symput` (Symbole mit Maske) und das rohe Retten von Menühintergründen (`GFXDRVR`).
- Folge: Zeichenfarben sind höchstens 240 verschiedene zugleich (außer den 16 festen); Bilder haben alle Farben. `GetCaps(CAPS_FARBEN)` liefert bei 16/32 Bit 32767, `PaletteSet` geht nicht.
- `BmpCreate` lässt jetzt auch 16 und 32 Bit als Gerätebild zu (vorher wurde daraus 1 Bit). RD2/32 `BufShow` legt bei 16/32 Bit seine Streifen mit 8 Bit an, RDFB rechnet beim Zeigen über die VESA-Farben um.
- Ablage im Bildspeicher seit 22.12.2026 (`vrneu`/`vrfrei` in RDFB): 12 Blöcke, Streifen ganzer Zeilen unter dem Bild, das letzte KB bleibt für den Zeiger in Hardware.
- Zeiger im Chip (22.12.2026): `cursorhide(2)` heißt „nur wegen Zeichnen“, dann bleibt er stehen; `cursorhide(1)` blendet ihn wirklich aus. Alte Treiber behandeln beides gleich.
- Kopieren waagrecht nach rechts in derselben Zeile geht jetzt an Treiber mit `GD_KOPIE1` (RDFB, VESA, MCGA). Deren `copy` muss jede Überlappung können.
- Kleine Symbole (RDSYMB, RDLISTE) sind bei 16/32 Bit 8 Bit tief und werden beim Zeigen umgerechnet, das Bild beim Ziehen (RDZIEH) hat 16 oder 32 Bit. Bis 22.12.2026 waren die kleinen Symbole dort falsch (schwarz).
- `symput` liest den Bildspeicher nicht mehr, sondern schreibt nur die deckenden Stücke.
- Chipweg seit 22.12.2026: RDFB gibt Füllen, Muster, 1-Bit-Ausgabe, Text, Kopieren und Zeiger an den Kartentreiber (`KF_*`). `RD2.INI [System] Beschleunigung=`: 0 = aus, 1 = geprüfte Chips (Vorgabe), 2 = auch Karten mit `KI_UNGEPRUEFT`.
- RDGDI wächst dabei um 32 Bytes. Die DWORD-Schnittstelle (`GFXDRV2`) kommt erst, wenn ein Chip mehr braucht.

## Was sich in RDGDI ändert
1. Intern DWORD-Farben (Stift, Pinsel, Text, `patf`). Für Treiber der Fassung 1 auf WORD gekürzt, ohne sichtbare Änderung.
2. Laden: Kartentreiber kommen vor den heutigen Kandidaten, wenn das Profil Komfort ist. Welcher Kartentreiber, schreibt das Setup nach der Erkennung in `RD2.INI`:
   ```
   [System]
   Grafik=KARTE          ; oder wie heute VGA16, VESA ...
   Karte=S3.DRV
   Modus=800x600x16      ; Breite x Höhe x Farbtiefe, fehlt er: 640x480x8
   ```
   Die feste Liste `kand[]` in `RDGDI.C:752` bleibt für die alten Treiber. Für neue Karten muss RDGDI nicht geändert werden.
3. Bitmaps im Gerätebild auch mit 16 und 32 Bit. Ein Block bleibt bei höchstens 65.000 Bytes (`RDGDI.C:587`). Menühintergründe (`BMP_ROH`) kommen bei 16 und 32 Bit immer in die Ablage, Speicher unter 640 KB reicht dafür nicht.
4. `PaletteSet` liefert bei 16 und 32 Bit `RD_ERR_NOTSUP`. `ColorNearest` liefert die Farbe selbst.
5. `GetCaps(CAPS_BPP)` liefert 16 oder 32. Neu: `CAPS_KARTE` (0 = kein Kartentreiber, sonst Kennzeichen `KF_*`).
6. RD2/32: `BufShow` rechnet 8-Bit-Puffer beim Zeigen über eine Tabelle in 16 oder 32 Bit um. RD3D im Fenster nimmt dann echte Farben statt der Systempalette.

Platz: RDGDI hat heute 134 Bytes Dateispielraum (18.298 von 18.432). Jedes KB mehr kostet 1 KB auf der Systemdiskette, frei sind 7 KB. Was nur Fassung 2 braucht, gehört nach RDFB, nicht nach RDGDI.

## Erster Kartentreiber: `BOCHS.DRV`
- Karte: Bochs-VBE (QEMU `-vga std`, auch VirtualBox). Erkennung über die Ports `1CEh`/`1CFh` (Kennung `B0C0h` bis `B0C5h`).
- Modus direkt über die Bochs-Register, Bank über Index 5. Kein INT 10h nötig.
- Keine 2D-Einheit: `kf` = 0. Alles läuft über den Software-Weg in RDFB. Gerade das soll er prüfen.
- Modi: 640x480, 800x600, 1024x768 in 8, 16 und 32 Bit.

## T5: verworfen, ersetzt durch `docs/HARDWARE.md` (21.12.2026)

Ein eigenes Programm `KARTE.EXE` mit Knopf in den Optionen war gebaut und in QEMU geprüft, ist aber verworfen (nicht
committet). Stattdessen kommt eine Hardwareverwaltung mit Treiberdiskette; die Erkennung steckt im Treiber, der Modus
wird auf der Grafik-Seite der Optionen gewählt. Geblieben ist nur der Name „Karte“ für die Grafikart in RDGDIX.

Regel für Kartentreiber aus T5: `init(0)` und `done()` müssen auch gehen, während RDFB denselben Treiber benutzt;
`done()` darf dabei nichts am laufenden Modus ändern.

## Reihenfolge

| Schritt | Inhalt | geprüft mit |
|---|---|---|
| T1 | Dieser Entwurf, Freigabe durch Karsten | — |
| T2 | RDGDI intern auf DWORD-Farben, Fassung 1 unverändert | alle Tests grün, Bilder gleich |
| T3 | `RDFB.MOD` mit 8 Bit, `BOCHS.DRV` mit 8 Bit | QEMU: Bild Punkt für Punkt gleich wie mit `VESA.DRV` |
| T4 | 16 und 32 Bit in RDFB und RDGDI: Bitmaps, Symbole, Umkehren, Ablage, `BufShow` | QEMU mit `BOCHS.DRV` in 16 und 32 Bit, eigene Vergleichsbilder |
| T5 | Karte erkennen, Modus wählen: über die Hardwareverwaltung (`docs/HARDWARE.md`, H1–H4) | QEMU |
| T6 | `S3.DRV`, Stufen S1 bis S4 aus dem S3-Plan (805 bis Trio), gleich für 8, 16, 32 Bit. Umgesetzt 22.12.2026, siehe `docs/S3.md` | DOSBox und DOSBox-X, dann echte Karte |
| T7 | ViRGE 2D (`S3V.DRV`, umgesetzt 22.12.2026), dann 3D als `*.3DT` für RD3D | DOSBox-X, dann echte Karte |

## Farbtiefen je Karte
Ein Kartentreiber meldet nur die Modi, die sein Chip beschleunigen kann. Quellen und Einzelheiten in `docs/S3.md`.

| Karte | 8 Bit | 16 Bit | 32 Bit | Hinweis |
|---|---|---|---|---|
| Bochs-VBE (QEMU) | ja | ja (565) | ja | keine 2D-Einheit, nur Software-Weg |
| S3 805, 928 | ja | zu klären | zu klären | |
| S3 864, 964, Trio | ja | ja | ja | 32 Bit: Farbregister als zwei WORDs |
| S3 ViRGE, Trio3D | ja | ja (565 und 1555) | **nein** | 2D kann 8/16/24, 3D 8 Bit mit Palette, 1555 und 24 Bit. Für 3D im Fenster bei 16 Bit muss der Schreibtisch 1555 nutzen |

Folge für RDFB und RDGDI: 16 Bit gibt es als 565 und als 1555. Beide müssen gehen, die Lage der Farbanteile kommt aus `KMODE`.

## Zu klären
- Welche Farbtiefen die 2D-Einheit von 805 und 928 kann (keine der gelesenen Quellen unterstützt diese Chips).
- Ob echte ViRGE ihre 2D-Register im Fenster bei `A0000h` zeigen (`CR53` Bit 4, in DOSBox-X geht es).
- Ob `RDFB.MOD` und RDGDI zusammen in das Speicherbudget des Profils Komfort passen.
- Ob der Zeiger in Hardware farbig sein soll (heute nur UND/XOR).
