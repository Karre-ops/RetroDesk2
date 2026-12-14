#!/bin/bash
# bootimg.sh - gibt den Pfad des FreeDOS-Startabbilds fuer die Tests aus. Das Abbild liegt nicht im Repo (.gitignore),
# fehlt also in jedem frischen Klon und Worktree. Suchreihenfolge: test/qemu/boot.img, $RD2_BOOTIMG (absoluter Pfad),
# ~/retrodesk-assets/boot.img. Ohne Treffer: Meldung auf stderr, Rueckgabe 1. Bezugsquelle: README, "Bauen und testen".
cd "$(dirname "$0")/.."
for f in test/qemu/boot.img "$RD2_BOOTIMG" "$HOME/retrodesk-assets/boot.img"; do
  [ -n "$f" ] && [ -f "$f" ] && { echo "$f"; exit 0; }
done
cat >&2 <<TXT
FEHLER: FreeDOS-Startabbild boot.img nicht gefunden. Gesucht:
  $PWD/test/qemu/boot.img
  \$RD2_BOOTIMG (${RD2_BOOTIMG:-nicht gesetzt})
  $HOME/retrodesk-assets/boot.img
Bezugsquelle: README.md, Abschnitt "Bauen und testen".
TXT
exit 1
