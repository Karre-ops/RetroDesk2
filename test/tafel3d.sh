#!/bin/bash
# 3D-Testtafel (apps/tafel3d, docs/S3.md, 22.12.2026): jedes Feld der Stufen 1 und 2 einmal im Chip (ViRGE) und einmal in Software.
# Braucht DOSBox-X ab 2026.12.01 (DBX=Pfad wie in s3d.sh), sonst ausgelassen. Verglichen wird mit Toleranz: Der Chip mischt echt, die
# Software rastert, deshalb zaehlt der Farbabstand nach 4x4-Mittelung. Die Felder sind auch gegen "leer" und gegen "Funktion ohne Wirkung" geprueft.
cd "$(dirname "$0")/.."; F=0; DBX=${DBX:-$HOME/emulatoren/dosbox-x-2026.12.01/dosbox-x.sh}
[ -x "$DBX" ] || { echo "tafel3d: ausgelassen, $DBX fehlt"; exit 0; }
pr() { if (eval "$2"); then echo "ok     $1"; else echo "FEHLER $1"; F=1; fi; }
lauf() {   # $1 Name  $2 Befehlszeile  $3 Beschleunigung  $4 Maschine  $5 = B: Bild
  R=$PWD/obj/taf/$1; rm -rf $R; mkdir -p $R/RD2 $R/f
  cp out/RD2.EXE out/*.MOD out/VGA16.DRV out/VGAM.DRV out/SPEAKER.DRV out/*.FNT out/TAFEL3D.EXE out/CWSDPMI.EXE $R/RD2/
  printf '[System]\r\nGrafik=VGA16\r\nProfil=KOMFORT\r\nBeschleunigung=%s\r\n' $3 > $R/RD2/RD2.INI
  printf '[dosbox]\nmachine=%s\nvmemsize=4\nmemsize=16\n[cpu]\ncore=normal\ncputype=486\ncycles=fixed 60000\n[mixer]\nnosound=true\n[sdl]\noutput=surface\n' $4 > $R/c.conf
  (cd $R/f; [ "$5" = B ] && export SDL_VIDEO_DUMMY_SAVE_FRAMES=1; SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $([ "$5" = B ] && echo 25 || echo 90) "$DBX" -fastlaunch -nomenu -nogui -conf $R/c.conf \
    -c "mount c $R" -c c: -c "cd \\RD2" -c "CWSDPMI.EXE -p" -c "RD2.EXE /D /NOMAUS TAFEL3D.EXE $2 > C:\\LOG.TXT" -c exit > $R/dosbox.txt 2>&1) 2>/dev/null
  tr -d '\r' < $R/LOG.TXT > $R/log.txt; [ "$5" = B ] && cp "$(ls $R/f/*.bmp | tail -1)" obj/taf/$1.bmp; rm -rf $R/f
}
gut() { grep -q "TAFEL3D: $2" obj/taf/$1/log.txt && grep -q 'TAFEL3D: bereit' obj/taf/$1/log.txt && grep -q 'Speicher vollstaendig zurueck' obj/taf/$1/log.txt; }
lauf ac AST 1 svga_s3virge;    pr "ViRGE: im Chip, Ende, Speicher zurueck" "gut ac Chip"
lauf ag AGST 1 svga_s3virge;   pr "ViRGE: 800x600 im Chip" "gut ag Chip"
lauf avx AST 1 svga_s3virgevx; pr "ViRGE/VX: im Chip" "gut avx Chip"
lauf as AST 0 svga_s3virge;    pr "Beschleunigung=0: Software" "gut as Software"
lauf demo A 1 svga_s3virge;   pr "Demo laeuft von selbst durch bis zur Uebersicht" "gut demo Chip"
lauf c ST 1 svga_s3virge B; lauf cvx ST 1 svga_s3virgevx B; lauf s ST 0 svga_s3virge B; lauf pc PS 1 svga_s3virge B; lauf ps PS 0 svga_s3virge B
python3 - <<'P' || F=1
import numpy as np, sys
from PIL import Image
L = lambda k: np.array(Image.open('obj/taf/%s.bmp' % k).convert('RGB')).astype(float)
N = 'Einfarbig Farbverlauf Tiefe Textur Durchsichtig Nebel Perspektive Glaettung Mip-Maps Loch-Textur Wiederholen Linien'.split(); bad = 0
def m(a): h, w = a.shape[0] // 4 * 4, a.shape[1] // 4 * 4; return a[:h, :w].reshape(h // 4, 4, w // 4, 4, 3).mean((1, 3))
def p(ok, t):
    global bad; bad |= not ok; print(('ok     ' if ok else 'FEHLER ') + t)
s = L('s'); f = lambda b, n: b[24 + n // 6 * 114:, 6 + n % 6 * 106:][:76, :96]
for k, name in (('c', 'ViRGE'), ('cvx', 'ViRGE/VX')):
    c = L(k)
    for n, t in enumerate(N):
        d = abs(m(f(c, n)) - m(f(s, n))).max(2); voll = f(c, n).std()
        p(d.mean() < 12 and voll > 15, '%s %s: Farbabstand %.1f, hoechstens %.0f' % (name, t, d.mean(), d.max()))
    g = f(c, 7); kante = lambda a: len(np.unique(a.reshape(-1, 3), axis=0))
    p(kante(g[10:66, 52:94]) > 3 * kante(g[10:66, 2:44]), '%s: Glaettung wirkt (%d statt %d Farben)' % (name, kante(g[10:66, 52:94]), kante(g[10:66, 2:44])))
    p(f(c, 8)[14:26, 40:56].std() < f(c, 6)[14:26, 40:56].std() / 2, '%s: Mip-Maps beruhigen die Ferne' % name)
a, b = L('pc'), L('ps'); d = abs(m(a) - m(b)).max(2); p(d.mean() < 6 and a.std() > 20, 'Retro-PC gross: Farbabstand %.1f' % d.mean())
sys.exit(bad)
P
[ $F = 0 ] && echo "tafel3d: alles ok"; exit $F
