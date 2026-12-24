# Zeichnen im Vollbild über die 2D-Einheit

Stand 22.12.2026, Branch `2D-und-3D-beschleunigen`. Auftrag von Karsten: Auch Vollbildprogramme wie Spiele sollen von der
Beschleunigung profitieren. Bisher zeichnete der Chip nur, was RD2 selbst auf den Schreibtisch malt.

## Für wen es etwas bringt

| Programm | Nutzen |
|---|---|
| RD2-Spiel (16 oder 32 Bit), das seine Figuren in den Bildspeicher legt | Füllen, Kopieren, Figuren und Bildwechsel im Chip |
| RD2/32-Spiel, das das Bild selbst im RAM malt | `ScreenUpdateZeilen` zeigt nur geänderte Zeilen; auf S3-Karten mit PCI schaltet der Kartentreiber den linearen Bildspeicher ein, auch wenn das BIOS ihn nicht kennt |
| DOS-Spiel | nichts, es spricht die Karte selbst an |

## Aufrufe

`ScreenOpen` und `ScreenClose` liegen in der SDK-Bibliothek (`sdk/VOLL2D.C`), die übrigen in `RDVOLL.MOD`. Das Modul ist nur geladen,
solange das Vollbild offen ist. Es liegt auf der Programmdiskette, die Systemdiskette und der residente Speicher wachsen nicht.

```c
SCREEN2D s;                                  /* auch die Antwort: Seiten, Ablage, Farblage, Chip */
s.groesse = sizeof s; s.w = 640; s.h = 480; s.bpp = 16;
if (!ScreenOpen(w, &s)) ...;                 /* holt den Schirm und setzt den Modus */
ScreenLoad(0, S2_ABLAGE, 32, 32, figur, 64, 2048);   /* Figur in die Ablage */
ScreenFill(0, 0, s.w, s.h, 0);
ScreenSprite(0, S2_ABLAGE, 32, 32, x, y, durch);   /* Punkte der Farbe durch bleiben weg */
ScreenFlip(1);                               /* zeigen, auf den Bildrücklauf warten */
ScreenClose(w);
```

- **Koordinaten:** Zeile 0 bis h-1 ist das Bild, das gerade gezeichnet wird, bei zwei Seiten das unsichtbare. Was darüber hinausragt, wird
  abgeschnitten, Figuren dürfen also ganz aus dem Bild laufen. Die Ablage beginnt bei `S2_ABLAGE` und bleibt beim Bildwechsel stehen,
  `s.ablage` sagt, wie viele Zeilen sie hat. (Der erste Entwurf begann sie bei `y = h`: Figuren unter dem Bildrand übermalten sie.)
- **Nach `ScreenFlip`** steht in der neuen Zeichenseite das vorletzte Bild: Das Programm zeichnet es ganz neu oder bessert beide Seiten nach.
- **Abschneiden:** Ziele werden am Bildrand abgeschnitten. Quellen müssen ganz im Bild oder ganz in der Ablage liegen.
- **Alt+Tab:** Nach `M_SCREENBACK` `ScreenOpen` noch einmal rufen und die Ablage neu laden.
- **Modi:** 640×480, 800×600 und 1024×768 mit 8, 16 und 32 Bit über den Kartentreiber, sonst jeder passende Modus des VESA-BIOS (8, 16 mit
  565, 32 Bit). Bei 8 Bit setzt das Programm die Palette mit `ScreenPalette`.

## Was der Chip übernimmt

| Karte | Füllen | Kopieren | Figuren |
|---|---|---|---|
| Trio, Vision 864/868/964/968, 928, 805 | ja | ja | ja (Farbvergleich, `KF_DURCH`) |
| ViRGE, Trio3D | ja (Trio3D nicht) | ja | Software |
| andere | Software | Software | Software |

- `Beschleunigung=` in `RD2.INI` gilt wie auf dem Schreibtisch: 0 aus, 1 geprüfte Chips, 2 auch ungeprüfte.
- `Karte=` genügt, der Schreibtisch selbst darf mit einer anderen Grafikart laufen.
- `ScreenOpen` prüft jeden Teil des Chips kurz in der Ablage nach. Stimmt etwas nicht, übernimmt die Software diesen Teil.
- In Software liest jede Figur ihre Punkte aus dem Bildspeicher. Das ist langsam, vor allem auf ISA-Karten. Ein Spiel, das ohne passende Karte
  schnell sein soll, malt besser selbst im RAM.

## Linearer Bildspeicher über den Kartentreiber

Kennt das BIOS nur Modi mit Bänken (VBE 1.2), fragt `ScreenModeVesa` in RD2/32 den Kartentreiber. Er sucht die Karte über das PCI-BIOS und
schaltet das Fenster ein (CR58 bis CR5A). Die Bibliothek glaubt der Adresse erst, wenn dort das Muster steht, das sie vorher durch Fenster A geschrieben hat. Beides zugleich geht bei S3 nicht: Mit linearem Speicher ist Fenster A tot (86Box, Trio64V+, 23.12.2026). Stimmt das Muster nicht, setzt sie den Modus neu und arbeitet mit Bänken.
Sonst bleibt es beim Schattenpuffer. ISA- und VLB-Karten haben kein PCI, dort bleibt es immer beim Schattenpuffer.

## Geprüft

`test/voll2d.sh` in DOSBox-X: letztes von 40 Bildern Punkt für Punkt gleich zwischen Chip, Software und VESA-BIOS, auf Trio64, ViRGE und
928, als 16- und als 32-Bit-Programm, auch nach einem Wechsel zum Schreibtisch. 964: Chipteile erkannt.
Alt+Tab von Hand in QEMU (`BOCHS.DRV`, Software): Bild danach gleich. `test/zeilen32.sh` prüft `ScreenUpdateZeilen`.

**Nicht geprüft / zu klären:**
- echte Karten, auch die Geschwindigkeit
- Alt+Tab von Hand mit einem S3-Chip (in DOSBox-X nur nachgestellt)
- Figuren auf der ViRGE im Chip, etwa über die 3D-Einheit
- 964 und 968: X.Org setzt dort in CR58 zusätzlich Bit 6
