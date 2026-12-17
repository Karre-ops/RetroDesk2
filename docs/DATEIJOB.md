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

`ordner` endet mit `\`. `namen` ist eine Liste `"A.TXT\0BILDER\0"` mit einer zusätzlichen 0 am Ende.

| `flags` | |
|---|---|
| `FJF_FRAGE` | Ziel bzw. Namen eingeben lassen (`ziel` ist die Vorgabe), vor dem Löschen fragen |
| `FJF_ALLE` | Vorhandenes ohne Frage ersetzen |
| `FJF_STILL` | keine Fragen und Meldungen; Vorhandenes und Systemdateien bleiben |
| `FJF_KOPIE` | Kopieren in denselben Ordner legt `BRIEF1.TXT` an, sonst geschieht nichts |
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

## Sicherheit
- Das Alte verschwindet erst, wenn das Neue vollständig da ist. Beim Ersetzen entsteht zuerst `NAME.$$$`.
- Halbe Kopien werden gelöscht, beim Verschieben bleibt die Quelle dann stehen. Kopien behalten Datum und Attribute.
- Startdateien, Dateien mit Attribut System und der RD2-Ordner fragen immer noch einmal nach, Nein ist vorgewählt.
- Es läuft immer nur ein Vorgang, ein zweites Programm wartet.

## Müll
`X:\PAPIERK\Name` und je Eintrag eine Zeile `Name|alter Pfad` in `X:\PAPIERK\PAPIERK.LST`, nur auf Festplatten. DOS kann
einen Ordner nicht in einen anderen Ordner umbenennen: RD2 legt ihn im Müll neu an und hängt die Dateien einzeln um. Bricht
das ab, steht der Eintrag schon in der Liste, und Wiederherstellen fügt beide Teile zusammen.

## Nachricht RD2_DATEIEN
Nach jedem Vorgang bekommen alle anderen Programme `MsgRegister(FJ_MELDUNG)`, `p1` = die zwei betroffenen Laufwerksbuchstaben.
Sie kommt ohne Fenster an, also in der Schleife mit `GetMessage` vor `DispatchMessage` prüfen.

Test: `test/eigensch.sh`, `test/suchen.sh`, `test/dateiplus.sh`, `test/kopie.sh` (29 Vorgänge mit 512 KB), `test/kopabbr.sh` (Esc), `test/sysdatei.sh`, `test/papierk.sh`.
