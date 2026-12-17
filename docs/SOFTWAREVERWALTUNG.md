# Softwareverwaltung (RD2AVERW, 08.12.2026)

Die Softwareverwaltung installiert RD2-Anwendungen aus **RDP-Paketen** (RetroDesk-Paket), zeigt die installierten
Anwendungen an, verschiebt sie in einen anderen Ordner und deinstalliert sie wieder.

| Teil | Wo |
|---|---|
| Programm | `RD2AVERW.EXE` im RD2-Verzeichnis (`apps/averw/`, Netzdiskette) |
| Aufruf | RD-Menü „Softwareverwaltung…“, Doppelklick auf eine `.RDP`-Datei im Dateimanager |
| Start der Anwendungen | Menü **RD2-Programme** der Shell, unter den angehefteten Programmen (bis 12 installierte) |
| Verwaltungsdaten | `RD2AVERW.INI` im RD2-Verzeichnis |
| Symbole | `APPS2SYM.DAT` im RD2-Verzeichnis (getrennt von `FARBSYM.DAT`, das nur für Systemprogramme ist) |
| Pakete bauen | `python3 tools/mkrdp.py AUS.RDP ORDNER` |
| Beispiel | `apps/averw/beispiel/`, gebaut als `out/GRUSS.RDP` |
| Test | `bash test/averw.sh` |

## 1. Paketformat (.RDP)

Ein RDP-Paket ist eine **normale ZIP-Datei** (Verfahren „gespeichert“ oder Deflate, ohne Verschlüsselung) mit der
Endung `.RDP`. Es enthält:

- `INSTALL.INI` (Pflicht, im Wurzelverzeichnis des Pakets),
- die Anwendung selbst (Startprogramm und alle weiteren Dateien, Unterordner erlaubt),
- das Symbol der Anwendung als RDB-Bild (empfohlen).

Namen im Paket müssen DOS-tauglich sein (8.3). Längere Namen kürzt die Softwareverwaltung beim Entpacken wie RDZIP.
Höchstens 160 Einträge je Paket.

### INSTALL.INI

```ini
[Paket]
; Softwarename (Anzeige, Menü RD2-Programme), bis 31 Zeichen
Name=Burgenkampf
; 1 bis 8 Zeichen A-Z 0-9 _ - ; Schlüssel in RD2AVERW.INI und Vorgabe-Ordnername
Kurzname=BURGEN
Version=1.2
; Herkunft/Hersteller
Hersteller=Karsten
; Startprogramm, relativ zum Installationsordner (auch BIN\BURGEN.EXE)
Programm=BURGEN.EXE
; Symbol im Paket (RDB1), freiwillig
Symbol=BURGEN.RDB
; Platzbedarf nach der Installation, KB oder MB (1,5 MB), freiwillig
Platz=850 KB

; freiwillig, jede Zeile einzeln
[Voraussetzungen]
; mindestens: 8088 8086 186 286 386 486 586 (Pentium)
CPU=386
; Koprozessor (8087 ...)
FPU=1
; RD2/32-Programm: ab 386 und RD32.MOD im RD2-Verzeichnis
32Bit=1
; mindestens: CGA/HGC, EGA, VGA, SVGA, VESA (laufende Grafikart)
Grafik=VGA
; mindestens 4, 16 oder 256 Farben im laufenden Modus
Farben=256
; KB freier Speicher
RAM=400
; KB freies XMS
XMS=1024
; Klangkarte (mehr als der Lautsprecher)
Klang=1
; Paketreiber eingetragen
Netz=1
Maus=1

; was in den Installationsordner kopiert wird
[Dateien]
; eine Datei
1=BURGEN.EXE
2=LIESMICH.TXT
; ein Ordner mit allem darin (auch ohne \ am Ende, wenn es ein Ordner ist)
3=DATEN\
```

Kommentare stehen in eigenen Zeilen und beginnen mit `;`. Hinter einem Wert würden sie als Teil des Werts gelesen.

Statt einer Liste ist `1=*` erlaubt: dann wird alles im Paket kopiert. `INSTALL.INI` selbst wird immer mit in den
Installationsordner kopiert. Dateien, die nicht unter `[Dateien]` stehen, bleiben im Paket (z. B. das Symbol, wenn es
nur für die Softwareverwaltung gedacht ist).

Fehlt `Platz=`, rechnet die Softwareverwaltung den Bedarf aus den Dateien im Paket aus (angezeigt als „geschätzt“).
Pflicht sind `Name`, `Kurzname`, `Programm` und mindestens `[Dateien] 1=`. Das Startprogramm muss im Paket liegen und
unter `[Dateien]` erfasst sein.

### Symbol

Das Symbol ist ein RDB-Bild (SPEC.md Abschnitt 7): 32×32 Punkte, 1 oder 4 Bit (16 Farben) mit Maske, dahinter
freiwillig die CGA-Fassung 32×16 (Flag-Bit 2). Auf buntem Schirm erscheint es farbig, auf Schwarz-Weiß-Schirmen
rechnet der Kern es um, auf CGA nimmt er die CGA-Fassung, wenn es eine gibt.

`tools/mkrdp.py` baut das Bild selbst: Steht `Symbol=NAME.RDB` in der INSTALL.INI, fehlt aber `NAME.RDB` und
`NAME.ICO` ist da (Windows-Symbol), wird es umgewandelt wie mit `ICO2RDB` (SDK). Gibt es stattdessen
`NAME.TXT` (Textbild wie bei `tools/mkrdb.py`), wird daraus ein 16-Farben-Bild, mit `NAME_C.TXT` als
CGA-Fassung. Die Vorlagen (`.ICO`, `.TXT`) kommen nicht ins Paket.

### Paket bauen

```sh
python3 tools/mkrdp.py out/BURGEN.RDP pfad/zum/ordner
```

`mkrdp.py` prüft die INSTALL.INI (Pflichtangaben, Kurzname, Startprogramm, Symbol), meldet Einträge unter
`[Dateien]`, die zu nichts passen, und packt den Ordner mit Deflate.

## 2. Installieren

1. Doppelklick auf die `.RDP`-Datei im Dateimanager (oder Softwareverwaltung > „Installieren…“).
2. Die Softwareverwaltung liest die INSTALL.INI. Fehlt etwas von den `[Voraussetzungen]`, warnt sie und nennt, was
   fehlt („… braucht, was hier fehlt: RD2/32“). Installieren geht trotzdem, wenn man „Ja“ wählt.
   Die Grafik wird gegen die laufende Grafikart geprüft (VGA in 16 Farben erfüllt `Grafik=VGA`, aber nicht `Farben=256`).
   Der Installationsdialog zeigt Name, Version, Hersteller, **Platzbedarf und freien Platz** auf dem Ziellaufwerk
   (wird beim Ändern des Laufwerks neu ermittelt), die Voraussetzungen und was davon nicht erfüllt ist.
3. Abfrage **„Installieren nach“**. Vorgabe ist `<RD2-Verzeichnis>\RD2APPS\<Kurzname>`, also z. B.
   `C:\RD2\RD2APPS\BURGEN`. Der Ordner und `RD2APPS` werden angelegt. Der Ordner muss neu oder leer sein,
   einen Ordner mit Inhalt lehnt sie ab und fragt erneut. Nicht erlaubt sind außerdem die Wurzel eines
   Laufwerks, das RD2-Verzeichnis selbst und Ordner, in denen RD2 liegt.
   Reicht der freie Platz nicht, warnt sie ebenfalls (installieren geht nach Rückfrage trotzdem).
4. Dateien laut `[Dateien]` entpacken (mit CRC-Prüfung). Bei einem Fehler wird der Ordner wieder gelöscht.
   Weil er vorher neu oder leer war, trifft das nur Dateien aus dem Paket.
5. Symbol nach `APPS2SYM.DAT`, Eintrag in `RD2AVERW.INI`, die Shell nimmt die Anwendung ins Menü
   **RD2-Programme** auf (Menütext = Name, Klick startet das Startprogramm). Installierte Programme stehen dort unter den
   angehefteten (PROGRAMM.LST) und zählen beim Kennbuchstaben weiter.

Ist dieselbe Anwendung (gleicher Kurzname) schon installiert, fragt die Softwareverwaltung, ob sie ersetzt werden soll.
**Eigene Dateien im Ordner der alten Fassung werden dabei gelöscht**, die Rückfrage weist darauf hin. Ablauf:

- Nach „Ja“ kommen erst alle weiteren Fragen. Wer dort abbricht, behält die alte Fassung unverändert.
- Vor dem Entpacken wird der alte Ordner am selben Ort umbenannt, aus `BURGEN` (oder `BURGEN.V1`) wird `BURGEN.ALT`.
  Heißt er selbst schon so, wird daraus `BURGEN.AL_`.
- Erst wenn die neue Fassung entpackt und eingetragen ist, wird er gelöscht. Bei einem Fehler bekommt er seinen Namen
  zurück. Während des Ersetzens ist also Platz für beide Fassungen nötig.
- Ziel darf der Ordner der alten Fassung sein (Vorgabe), aber kein Unterordner davon.
- Gibt es `BURGEN.ALT` schon, zum Beispiel nach einem Stromausfall beim Ersetzen, bricht die Softwareverwaltung mit einer
  Meldung ab und ändert nichts. In dem Ordner kann die alte Fassung liegen: erst prüfen und sichern, dann umbenennen
  oder löschen.

Es sind höchstens 12 Anwendungen möglich (so viele Plätze hat das Menü).

Der Basisordner lässt sich in `RD2AVERW.INI` ändern, z. B. auf eine andere Platte:

```ini
[Einstellungen]
Basis=D:\APPS
```

## 3. Softwareverwaltung (Liste)

RD-Menü > „Softwareverwaltung…“ zeigt alle installierten Anwendungen mit Version, darunter Hersteller, Version und
Ordner der gewählten Anwendung.

- **Installieren**: RDP-Paket auswählen und installieren (wie oben).
- **Deinstallieren**: nach Rückfrage wird der Ordner der Anwendung komplett gelöscht, auch eigene Dateien darin,
  das Symbol aus `APPS2SYM.DAT` entfernt und der Eintrag aus dem Menü RD2-Programme genommen.
- **Verschieben**: neuer Ordner (darf noch nicht existieren). Die Dateien werden kopiert, danach der alte Ordner
  gelöscht, `Ordner=` und `Programm=` in `RD2AVERW.INI` angepasst. Schlägt das Kopieren fehl, bleibt alles, wie es war.

Befehlszeile (auch für Skripte):

```
RD2AVERW                      Liste
RD2AVERW pfad\NAME.RDP        installieren
RD2AVERW /D KURZNAME          deinstallieren
RD2AVERW /M KURZNAME ZIEL     verschieben
RD2AVERW T ...                Testmodus: keine Rückfragen, Vorgabeziel, Meldungen auf COM1 (test/averw.sh)
```

## 4. RD2AVERW.INI

Liegt im RD2-Verzeichnis und wird nur von der Softwareverwaltung geschrieben. Die Shell liest sie für das Menü.

```ini
; Reihenfolge im Menü RD2-Programme, lückenlos 1..n
[Anwendungen]
1=BURGEN
2=GRUSS

[BURGEN]
Name=Burgenkampf
Kurzname=BURGEN
Version=1.2
Hersteller=Karsten
Ordner=C:\RD2\RD2APPS\BURGEN
Programm=C:\RD2\RD2APPS\BURGEN\BURGEN.EXE
; Schlüssel in APPS2SYM.DAT (leer: kein Symbol)
Symbol=BURGEN
; woher installiert
Paket=A:\BURGEN.RDP
; Anzahl entpackter Dateien
Dateien=12

; freiwillig
[Einstellungen]
Basis=C:\RD2\RD2APPS
```

## 5. APPS2SYM.DAT

Gleiches Format wie `FARBSYM.DAT`: hintereinander je Symbol `char name[8]` (Startprogramm ohne Endung, groß, mit 0
aufgefüllt), `WORD nr` (immer 1 = Symbol 1 des Programms), `WORD länge`, danach das RDB-Bild.

Der Kern (`RDKX.MOD`, `IconDraw`/`IconDrawFile`) sucht ein Programmsymbol in dieser Reihenfolge (seit 17.12.2026):

1. `APPS2SYM.DAT` (installiertes Paket, jeder Schirm),
2. ein farbiges Bild im Programm selbst (nur bei buntem Schirm),
3. `FARBSYM.DAT` (nur bei buntem Schirm, für die mitgelieferten Programme),
4. das Schwarz-Weiß-Bild im Programm.

Ein fremdes Programm mit eigenem farbigem Symbol behält es also auch dann, wenn es so heißt wie eines von RD2. Das Symbol erscheint damit überall,
wo die Shell das Programm zeigt: im Dateimanager und auf dem Schreibtisch (Datei > „Auf den Schreibtisch“).
Menüeinträge haben in RD2 keine Symbole.

Das Symbol hängt am Dateinamen des Startprogramms. Haben zwei Anwendungen ein gleichnamiges Startprogramm, gilt das
zuletzt installierte Symbol. Beim Deinstallieren bleibt es, solange eine andere Anwendung denselben Namen nutzt.

## 6. Hinweise für Anwendungen

- Eine Anwendung soll ihre Dateien über den eigenen Programmpfad finden, nicht über das aktuelle Verzeichnis.
- Eigene Einstellungen gehören in den Installationsordner, dann verschwinden sie beim Deinstallieren mit.
- Für Pakete mit Bedingungen (386, Klangkarte, …) oder eigenem Setup gibt es weiterhin `RDSETUP` mit `SETUP.INF`.
