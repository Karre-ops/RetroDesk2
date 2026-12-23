# RD3D: eine 3D-API für alle Karten (Entwurf, 23.12.2026)

Stand 23.12.2026: Kern, Software-Treiber, S3 ViRGE (`S3V.3DT`), Testtafel und Demo laufen, das alte `RD3D` ist gelöscht. Als Nächstes Voodoo 1. Quellen in `src/rd3d`, Tests `r3kern.sh`, `tafel3d.sh`, `s3d.sh`.

## Ziel (Karsten, 23.12.2026)
- Dem Programm ist egal, welche Karte von welchem Hersteller im Rechner steckt, in 2D wie in 3D.
- Der Umfang der API entspricht DirectX 7. Der Treiber meldet, was die Karte davon in Hardware kann.
- Verlangt ein Programm keine 3D-Karte, läuft es ohne sie in Software. Verlangt es eine und fehlt sie, sagt RD2 das vor dem Start.

„Umfang wie DirectX 7“ heißt: dieselben Fähigkeiten. Namen und Aufrufe sind eigene, es ist keine Nachbildung von Direct3D.

- Das bisherige `RD3D` benutzt kein Programm außerhalb des Repos. Es wird **ganz ersetzt**, nichts davon wird mitgeschleppt (Karsten, 23.12.2026).

## Warum eine neue API
Das bisherige `RD3D` kennt 256 Farbnummern aus 16 Rampen und 16 Helligkeiten. Farbe je Ecke, farbiges Licht und Texturen mit weichem Alpha lassen
sich damit nicht ausdrücken. Außerdem steckt der ViRGE-Treiber fest in jedem Programm, für jede neue Karte müsste man es neu bauen.
`WUERFEL` und `TAFEL3D` werden auf die neue API umgeschrieben, `sdk/RD3D.C` und `sdk/RD3DS3.C` entfallen danach.

## Schichten

| Schicht | Datei | Aufgabe |
|---|---|---|
| Programm | `SPIEL.EXE` | kennt nur `RD3D.H` |
| Verbindung | `RD3D.LIB`, wenige KB | lädt den Kern, prüft die Fassung |
| **Kern** | `RD3D.M32` | Zustände, Matrizen, Licht, Abschneiden, Ersatzwege, Verwaltung der Texturen |
| **Treiber** | `VOODOO.3DT`, `S3V.3DT`, `SOFT3D.3DT` ... | zeichnet fertige Dreiecke, sonst nichts |

- Kern und Treiber sind 32-Bit-Module (`.M32`, `rd32_modload` gibt es schon). Verbesserungen und neue Karten erreichen fertige Spiele ohne Neubau.
- **Kartensuche:** Beim Öffnen fragt der Kern alle `*.3DT` im RD2-Ordner, ob ihre Karte da ist. Der höchste Rang gewinnt (ViRGE 10, Voodoo 50). `RD2.INI [System] Treiber3D=` legt einen fest, `SOFT` erzwingt Software, ebenso `Beschleunigung=0`.
- Der Kern liegt bei RD2/32, die Treiber liegen auf der Treiberdiskette. Die Hardwareverwaltung installiert nur den passenden.
- Kern und Software-Treiber gibt es doppelt: `RD3D.M32`, `SOFT3D.3DT` für Rechner mit 387, `RD3DE.M32`, `SOFT3DE.3DT` ohne. Die Bibliothek wählt selbst.
- An den Grenzen zwischen Programm, Kern und Treiber steht nie ein Gleitkommawert direkt in einem Aufruf, nur in Strukturen: Mit und ohne 387 übergibt Watcom ihn verschieden.
- Voraussetzung wie bisher: 386 mit DPMI. Die API rechnet mit Gleitkommazahlen (32 Bit). Ohne 387 rechnet die Laufzeit in Software, das ist langsam.

## Die API

Vorsilbe `R3`.

### Öffnen und Bild
| Funktion | Zweck |
|---|---|
| `R3Open(w, h, bpp, fenster, wunsch)` | Vollbild oder Fenster; `wunsch`: Tiefenpuffer, Stencil, Kantenglättung |
| `R3Close`, `R3Begin`, `R3End`, `R3Flip` | Ende, Bildanfang, Bildende, Zeigen |
| `R3Clear(was, farbe, tiefe, stencil)` | auch nur ein Teil des Bildes |
| `R3Info(&i)` | Name der Karte, Speicher, Bildformat, Fähigkeiten |
| `R3Kann(merkmal)` | `R3_CHIP`, `R3_ERSATZ`, `R3_SOFTWARE` oder `R3_FEHLT` |
| `R3Modi(tab, n)` | mögliche Auflösungen |
| `R3Lesen(x, y, w, h, puffer)` | Bild zurücklesen (Bildschirmfoto, Tests) |

### Ecken und Zeichnen
```c
typedef struct {            /* fertig gerechnet, Bildpunkte */
    float x, y, z, rhw;     /* z 0..1, rhw = 1/Entfernung */
    DWORD farbe, glanz;     /* ARGB; Alpha von glanz = Nebel */
    float u0, v0, u1, v1;   /* zwei Texturen, 0..1 = ganze Textur */
} R3TL;
typedef struct {            /* der Kern rechnet Lage und Licht */
    float x, y, z, nx, ny, nz;
    DWORD farbe;
    float u0, v0, u1, v1;
} R3ECKE;
```
- `R3Draw(art, ecken, n)` und `R3DrawIndex(art, ecken, n, index, m)`. Arten: Punkte, Linien, Linienzug, Dreiecke, Streifen, Fächer.
- `R3Puffer`: Ecken einmal ablegen und oft zeichnen. Karten mit eigener Transformation halten sie später im Bildspeicher.

### Texturen
- `R3TexNeu(w, h, stufen, format)`, `R3TexLaden`, `R3TexWeg`, `R3Tex(stufe, textur)`.
- Formate für das Programm: 8 Bit mit Palette, 565, 1555, 4444, 8888, 8 Bit Alpha, 8 Bit Helligkeit, DXT1 bis DXT5.
- Der Kern rechnet in ein Format um, das der Treiber kennt, und verkleinert zu große Texturen.
- Passen nicht alle Texturen in die Karte, wirft der Kern die am längsten unbenutzte hinaus. Das Programm muss sich nicht darum kümmern.

### Zustände (`R3Set(zustand, wert)`)
| Gruppe | Inhalt |
|---|---|
| Tiefe | an/aus, schreiben, 8 Vergleiche, Z oder W, Versatz |
| Alpha | Test mit 8 Vergleichen, Mischen mit den Faktoren von DirectX 7 |
| Texturstufe 0 und 1 | Verknüpfung (Ersetzen, Multiplizieren, Addieren, Mischen), Filter (Punkt, bilinear, trilinear), Wiederholen, Spiegeln, Klemmen |
| Farbe | flach oder Verlauf, Glanzfarbe, Farbschlüssel |
| Nebel | linear, exponentiell, je Ecke oder je Bildpunkt |
| Stencil | Vergleich, Maske, Aktionen |
| Sonstiges | Rückseiten weglassen, Ausschnitt, Kantenglättung, Streuraster (Dithering) |

### Lage und Licht
- `R3Matrix(welt / kamera / projektion / textur, m)`, `R3Material`, `R3Licht(nr, &l)` mit bis zu 8 Lichtern: gerichtet, Punkt, Kegel.
- Eigene Schnittebenen (6). Erzeugte Texturkoordinaten für Spiegelungen.

## Was die Karte nicht kann

**Ein Bild wird entweder ganz vom Chip oder ganz in Software gezeichnet.** Gemischt ginge nur mit langsamem Zurücklesen des Bildspeichers und
unterschiedlicher Rundung der Tiefe. Fehlt dem Chip etwas, gilt diese Reihenfolge:

1. **Ersatz mit gleichem Ergebnis:** etwa zwei Durchgänge statt zweier Texturen in einem, Lage und Licht auf dem Prozessor. `R3_ERSATZ`.
2. **Weglassen oder vereinfachen:** nur bei Effekten, ohne die das Bild noch stimmt (trilinear wird bilinear, Bump-Map wird normale Textur). `R3_FEHLT`.
3. **Das Programm braucht die Funktion:** Es meldet sie in der `.RC` an, siehe unten.

| Merkmal | Ersatz | wenn auch das nicht geht |
|---|---|---|
| Transformation, Licht, Abschneiden | Prozessor (Kern) | – |
| zwei Texturen, Lightmap | zweiter Durchgang mit Mischen | zweite Textur weglassen |
| trilinear | zwei Durchgänge | bilinear |
| Nebel je Bildpunkt | Nebel je Ecke | – |
| Glanzfarbe | zweiter Durchgang mit Addieren | weglassen |
| Texturformat unbekannt, zu groß | umrechnen, verkleinern | – |
| Cube-Map | Kugeltextur (Sphere-Map) | weglassen |
| DOT3, Umgebungs-Bump | keiner | normale Textur |
| Stencil | keiner | fehlt |
| Kantenglättung | keiner | aus |

## Verlangt das Programm eine Karte?
`BEDARF` in der `.RC` gibt es schon (`3D SOFTWARE`, `3D BESCHLEUNIGER`), geprüft wird vor dem Start. Neu:
```
BEDARF CPU 586 3D BESCHLEUNIGER MIT ZWEITEXTUREN STENCIL
```
- `BESCHLEUNIGER` heißt künftig: Karte da **und** Treiber installiert. Heute genügt die gefundene Karte.
- `MIT ...` braucht ein Byte in `RDBEDARF`, dort ist `frei` noch unbenutzt (8 Merkmale). Alte Programme ändern sich nicht.
- Welche Merkmale die Karte hat, trägt die Hardwareverwaltung beim Installieren des Treibers in `RD2.INI` ein. So braucht die Prüfung keinen 32-Bit-Teil.

| Lage | Verhalten |
|---|---|
| Programm verlangt keine Karte, keine da | läuft in Software |
| Karte da, Treiber fehlt | „In diesem Rechner steckt eine 3dfx Voodoo, der Treiber ist nicht installiert.“ mit Knopf zur Hardwareverwaltung. Verlangt das Programm keine Karte: einmaliger Hinweis, dann Software |
| Programm verlangt Karte, keine da | „SPIEL braucht eine 3D-Grafikkarte. In diesem Rechner wurde keine gefunden.“ |
| Karte da, Merkmal fehlt | „SPIEL braucht Stencil. Die Karte 3dfx Voodoo kann das nicht.“ |
| Chip antwortet nicht oder Selbsttest falsch | Software, wie heute bei der ViRGE |

## Treiberschnittstelle
```c
typedef struct {
    WORD groesse, fassung;          /* 0x0200 */
    char name[32];
    DWORD kann;                     /* R3K_*: was der Chip selbst macht */
    DWORD formate;                  /* Texturformate */
    WORD texmax, texseite, stufen;  /* groesste Textur, Seitenverhaeltnis, Texturen je Durchgang */
    int  (*finden)(R3KARTE *k);     /* erkennen, nichts verstellen */
    int  (*modi)(R3MODUS *m, int n);
    int  (*open)(R3BILD *b);        /* Modus setzen, Selbsttest */
    void (*close)(void);
    void (*clear)(DWORD was, DWORD farbe, float tiefe, DWORD stencil);
    int  (*zustand)(const R3ZUST *z);          /* 0 = kann diese Kombination nicht */
    int  (*texladen)(R3TEX *t);  void (*texweg)(R3TEX *t);
    void (*dreiecke)(const R3TL *e, const WORD *index, int n);
    void (*linien)(const R3TL *e, const WORD *index, int n);
    void (*flip)(int warten);
    int  (*lesen)(int x, int y, int w, int h, DWORD *puffer);
    int  (*tot)(void);              /* 1 = Zeitgrenze abgelaufen */
    int  (*neu)(void);              /* nach Alt+Tab und fremdem Moduswechsel */
    void *frei[8];                  /* spaeter: Ecken im Chip, Transformation und Licht */
} R3TREIBER;
```
- `zustand` bekommt immer den vollständigen Satz. Sagt der Treiber 0, sucht der Kern einen Ersatzweg.
- Der Treiber bekommt nur abgeschnittene Dreiecke in Bildpunkten. Damit bleibt er klein, alles Gemeinsame steckt im Kern.
- `kann` darf nur melden, was im Emulator oder auf echter Karte geprüft ist. Ungeprüftes schaltet wie bei S3 erst `Beschleunigung=2` frei.

### Der Monitor muss immer zurückkommen
Eine Voodoo 1 oder 2 schaltet den Monitor auf sich um. Endet ein Programm dann durch einen Absturz, bliebe der Schirm schwarz.
- Der Treiber hinterlegt beim Öffnen bei `RD32.MOD` eine kurze Liste von Schreibzugriffen (PCI-Konfiguration, Speicher, Port), die den Monitor zurückschalten.
- `RD32.MOD` führt sie bei jedem Programmende aus, auch nach einem Absturz, und bei Alt+Tab. Es sind nur Daten, das Programm muss dafür nicht mehr laufen.

## Die Karten

Belegt durch die Datenblätter unten. Was dort nicht steht, ist als „zu klären“ markiert.

| | Voodoo 1 | Voodoo 2 | ViRGE, ViRGE/VX |
|---|---|---|---|
| Fenster | nein | nein | ja, Schreibtisch mit 15 Bit |
| Bild | 16 Bit (565), gerastert aus 24 Bit | ebenso | 15 Bit (1555) |
| Auflösung mit Tiefe | 640×480 mit 2 MB, 800×600 mit 4 MB Bildspeicher | ebenso, mehr zu klären | bis 800×600 mit 4 MB |
| Tiefe | 16 Bit, Z oder W | ebenso | 16 Bit Z |
| Texturen | bis 256, Seiten bis 8:1; 565, 1555, 4444, Palette (nicht bei Revision 0) | ebenso, zu prüfen | 8 Bit Palette, 1555, 4444, 8888 |
| Mischen | Alpha, Farbe, Eins, je auch umgekehrt; auch Lightmaps | ebenso | **nur nach Alpha** |
| Nebel | Tabelle mit 64 Stufen, je Bildpunkt | ebenso | je Ecke, **nicht zusammen mit Alpha je Ecke** |
| Texturen je Durchgang | 1 | 2 | 1 |
| Alpha-Test, Farbschlüssel | ja | ja | nein, durch Mischen ersetzt |
| Dreieck vorbereiten | Prozessor | Chip | Prozessor |
| Stencil, Transformation | nein | nein | nein |

**Folge für die ViRGE:** Sie kann nicht mit der Farbe im Bild multiplizieren oder addieren. Lightmaps und Glanz lässt der Kern dort weg oder rechnet
sie vorher in die Textur hinein. Was davon gut genug aussieht, zeigt die Testtafel.

**Später:** Voodoo 3 hat zwei Textureinheiten, eine eigene 2D-Einheit und ist nach Datenblatt zur SST-1 kompatibel. Riva, GeForce, ATI folgen, sobald
sich eine Karte testen lässt.

### 3dfx direkt statt über Glide
Glide müsste mitgeliefert werden, und ob seine Lizenz zur GPL passt, ist fraglich. Der Treiber spricht die Register selbst an, wie bei der ViRGE:
- Karte: PCI-Hersteller 121Ah, ein Speicherfenster von 16 MB. Register ab 0, Bildspeicher ab 4 MB, Texturspeicher ab 8 MB.
- Monitor: Bit 0 in `fbiInit0` (210h), vorher in der PCI-Konfiguration (40h) das Schreiben freigeben.
- Bildtakt und DAC: wie in Linux `sstfb.c` (GPL-2.0, Code darf mit Herkunftsangabe übernommen werden).
- Es braucht kein VESA mit linearem Bildspeicher auf der normalen Grafikkarte.

## 2D: gleiches Ziel, fast fertig
| | Stand |
|---|---|
| Schreibtisch und Fenster | Programme kennen nur RDGDI, Kartentreiber oder Software dahinter |
| Vollbild (`ScreenOpen` ...) | ebenso, für 16 und 32 Bit |
| Offen | andere Hersteller als S3; `ScreenOpen` meldet `chip`, das Programm muss es nicht auswerten |

Karten mit 2D und 3D bekommen zwei Dateien (`.DRV` für den Schreibtisch, `.3DT` für 3D). Die Hardwareverwaltung zeigt sie als ein Gerät.

## Testtafel
`TAFEL3D` wird auf die neue API umgestellt und deckt alle vier Stufen ab. Unter jedem Feld steht `Chip`, `Ersatz`, `Software` oder `fehlt`.
Der Software-Treiber rechnet alle Felder und liefert das Vergleichsbild. Er soll richtig sein, nicht schnell.

### Der Retro-PC (Karsten, 23.12.2026)
Die Demo behält die RD2-Logos (A auf dem Schirm, B2 auf dem Gehäuse) und das vorhandene Modell des PCs.
- **Stufe 1:** der PC wie bisher: Texturen, Licht, Tiefe.
- **Stufe 2:** derselbe PC mit allen Effekten, einer nach dem anderen zugeschaltet, der Name des Effekts steht dabei:

| Effekt | wo |
|---|---|
| Lightmap | Lichtkegel einer Lampe auf Tisch und Wand |
| Glanzlicht | Gehäuse und Tasten |
| Spiegelung (Kugeltextur) | Glas des Monitors, Metall am Laufwerk |
| Addieren | Leuchten des Bildschirms, Leuchtdioden |
| Stencil | Schatten auf dem Tisch, Spiegelbild in der Tischplatte |
| Bump-Map (DOT3) | raue Oberfläche des Gehäuses |
| Nebel, Alpha | Dunst im Raum, halb durchsichtiges Glas |
| Kantenglättung | am Ende ein und aus |

Oben rechts zählt Stufe 2 die Bilder je Sekunde.

Kann die Karte einen Effekt nicht, steht `Ersatz` oder `fehlt` daneben, und der PC läuft ohne ihn weiter.

## Schritte
| | Inhalt | Prüfung |
|---|---|---|
| **A1** | dieser Entwurf | Freigabe durch Karsten |
| **A2** | Kern und Software-Treiber: Grundlage, Texturen, Mischen, Nebel; Module aus dem RD2-Ordner laden | Testtafel Stufe 1 und 2 |
| **A3** | Lage, Licht, zwei Texturen, Stencil in Software | Testtafel Stufe 3 |
| **A4** | `S3V.3DT` aus `RD3DS3.C`, danach altes `RD3D` löschen | 3D-Tests auf der neuen API, DOSBox-X |
| **A5** | `VOODOO.3DT` für Voodoo 1, Zurückschalten des Monitors in `RD32.MOD` | DOSBox-X, danach Karstens Pentium MMX mit Voodoo 1 |
| **A6** | `BEDARF MIT`, Meldungen, Hardwareverwaltung | QEMU, DOSBox-X |
| **A7** | Cube-Map, Bump-Map, DXT, Kantenglättung in Software | Testtafel Stufe 4 |
| **A8** | Voodoo 2 | echte Karte oder 86Box |

Nach A6 kann der Branch nach `main`. A7 und A8 hängen daran nicht.

## Prüfen
- DOSBox-X bildet genau eine **Voodoo 1** nach (`voodoo_card=software`), die Voodoo 2 ist im Quelltext vorhanden, aber nicht wählbar.
- Vergleich Chip gegen Software mit Toleranz, wie bei der ViRGE.
- Absturztest: Ein Programm stürzt im Voodoo-Bild ab, danach muss der Schreibtisch sichtbar sein.
- Geschwindigkeit nur auf echten Rechnern, jeder Wert mit Rechner, Karte und BIOS-Version.

## Quellen (nur gelesen)
| Quelle | Nutzung |
|---|---|
| 3dfx, *SST-1 Graphics Engine*, Revision 1.61, 1.12.1999 | Voodoo 1: Fakten |
| 3dfx, *Voodoo2 Graphics*, Revision 1.16, 1.12.1999 | Voodoo 2: Fakten |
| 3dfx, *Avenger* und *Voodoo3 Programming Guide* 1.4a | Voodoo 3: Fakten |
| Linux `sstfb.c`, `sstfb.h`, `tdfxfb.c` | Einrichtung der Karte, GPL-2.0 |
| DOSBox-X 2026.12.01, `voodoo_emu.cpp` | Gegenprobe |
| S3, *ViRGE Integrated 3D Accelerator* | ViRGE: Mischen und Nebel (15.4.8.4, 15.4.8.5) |

## Zu klären
- Tempo des Software-Treibers: in QEMU 640×480 mit allen Effekten rund 1 Bild je Sekunde, 320×200 rund 2,6. Er ist auf richtig ausgelegt.
- Größe von Kern und Treibern und wie viel Speicher ein Programm dafür zusätzlich braucht.
- Voodoo 2: Auflösung mit Tiefe über 800×600, Unterschiede bei Texturen.
- Ob zwei Programme gleichzeitig 3D im Fenster nutzen können, wenn der Treiber je Programm geladen ist (bei der ViRGE geht es heute).
