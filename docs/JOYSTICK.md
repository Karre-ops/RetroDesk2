# Joystick in RD2 (JOYSTICK.EXE, JoyRead, JoyReadEx)

Stand 16.12.2026. Joysticks am Gameport (15-polig, Adresse 201h). USB-Joysticks gehen nicht.

> **SideWinder: experimentell.** Das digitale Protokoll ist gegen nachgebildete Joysticks geprüft (`test/joy/joy_kern.c`),
> am echten Gerät noch nicht.

| Joystick | Was geht |
|---|---|
| analog, zwei Achsen | zwei Stück (A und B) mit je zwei Tasten, ab 8088 |
| analog, vier Achsen | Ruder, Schub, vier Tasten: „vier Achsen und Tasten“ ankreuzen |
| Microsoft SideWinder 3D Pro, Precision Pro | digital: x, y, Drehgriff, Schub, Rundblick, neun Tasten, ab schnellem 386 |
| SideWinder Force Feedback Pro | wie Precision Pro, ohne Kräfte |

## Benutzen

**Optionen → Eingabe → „Joystick…“** zeigt, welcher Joystick erkannt wurde, dazu Lage, Regler und Tasten.

- **Kalibrieren** (nur analog): Knüppel loslassen, Weiter, in alle Richtungen bis zum Anschlag bewegen, Weiter. Die Werte
  stehen in `RD2.INI` unter `[Joystick]` und gelten für alle RD2-Programme. SideWinder kalibrieren sich selbst.
- **Protokoll** schreibt `JOYSTICK.TXT` in den RD2-Ordner. Wenn ein Joystick nicht oder falsch erkannt wird, bitte diese Datei
  mitschicken: Sie enthält die Erkennung, die Datenpakete und eine Aufnahme des Gameports.

## Test am echten Gerät (offen)

Gesucht: SideWinder 3D Pro oder Precision Pro an einem Rechner ab 486 mit Gameport.

1. Branch `Dateimanager` bauen (siehe README) und RD2 von dem damit erzeugten Diskettensatz installieren oder aktualisieren.
   Nur `JOYSTICK.EXE` zu kopieren reicht nicht, es braucht den neuen Kern (ab API 2.5). `JOYSTICK.EXE` liegt auf der Netzdiskette.
2. Joystick an den Gameport stecken, **Optionen → Eingabe → „Joystick…“** öffnen.
3. Steht oben das richtige Modell?
4. Alles einmal bewegen: Knüppel, Drehgriff, Schub, Rundblick und jede Taste. Laufen Ruder und Schub in die richtige
   Richtung? Passen Rundblick und Tastennummern?
5. **„Protokoll“** drücken und `JOYSTICK.TXT` aus dem RD2-Ordner schicken, auch wenn alles klappt. Bitte Rechner und
   Soundkarte (Gameport) dazuschreiben.

Stand der Prüfung:

- SideWinder nur gegen Nachbildungen geprüft (64 Prüfungen). Nachbildung und Treiber folgen beide dem Linux-Treiber, ein
  gemeinsamer Denkfehler fiele dort nicht auf.
- Analog in DOSBox geprüft, dort steht der Knüppel immer in der Mitte.
- Der volle Testlauf (`test/voll.sh`) folgt nach dem Test am Gerät; erst danach soll der Branch nach `main`.
- Seit 18.12.2026 im Branch `Dateimanager` (API 2.6). Die Netzdiskette ist damit voll (0 Bytes frei).

## Grenzen

- Der SideWinder schickt seine Daten im Takt weniger Mikrosekunden. Rechner, die den Gameport nicht alle 3,5 µs abfragen
  können, lesen ihn nur analog; der 3D Pro wird dort auch nicht umgeschaltet.
- Während eines Pakets sind die Interrupts gesperrt (rund 1 ms, bei der Suche bis zu 6 ms).
- DOS-Programme lesen den Gameport selbst. Ob der 3D Pro nach RD2 dort wieder analog arbeitet, ist nicht geprüft; notfalls
  kurz abziehen.
- Während ein Klang über Lautsprecher oder Covox läuft, ist der Zeitgeber umgestellt. RD2 misst dann nicht, sondern liefert die
  letzte Lage mit frischen Tasten; Kalibrieren meldet „belegt“.

## Technik

`sdk/JOY.C` läuft in jedem Programm, das es benutzt (RD2.LIB); für RD2/32 trägt `RD32.MOD` die Funktionen in die API-Tabelle ein.
Ablauf, Zeiten und Paketaufbau folgen `drivers/input/joystick/sidewinder.c` aus dem Linux-Kern (Vojtech Pavlik, GPL 2 oder
später). Test: `test/joystick.sh`.
