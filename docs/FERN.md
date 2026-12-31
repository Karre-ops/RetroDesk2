# Fernsteuerung (28.12.2026)

`RDFERN.EXE` lauscht über `RDTCP` und nimmt von einem anderen Rechner Tasten, Maus, Dateien und Startbefehle an. Gegenstück ist `tools/rdfern.py`
(Python 3, nur Standardbibliothek, Raspberry Pi oder PC). Ein Bild überträgt es nicht, dafür ist die Videoaufnahme da. Es nutzt nur die Netz-API,
läuft also gleich mit Paketreiber, mit jedem Netztreiber von RD2 (`[Netz] Adapter=`) und auf dem DOS-freien Kern.

## Einschalten

**Voreinstellung aus.** Die Installation kopiert das Programm nur, sie schaltet nichts ein.

1. Netz einrichten (RD > Optionen, Netzwerk), damit eine Adresse da ist.
2. RD > Fernsteuerung. Beim ersten Mal öffnen sich die Einstellungen: Kennwort (8 bis 63 Zeichen), Gegenstelle, Port.
   **Die Gegenstelle eintragen**, wenn der bedienende Rechner eine feste Adresse hat: Bleibt sie leer, darf es jeder im Teilnetz versuchen und kann mit falschen Kennwörtern auch den Berechtigten aussperren (siehe Sicherheit).
3. „Bei jedem Start von RD2 einschalten“ setzt `An=1`. Ohne den Haken läuft es nur, bis RD2 oder das Fenster beendet wird, also auch nicht nach einem Neustart aus der Ferne.

```ini
[Fern]
An=1                 ; nur 1 startet es mit RD2; fehlt der Eintrag: aus
Port=7030            ; 1 bis 32767
Gegenstelle=         ; eine IP-Adresse; leer: nur das eigene Teilnetz; unlesbar: niemand
Kennwort=            ; darf von Hand eingetragen werden; RDFERN nimmt es beim Start heraus und schreibt den Schlüssel in RDFERN.KEY. Unter 8 Zeichen: weg und gemeldet
```

Der Schlüssel aus dem Kennwort steht in `RDFERN.KEY` (32 Bytes) im RD2-Ordner. Die Fernsteuerung gibt diese Datei nicht heraus und nimmt sie nicht an.

Das Fenster zeigt Adresse und Port, wer darf, wer verbunden ist („FERNGESTEUERT von ...“) oder zuletzt war und die letzte Aktion. Das Menü Fern trennt die Verbindung oder beendet das Programm.
Beenden, Schließfeld und Alt+F4 fragen nach, solange es eingeschaltet ist; vorgewählt ist Nein. Sonst sperrte ein Alt+F4 zu viel aus der Ferne den Bediener aus.
Nach einem Netzabbruch lauscht es von selbst wieder.

`RDFERN.EXE` und `RDEIN.MOD` liegen auf der Diskette RD2 32 (dort ist Platz, die Netzdiskette ist voll) und werden ab 386 installiert. Sie laufen auch auf
kleineren Rechnern: beide Dateien von Hand in den RD2-Ordner kopieren. Fehlt `RDFERN.EXE`, zeigt das RD-Menü den Punkt nicht.

Läuft die Fernsteuerung schon, startet ein zweiter Aufruf aus dem RD-Menü nichts Neues, sondern holt das vorhandene Fenster nach vorn.

## Bedienen

```
export RDFERN_RECHNER=ADRESSE[:PORT] RDFERN_KENNWORTDATEI=~/.rdfern      # Datei mit dem Kennwort in der ersten Zeile, chmod 600
tools/rdfern.py info
tools/rdfern.py taste alt+leer u                       # RD-Menü, Uhr
tools/rdfern.py text 'Hallo\n'
tools/rdfern.py klick 30 56 ; tools/rdfern.py doppelklick 36 115 ; tools/rdfern.py ziehen 400 367 200 167 ; tools/rdfern.py rad 300 220 3
tools/rdfern.py senden out/SHELL.EXE 'C:\RD2\SHELL.EXE' ; tools/rdfern.py holen 'C:\RD2\RD2DBG.TXT' ; tools/rdfern.py liste 'C:\RD2'
tools/rdfern.py start 'C:\RD2\PROG\RDEDIT.EXE' 'C:\AUTOEXEC.BAT'
tools/rdfern.py neustart-rechner && tools/rdfern.py bereit 120
```

`rdfern.py --hilfe` nennt alle Befehle. Rückgabe: 0 gut, 1 RD2 meldet einen Fehler, 2 Aufruf falsch, 3 keine Verbindung oder Zeit abgelaufen, 4 Anmeldung abgelehnt, 5 gesperrt.
`folge` liest Befehle zeilenweise, hält eine Verbindung offen und antwortet je Befehl mit `ok` oder `FEHLER ...`. Das Kennwort steht nie auf der Befehlszeile, dort sähen es andere Benutzer.

- **Tasten** zählen wie auf der deutschen Tastatur (Alt+Buchstabe erkennt RD2 am Scancode). Zwischen einzelnen Tasten liegen 0,2 s, bei `text` 25 ms.
- **DOS-Programme** (`start` mit COM, BAT, DOS-EXE) laufen wie aus der Shell im eigenen Ordner. RD2 ist so lange ausgelagert, das Netz steht: **solange kommen weder
  Tasten noch Maus an**, und die Antwort mit dem Rückgabewert folgt erst danach. Ein DOS-Programm, das auf eine Taste wartet, muss man am Rechner bedienen. Also nur
  Programme starten, die von selbst enden (`rdfern.py` gibt nach 600 s auf, `--warte SEKUNDEN` ändert das; RDFERN ist nach dem Programm von selbst wieder da); für Programme mit Eingaben eine BAT mit umgelenkter Eingabe nehmen. `--voll` beendet RD2 für das Programm (Startart Voll) und startet es danach neu.
- **Dateien** laufen erst in eine Zwischendatei neben dem Ziel (`FileBeside`, `.$$$`) und ersetzen das Ziel mit `FileReplace`, wenn Länge, CRC-32 und SHA-256 stimmen. `senden --schnell` lässt SHA-256 weg: sie bremst
  (in QEMU 88 statt 460 KB/s; auf einem 8088 geschätzt nur 1 bis 2 KB/s). Reißt die
  Verbindung ab, wird die Zwischendatei gelöscht und die alte Datei bleibt. Nur wenn der Rechner selbst mitten im Schreiben ausgeht, bleibt eine `.$$$` liegen.
- **RD2-Dateien im laufenden Betrieb ersetzen:** RD2 lädt Module bei Bedarf nach. Nach dem letzten `senden` sofort `neustart-rd2` oder `neustart-rechner`.
- **Niemand am Rechner:** Pfade, die dort eine Handlung brauchten, lehnt RDFERN ab, statt zu warten: Geräte (CON, COM1, NUL, auch mit Endung) mit 106h, B: im einzigen Laufwerk A: und ein leeres Laufwerk mit einem Fehler (`DiskAsk`). Auch RD2-Programme, die `start` startet, fragen nie nach einer Diskette, sondern bekommen den Fehler. Für Programme, die per Maus oder Taste aus der Shell gestartet werden, gilt das nicht.
- **Neustart:** `neustart-rd2` beendet alle Programme und startet RD2 mit derselben Befehlszeile. `neustart-rechner` beendet RD2 geordnet, schreibt die Puffer, meldet USB ab
  und startet warm. Nach der Bestätigung nimmt RDFERN keine Verbindung mehr an, `bereit` wartet also auf das neu gestartete. Ungespeichertes geht ohne Rückfrage verloren. `beenden` führt zu DOS, danach geht aus der Ferne nichts mehr.
- **Wächter:** `wache SEKUNDEN` (10 bis 3600) vor allem, was hängen kann, wenn niemand am Rechner sitzt. Kommt so lange kein gültiger Befehl, startet der Zeitgeber-Interrupt den Rechner neu, auch wenn RD2 selbst steht.
  Jeder Befehl und jeder laufende Auftrag zählt von vorn, `wache 0` schaltet aus. Danach und nach jedem Neustart ist er aus. Der Neustart ist hart: Ungespeichertes ist weg; steckt DOS mitten in einem Zugriff, wartet er bis zu 30 s länger.
  Er hilft nicht, solange ein DOS-Programm läuft (RD2 ist dann ausgelagert), bei gesperrten Interrupts und bei einem Absturz, der den Zeitgeber mitreißt. Damit der Rechner danach wieder erreichbar ist: `An=1`, A: leer, RD2 startet von selbst.
- **Vollbildprogramme** (eigener Maus-Handler, eigene Tastaturabfrage): Tasten über `KeyState` erreicht `halten` (höchstens 8 zugleich). Programme, die Port 60h selbst lesen, sehen nichts.

## Sicherheit

- Aus, solange niemand es einschaltet; ohne Kennwort lauscht es nicht und lädt nicht einmal das Netz.
- Nur eine Verbindung. Weitere, fremde Adressen und Anmeldungen, die länger als 15 s dauern, trennt es sofort bzw. danach. Ohne Befehl endet eine Verbindung nach 60 s.
- Das Kennwort geht nie über die Leitung (Aufforderung und Antwort mit HMAC-SHA-256, beide Seiten weisen sich aus). Jeder Befehl trägt eine Prüfsumme mit Sitzungsschlüssel
  und Zähler, lässt sich also nicht einschleusen oder wiederholen. Für die Datenblöcke von `senden` gilt das über die SHA-256 im Befehl SENDEN; mit `--schnell` schützt nur CRC-32, also nicht vor Absicht.
- Drei Fehlversuche sperren alle Anmeldungen für 60 s, danach jedes Mal doppelt so lange bis 32 Minuten. Die Sperre steht im Speicher, ein Neustart von RD2 hebt sie auf.
  Sie gilt für alle Adressen: **Ohne Gegenstelle kann jeder im Teilnetz den Berechtigten aussperren** oder den einzigen Platz belegen. Mit eingetragener Gegenstelle werden Fremde vorher abgewiesen.
- Trennt die Verbindung, werden gehaltene Tasten und Maustasten losgelassen.
- `start` lehnt FORMAT, FDISK, RDFORMAT und RDFDISK ab, auch in den Parametern (als eigenes Wort, `C:\INFORMAT` geht).

**Grenzen, ehrlich:** Der Inhalt ist **nicht verschlüsselt**. Wer im Netz mithört, sieht getippten Text und Dateien und kann ein schwaches Kennwort durch Probieren finden: ein langes wählen.
Antworten von RD2 (auch der Inhalt bei `holen`) tragen nur CRC-32: Wer die Leitung in der Hand hat, kann sie fälschen. `RDFERN.KEY` ist so gut wie das Kennwort: nicht kopieren, `Kennwort=` nie mit `senden` übertragen. Wer angemeldet ist, bedient den Rechner wie jemand davor, kann mit Tasten und Maus also auch RDFORMAT aufrufen; die Sperre bei
`start` verhindert Versehen, keinen Vorsatz. Nur im eigenen Netz benutzen, den Port nie ins Internet weiterleiten.

## Protokoll (Fassung 1)

TCP, eine Anfrage nach der anderen, Zahlen mit dem Niederbyte zuerst, Texte CP437 mit 0 am Ende, Pfade bis 79 Zeichen.

| Feld | Bytes | |
|---|---|---|
| Kennung | 2 | `RF` |
| Art | 1 | Befehl oder Antwort |
| Folge | 1 | zählt der Client hoch, die Antwort wiederholt sie |
| Länge | 2 | Daten, höchstens 1024, mit Prüfsumme der Befehle 1032 |
| Daten | n | |
| CRC-32 | 4 | über alles davor (wie ZIP) |

**Anmeldung.** `K = SHA256("RD2-FERN:" + Kennwort)`.

1. RD2: `HALLO` 81h: Fassung (1), gesperrt (1), Sekunden (2), `ns` (16 zufällige Bytes)
2. Client: `ANMELD` 01h: `nc` (16), `HMAC(K, "C" + ns + nc)` (32)
3. RD2: `OK` mit `HMAC(K, "S" + ns + nc)`, sonst `FEHLER` 102h und Ende. Sitzungsschlüssel `S = HMAC(K, "K" + ns + nc)`

Danach hängt an den Daten jedes Befehls außer `DATEN` die Prüfsumme `HMAC(S, "B" + Zähler (4) + Art + Daten)`, davon die ersten 8 Bytes. Der Zähler beginnt bei 0 und steigt je Befehl um 1.

| Art | Befehl | Daten | Antwort |
|---|---|---|---|
| 10h | INFO | | `OK` mit Zeilen `name=wert` |
| 11h | TASKS | | `OK`: je Task Nummer (2), KB (2), Merker (2), Name |
| 12h | EINGABE | Sätze zu 8 Bytes: Art, a, b, c wie `InputSend` (`IS_*`), 100 = a ms warten | `OK`, wenn alle gespielt sind |
| 13h | LISTE | Muster | `DATEN` je Eintrag Attribut (1), Zeit (2), Datum (2), Größe (4), Name; `ENDE` Zahl (4), 0 (4) |
| 14h | HOLEN | Pfad | `DATEN` ..., `ENDE` Größe (4), CRC-32 (4) |
| 15h | SENDEN | Größe (4), CRC-32 (4), Pfad, wahlweise SHA-256 der Datei (32) | `OK`, dann `DATEN` 16h ohne Antwort und `FERTIG` 17h: `OK` Größe, CRC-32 |
| 18h | ABBRUCH | | beendet SENDEN oder HOLEN, `OK` |
| 19h | LOESCHEN | Pfad | `OK` |
| 1Ah, 1Bh | ORDNER, ORDNERWEG | Pfad | `OK` |
| 1Ch | UMBENENNEN | alt, neu | `OK` |
| 1Dh | PRUEFEN | Pfad | `ENDE` Größe, CRC-32 |
| 1Eh | START | Merker (1, Bit 0 Voll), Programm, Parameter | `OK` Task (4), Rückgabe (4) |
| 1Fh | BEENDEN | 0 RD2 beenden, 1 RD2 neu starten, 2 Rechner neu starten | `OK`, dann geschieht es |
| 20h | TASKENDE | Tasknummer (2) | `OK` |
| 21h | NICHTS | | `OK`, Lebenszeichen |
| 22h | WACHE | Sekunden (2), 0 = aus | `OK`; ältere Fassungen `FEHLER` 101h |

Antworten: `HALLO` 81h, `OK` 82h, `FEHLER` 83h mit Nummer (2: `RD_ERR_*` oder 101h Befehl falsch, 102h Anmeldung, 103h gesperrt, 104h nicht erlaubt, 105h Prüfsumme, 106h Pfad),
`DATEN` 84h, `ENDE` 85h. Ein falscher Rahmen trennt die Verbindung.

## Eingaben: InputSend, SysReset, DiskAsk, NetPeer (API 2.8)

- `InputSend(art, a, b, c)` liegt in `RD2.LIB` (`sdk/EINGABE.C`) und lädt `RDEIN.MOD` beim ersten Aufruf; `InputSend(IS_ENDE, 0, 0, 0)` gibt es frei. Wer es nicht benutzt, zahlt keinen Speicher.
  Tasten schreibt es wie INT 09h in den Tastaturpuffer des BIOS, setzt dabei die Umschalttasten in 0040:0017 und lässt den Kern sofort lesen (`input_poll`). Mausereignisse gehen an den Handler,
  den RDGDI bei INT 33h angemeldet hat (Funktion 14h liest ihn, 4 setzt den Zeiger). Ab da ist der Weg derselbe wie bei echten Eingaben, auch in Menüs und Meldungsfenstern.
  Koordinaten außerhalb des Schirms landen am Rand. Ohne Maustreiber `RD_ERR_NOTSUP`; er muss Funktion 14h kennen (`RDMAUS.COM`, CuteMouse).
  **Eine Maus muss angesteckt sein:** `RDMAUS.COM` lädt sich nicht, wenn es beim Start keine findet, und dann geht auch die Maus aus der Ferne nicht.
- `SysReset()` schreibt offene Einstellungen und DOS-Puffer, meldet USB-Sticks ab und startet den Rechner neu. Vorher `ExitRD(0)` rufen und warten, bis die anderen Programme zu Ende sind.
- `SysAus()` macht dasselbe und schaltet den Rechner aus. `SysReset` und `SysAus` liegen seit dem 30.12.2026 in `RDENDE.MOD` (Systemdiskette, [SPEC.md](SPEC.md)), nicht mehr in `RDEIN.MOD`.
- `DiskAsk(FALSE)`: Der Kern fragt dieses Programm nie nach einer Diskette, der Aufruf liefert gleich `RD_ERR_NODISK`. Endet mit dem Programm.
- `NetPeer(s)` nennt die Adresse der Gegenstelle einer angenommenen Verbindung.

## Test

`test/fern.sh [isa k32 pkt ls xt zaeh fremd aus leer wache wache32]`: QEMU mit Festplattenabbild, bedient über `tools/rdfern.py`. `zaeh` prüft, was die Fernsteuerung lahmlegen könnte.
