# Website

Diese Seite liegt unter `site/` und wird über GitHub Pages veröffentlicht
(Quelle: Branch `main`, Ordner `/site`). Erreichbar unter
https://karre-ops.github.io/RetroDesk2/

Die Installationsmedien werden nicht hier gepflegt, sondern beim Laden der Seite
live aus der GitHub-API geholt:

- `GET /repos/Karre-ops/RetroDesk2/releases` für alle Fassungen samt Dateien,
  Größen, Datum und Abrufzahlen
- `GET /repos/Karre-ops/RetroDesk2/commits/main` für den Stand von `main`
- `GET /repos/Karre-ops/RetroDesk2/compare/<neueste Fassung>...main` für den
  Abstand zwischen `main` und der neuesten stabilen Fassung

Ein neues Release erscheint damit ohne Änderung an dieser Seite. Die Antworten
werden im Browser zehn Minuten zwischengespeichert. Ohne Anmeldung erlaubt
GitHub 60 Abfragen pro Stunde und Adresse, das reicht für die paar Aufrufe je
Seitenaufruf.

Die Seite ist eine einzelne `index.html` ohne Bauwerkzeug und ohne
Abhängigkeiten außer den Schriften von Google Fonts.

## Änderungen

`index.html` bearbeiten und committen. GitHub Pages baut den Ordner `site/`
danach selbst neu.

## Gestaltung

Die Seite ist im RD2-Look gehalten: türkiser Schreibtisch (#00a8a8), weiße Fenster mit
schwarzem Rahmen, Menüleiste oben mit RD, DOS-Programme, RD2-Programme und Uhr,
Pixel-Symbole am linken Rand und ein Optionen-Fenster mit den sieben Bereichen
Anzeige, Klang, Eingabe, Geräte, Netzwerk, Programme und System. Schriften:
Silkscreen für Bedienelemente, Inter für Fließtext, IBM Plex Mono für Dateinamen.
