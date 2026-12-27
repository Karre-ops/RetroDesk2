# FileJob: Dateien und Ordner bearbeiten (API 2.6)

`BOOL FileJob(HWND owner, FILEJOB FAR *a)` kopiert, verschiebt, löscht und legt in den Müll, Ordner samt Inhalt.
Schreibtisch, Müll und Dateimanager benutzen alle diese eine Funktion. Sie stellt auch die Fragen, zeigt nach knapp
einer Sekunde ein Fenster mit Fortschritt und bricht mit Esc oder „Abbruch“ ab.

Code: `src/ctl/RDKOPIE.C` (`RDKOPIE.MOD`, Systemdiskette). RDCTL lädt das Modul nur für den Vorgang (14 KB, dazu 4 bis 16 KB Puffer).

| `art` | Wirkung | `namen` | `ziel` |
|---|---|---|---|
| `FJ_COPY`, `FJ_MOVE` | kopieren, verschieben | Einträge in `ordner` | Zielordner, wird bei Bedarf angelegt |
| `FJ_DELETE` | endgültig löschen | Einträge | – |
| `FJ_TRASH` | in den Müll; auf Diskette und Netz endgültig, `art` wird dann `FJ_DELETE` | Einträge | – |
| `FJ_RESTORE` | aus dem Müll an den alten Ort, `ordner` = `X:\PAPIERK\` | Namen im Müll | – |
| `FJ_RENAME`, `FJ_MKDIR` | umbenennen, neuer Ordner | alter Name bzw. – | neuer Name |
| `FJ_ATTR` | Attribute `attr` setzen | Einträge | – |
| `FJ_PROPS` | Eigenschaften zeigen und ändern | Einträge, leer = Laufwerk | – |
| `FJ_FIND` | Dateien suchen, ab `ordner` | leer oder Vorgabe für das Muster | Rückgabe: voller Pfad des gewählten Treffers |
| `FJ_ZIP` | in ein ZIP-Archiv packen, Ordner samt Inhalt | Einträge in `ordner` | Archiv; gibt es das schon, kommen die Dateien dazu |
| `FJ_UNZIP` | Archiv entpacken oder prüfen | Archiv in `ordner`, dahinter auf Wunsch einzelne Einträge (`ORDNER/` = alles darin) | Zielordner, leer = Ordner mit dem Namen des Archivs |

`ordner` endet mit `\`. `namen` ist eine Liste `"A.TXT\0BILDER\0"` mit einer zusätzlichen 0 am Ende.

| `flags` | |
|---|---|
| `FJF_FRAGE` | Ziel bzw. Namen eingeben lassen (`ziel` ist die Vorgabe), vor dem Löschen fragen |
| `FJF_ALLE` | Vorhandenes ohne Frage ersetzen |
| `FJF_STILL` | keine Fragen und Meldungen; Vorhandenes und Systemdateien bleiben |
| `FJF_KOPIE` | Kopieren in denselben Ordner legt `BRIEF1.TXT` an, sonst geschieht nichts |
| `FJF_PRUEF` | `FJ_UNZIP` prüft nur die Prüfsummen und schreibt nichts |
| `FJF_REST` | Rückgabe: etwas wurde übersprungen |

Rückgabe `FALSE`: `LastError()` ist `RD_ERR_ABORT` (abgebrochen), ein anderes `RD_ERR_*` oder 100 bis 104 (Pfad zu lang,
Ordner in sich selbst, Name vorhanden, Name ungültig, Ordner gleichen Namens). Die Meldung hat der Benutzer dann schon
gesehen. `fertig` zählt die erledigten Einträge.

```c
FILEJOB a;
a.groesse = sizeof a; a.art = FJ_TRASH; a.flags = FJF_FRAGE; a.ordner = "C:\\TEXTE\\"; a.namen = "ALT.TXT\0BRIEFE\0"; a.ziel[0] = 0;
if (FileJob(hwnd, &a)) neu_lesen();
```

## Eigenschaften und Suchen
Beides macht `src/ctl/RDEIGEN.C` (`RDEIGEN.MOD`, Netzdiskette), geladen nur für den Dialog. Schreibtisch und Dateimanager
benutzen dieselben Fenster.

- `FJ_PROPS`: Name, Ort, Typ mit Programm zum Öffnen, Größe oder Inhalt (Dateien, Ordner, Bytes; Esc bricht das Zählen ab,
  dann steht `>` davor), Datum, Attribute, bei DOS-Programmen die Startart. Bei mehreren Einträgen ändern sich nur die
  Attribute, deren Haken jemand umgestellt hat. `fertig` zählt die geänderten Einträge.
- `FJ_FIND`: Muster wie `*.TXT` oder `RD?.EXE`; ein Wort ohne `*`, `?` und Punkt passt irgendwo im Namen. Höchstens 1000
  Treffer, die Liste braucht `RDLISTE.MOD`. Esc bricht ab und zeigt, was bis dahin gefunden ist.

## ZIP
Macht `src/ctl/RDPACK.C` (`RDPACK.MOD`) mit dem Kern aus `apps/zip` (Deflate, Inflate, CRC). Das Modul belegt 36 KB, dazu 36 KB
beim Entpacken und 71 KB beim Packen, nur für den Vorgang. Schreibtisch, Dateimanager und `RDZIP.EXE` benutzen es gemeinsam.

- Entpacken: beliebig viele Einträge, lange Namen werden 8.3, Datum und Zeit kommen aus dem Archiv. Vorhandenes fragt (Ja, Alle, Nein,
  Abbruch) und verschwindet erst nach vollständigem Entpacken mit richtiger Prüfsumme. `..` und Laufwerke im Archiv haben keine Wirkung.
- Packen: Fenster 8 KB. Was nicht kleiner wird, liegt ungepackt im Archiv. Beim Hinzufügen bleiben lange Namen und Zusatzfelder der
  alten Einträge erhalten, gleiche Namen werden ersetzt (der alte Inhalt bleibt als Lücke in der Datei). Das Inhaltsverzeichnis darf
  60000 Bytes groß sein. Abbruch löscht ein neues Archiv; ein vorhandenes behält, was schon fertig gepackt ist. Leere Ordner kommen nicht mit.
- Fehler zusätzlich zu `RD_ERR_*`: 110 Prüfsumme, 111 kein Archiv, 112 zu viele Einträge, 113 Pfad zu lang, 114 verschlüsselt oder
  unbekannte Packart.

Test: `test/datzip.sh`, `test/shellzip.sh`, `test/rdzip.sh`.

## Sicherheit
- Das Alte verschwindet erst, wenn das Neue vollständig da ist. Beim Ersetzen entsteht zuerst `NAME.$$$`.
  Der freie Name kommt von `FileBeside`: eine fremde Datei `NAME.$$$` bleibt.
- Ein Lesefehler ist ein Fehler, kein Dateiende: Länge und `LastError` werden geprüft, auch beim Packen.
- Dieselbe Datei unter zwei Namen (Laufwerk A: und B: ohne Diskettenwechsel, SUBST) wird erkannt und nicht verschoben. Einen Ordner,
  der über SUBST in sich selbst liegt, erkennt RD2 nicht.
- Gerätenamen (`AUX`, `NUL`, `PRN`, `CON`, `COM1` ...) im Archiv werden mit `_` davor ausgepackt.
- Endet RD2 während eines Vorgangs, bricht der Vorgang ab.
- Halbe Kopien werden gelöscht, beim Verschieben bleibt die Quelle dann stehen. Kopien behalten Datum und Attribute.
- Startdateien, Dateien mit Attribut System und der RD2-Ordner fragen immer noch einmal nach, Nein ist vorgewählt.
- Es läuft je Modul immer nur ein Vorgang, ein zweites Programm wartet.

## Müll
`X:\PAPIERK\Name` und je Eintrag eine Zeile `Name|alter Pfad` in `X:\PAPIERK\PAPIERK.LST`, nur auf Festplatten. DOS kann
einen Ordner nicht in einen anderen Ordner umbenennen: RD2 legt ihn im Müll neu an und hängt die Dateien einzeln um. Bricht
das ab, steht der Eintrag schon in der Liste, und Wiederherstellen fügt beide Teile zusammen.

## Nachricht RD2_DATEIEN
Nach jedem Vorgang bekommen alle anderen Programme `MsgRegister(FJ_MELDUNG)`, `p1` = die zwei betroffenen Laufwerksbuchstaben.
Sie kommt ohne Fenster an, also in der Schleife mit `GetMessage` vor `DispatchMessage` prüfen.

Test: `test/eigensch.sh`, `test/suchen.sh`, `test/dateiplus.sh`, `test/kopie.sh` (29 Vorgänge mit 512 KB), `test/kopabbr.sh` (Esc), `test/sysdatei.sh`, `test/papierk.sh`.
