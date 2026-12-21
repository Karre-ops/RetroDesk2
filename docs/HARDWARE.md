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
3. Das SDK bleibt auf **Diskette 4**, die Treiber bekommen ihre eigene Diskette.
4. Im 720-KB- und 1,44-MB-Satz ebenso: SDK auf einer eigenen Diskette 4, Treiber auf einer eigenen Diskette
   (so verstanden; die Nummerierung der Treiberdiskette in diesen Sätzen ist noch festzulegen).

## Was sich nicht sicher erkennen lässt

| Hardware | Grund | Folge |
|---|---|---|
| Covox und andere Klangwandler am Druckerport | nur Ausgabe, keine Antwort | nur von Hand |
| Druckermodell (Epson, ESC/P2, PCL) | am Port ist nur „da / nicht da“ zu sehen | nur von Hand |
| ISA-Karten an ungewohnten Ports (Sound-Blaster-Nachbauten mit Steckbrücken) | ohne Kennregister nur Durchprobieren, das andere Karten stören kann | Probe nur nach Rückfrage |
| SVGA-Chips vor VESA (ET4000, frühe Cirrus, Trident, Paradise) | chipeigene Registertricks, auf fremden Karten gefährlich | Probe nur nach Rückfrage |
| Netzwerkkarte ohne geladenen Paketreiber | NE2000 an beliebigem Port nur riskant zu finden | Paketreiber nötig, sonst von Hand |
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

## Hardwareverwaltung (RD2-Programm)

- Liste nach Bereichen: Grafik, Klang, Maus, Netz, Drucker, Joystick, 3D. Je Eintrag: Gerät, Treiber, Zustand
  (erkannt, von Hand gewählt, Treiber fehlt).
- Knöpfe:
  - **Erkennen**: alle Treiber im RD2-Ordner und auf der Treiberdiskette befragen (`HE_SICHER` sofort, `HE_RISKANT` nach Rückfrage).
  - **Treiber installieren...**: von der Treiberdiskette oder aus einem Ordner; kopiert die Datei in den RD2-Ordner und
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
bleibt trotzdem eigene Diskette 4 (entschieden).

**Folgen:**
- Programmdiskette rund 85 KB frei.
- 360-KB-Satz: eine Diskette mehr. 720-KB- und 1,44-MB-Satz: eigene Treiberdiskette und eigene SDK-Diskette 4.
  CD, Festplatten-ZIP und USB: Ordner `TREIBER`.
- INSTALL und Text-Installation kopieren nur noch die Grundtreiber und die erkannten oder gewählten Treiber.
- `tools/budget.txt` bekommt eine neue Diskettenklasse (Vorschlag `H`), `mkset.sh`, `mkverteil.sh`, INSTALL und viele
  Tests müssen angepasst werden; die Tests bauen ihre Disketten heute nach der Spalte „Diskette“.

**Von Disketten ohne Installation (entschieden):** Braucht RD2 einen Treiber, der nicht im RD2-Ordner liegt, bittet es um
die Treiberdiskette („RD2 TREIBER“) und lädt ihn von dort. ModLoad merkt sich schon heute Diskettenname und Seriennummer;
zu klären ist, wie die Bitte aussieht, bevor die Grafik läuft (Textmodus) und danach (Meldung).

## Reihenfolge

| Schritt | Inhalt |
|---|---|
| H1 | `HWBESCHR` in `sdk/RD2DRV.H` festlegen, Treiberliste und Nummerierung der Treiberdiskette festlegen |
| H2 | Treiberdiskette: Klasse in `budget.txt`, `mkset.sh`, `mkverteil.sh`, INSTALL, Tests |
| H3 | `HWBESCHR` in alle vorhandenen Treiber (zuerst BOCHS, SB, AdLib, VESA) |
| H4 | Hardwareverwaltung, „Hardware erkennen...“ in den Optionen, Modusliste der Karte auf der Grafik-Seite |
| H5 | danach T6 `S3.DRV` als erster Treiber, der nur über diesen Weg kommt |
