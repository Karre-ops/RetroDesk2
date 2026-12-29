# PLAN_SPEICHER: robuste Speicherverwaltung für RD2

Stand 24.12.2026. **Nur Plan, noch nichts davon ist umgesetzt.** Ziele (Karsten): wenig RAM funktioniert, viel RAM
wird genutzt, RD2 selbst hat immer genug, jedes gestartete Programm hat genug, und es ist geregelt, was bei Mangel
geschieht. Zahlen mit „Vorschlag“ oder „geschätzt“ sind nicht gemessen.

## 1. Heutiger Stand und Schwachstellen

| Stelle | Heute | Folge |
|---|---|---|
| Programmstart (`TASK.C`, `lade`) | rechnet nur Bild + `minalloc`; das Feld `kb` im RD2-Kopf (`rd2link.py --kb`) wird nicht ausgewertet | Programm startet und scheitert erst danach, wenn es Speicher anfordert |
| Modulaufruf (`MOD.C`, `mod_enter`) | Modul nicht nachladbar: `TaskKill(…, 0xFFFE)` | Programm endet ohne Rückfrage, Daten sind weg |
| Reserve (`MEM.C`, `mem_resv`) | nur so groß wie das größte verwerfbare Modul; `erreichbar()` zählt verstreute Lücken zusammen | Reserve kann rechnerisch da, aber zerstückelt und damit unbrauchbar sein |
| XMS (`MOD.C`, `mod_xinit`) | Modulablage nimmt bis 256 KB (`[System] XMS`), bei weniger freiem XMS alles | Auslagern und DOS-Programme bekommen den Rest oder nichts |
| 32 Bit (`src/rd32`) | holt DPMI-Speicher ohne Absprache mit dem Kern | Kern weiß nicht, wie viel erweiterter Speicher vergeben ist |
| Feste Tabellen | 200 Handles, 160 Blöcke, 32 Auslagerplätze, für alle Programme gemeinsam (Module seit 29.12.2026 nach Bedarf) | Ein Programm kann sie leeren; gemeldet wird `MEMERR_RAM`, obwohl RAM frei ist |

## 2. Regeln

1. **RD2-Reserve.** Ein zusammenhängender Bereich gehört nur RD2 (Module nachladen, Meldungen, Taskmanager), dazu
   einige Handles und Blöcke. Vorschlag: 26 KB auf 8088/286, 40 KB ab 386. Vor dem Umbau am größten Modul messen.
2. **Feste Zusage je Programm.** Beim Start wird Bild + Stapel + Mindestspeicher (`kb`) am Stück geprüft und reserviert.
   Passt es nicht, startet das Programm nicht. Was gestartet ist, hat seinen Mindestspeicher sicher.
3. **Mehr nur auf Nachfrage.** Alles über der Zusage kommt aus dem gemeinsamen Rest und darf fehlschlagen.
4. **Eine Kasse für XMS.** Nur der Kern vergibt erweiterten Speicher: Modulablage, Auslagern, DOS-Programme und
   32 Bit haben je Mindestanteil und Obergrenze.
5. **Grenzen je Programm** für Handles und Blöcke, damit ein Programm nicht die Tabellen aller leert. Eigener
   Fehlergrund statt `MEMERR_RAM`, wenn eine Tabelle voll ist.
6. **RD2 schließt nie selbst ein Programm**, um Platz zu schaffen.

## 3. Rechnerstufen

| Rechner | Verhalten |
|---|---|
| 512–640 KB, nur Diskette | Reserve klein, ein großes oder wenige kleine Programme; Module werden verworfen und von Diskette nachgeladen |
| 640 KB und Festplatte | zusätzlich Auslagern auf Platte |
| 1–4 MB | Module und kleine Auslagerungen im XMS |
| ab 4 MB | Auslagern zuerst ins XMS, 32-Bit-Programme mit Obergrenze |
| ab 16 MB | größere Anteile für 32 Bit; der DOS-Speicher bis 640 KB bleibt für 16-Bit-Programme der Engpass |

Die Anteile legt der Kern beim Start nach dem gefundenen Speicher fest; `RD2.INI` kann sie überschreiben.

## 4. Ablauf bei Mangel

1. **Still aufräumen:** Zwischenspeicher leeren, ungenutzte Module verwerfen, bewegliche Blöcke zusammenschieben, auslagern.
2. **Programme bitten:** neue Nachricht an alle Programme, entbehrlichen Speicher freizugeben. Wer sie nicht kennt, ignoriert sie.
3. **Beim Programmstart:** Dialog „Es fehlen … KB“ mit Liste der laufenden Programme: Schließen, Wiederholen, Abbrechen.
4. **Im Betrieb:** Die Anforderung schlägt mit Grund fehl (`LastError`, `MEMERR_…`), das Programm entscheidet.
5. **Beim Nachladen eines Moduls:** Das Programm wird angehalten statt beendet, RD2 fragt (Wiederholen, Programm
   beenden). Diese Meldung muss ohne nachzuladendes Modul und nur aus der Reserve gehen.

## 5. Auswirkungen auf vorhandene Programme

- Vorhandene Programme laufen ohne Änderung und ohne Neuübersetzen weiter: Dateiformat und API-Nummern bleiben.
- In ihrem Kopf steht `kb` = 0. Sie bekommen einen Standardwert als Mindestspeicher. **Vor dem Umbau** wird er an
  allen mitgelieferten Programmen gemessen, sonst starten manche unnötig nicht mehr.
- Neu ist möglich, dass der Start mit „Es fehlen … KB“ abgelehnt wird, statt dass das Programm später scheitert.
- Durch die Reserve ist für Programme etwas weniger frei als heute.
- 32-Bit-Programme bekommen eine Obergrenze. Wer blind allen Speicher nimmt, erhält weniger.
- Fehlt ein Modul beim Nachladen, hält das Programm an und kann weiterlaufen, statt beendet zu werden.
- DOS-Programme über RunDos bleiben unverändert.
- Nicht behoben wird: Programme, die `MemAlloc` nicht auf 0 prüfen, stürzen bei Mangel weiter ab.

## 6. Reihenfolge

1. **Schutz:** zusammenhängende Reserve, reservierte Tabellenplätze, Anhalten statt Beenden in `mod_enter`.
2. **Zusage und Dialog:** `kb` auswerten, Standardwert messen, „Es fehlen … KB“.
3. **XMS-Kasse:** Ablage, Auslagern, DOS-Programme und 32 Bit über eine Stelle.
4. **Nachricht und Anzeige:** Bitte um Freigabe, Speicher je Programm im Taskmanager.
5. **Tests** mit 512 KB, 640 KB, 1, 2, 4, 16 und 64 MB, dazu ein Testprogramm, das Speicher und Tabellen leert.

Jeder Schritt wird einzeln gebaut und getestet; nach jedem kann aufgehört werden.

## 7. Kosten und offene Punkte

- Residenter Speicher: geschätzt 1–2 KB mehr im Kern, nicht gemessen. Diskette 1 hat nur noch wenig Platz und
  ist die harte Grenze.
- **Zu klären:** ob und wie sich CWSDPMI auf einen Anteil begrenzen lässt; Größe der Reserve; Standardwert für `kb`.
- **Später:** Mit RD2V (`PLAN_V86.md`) verwaltet RD2 ab 386 den ganzen Speicher selbst. Regeln, Kopffeld, Nachricht
  und Dialog gelten dort weiter, die XMS-Kasse wird dann ersetzt.
