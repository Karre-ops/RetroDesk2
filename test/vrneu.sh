#!/bin/bash
# Ablage im unsichtbaren Bildspeicher (d_vrneu in GFX1.C und VGA16.C, 27.12.2026): zwei Bloecke duerfen sich nie ueberschneiden und nicht
# ueber das Ende der Ebene reichen, auch nicht, wenn einer genau am Ende liegt. Ohne Emulator: die Funktionen werden aus dem Quelltext geholt.
cd "$(dirname "$0")/.."
F=0
lauf() {   # $1 Name  $2 Quelle  $3 Kennzeichen  $4 Anfang  $5 Speichergroesse laut BIOS (0..3)  $6 letztes erlaubtes Byte
  { cat <<'C'
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef uint16_t WORD; typedef uint32_t DWORD; typedef uint8_t BYTE;
#define RDEXPORT
#define _fmemset memset
C
    printf '#define VRANF %s\n#define ROW(y) VRANF\n#define zbpr(h) VRANF\n#define H 0\n#define VSEG 0\n#define egamem() %s\nstatic WORD c_vo; static BYTE c_on;\n' $4 $5
    sed -n '/^#define NVS 8/,/^static void RDEXPORT d_vrfrei/p' $2 | sed '/^#if defined(HGC)/,/^#elif defined(EGAM)/c\#if defined(EGAM)' | sed 's/vs\[k\].off + vs\[k\].n/(WORD)(&)/g; s/< o + n/< (WORD)(o + n)/'   # int ist auf dem Zielrechner 16 Bit breit
    cat <<C
int main(void) {
    int w, h, k, i, j, f = 0; (void)c_on; (void)c_vo;
    for (w = 8; w <= 640; w += 8) for (h = 1; h <= 480; h++) for (k = 0; k < 8; k++) {
        vrinit(); if (k && !d_vrneu(8, k)) continue;
        while (d_vrneu(w, h)) ;
        for (i = 0; i < NVS; i++) if (vs[i].h) {
            if ((long)vs[i].off + vs[i].n - 1 > $6L || vs[i].off < VRANF) f++;
            for (j = 0; j < i; j++) if (vs[j].h && (long)vs[i].off < (long)vs[j].off + vs[j].n && (long)vs[j].off < (long)vs[i].off + vs[i].n) { if (!f) printf("       %d x %d, Block %d und %d: ab %u und %u, je %u Bytes\n", w, h, j, i, vs[j].off, vs[i].off, vs[i].n); f++; }
        }
    }
    printf("%s $1: %d Fehler\n", f ? "FEHLER" : "ok    ", f); return f != 0; }
C
  } > obj/vrneu.c
  gcc -w -D$3 ${7:+-D$7} -o obj/vrneu obj/vrneu.c && ./obj/vrneu || F=1
}
lauf "VGA mono" src/drv/GFX1.C VGAM 38400 3 65535
lauf "EGA mono" src/drv/GFX1.C EGAM 28000 3 65535
lauf "VGA 16 Farben" src/drv/VGA16.C VGA16 38400 3 65535 CLATCH
lauf "VGA 4 Farben" src/drv/VGA16.C VGA4 38400 3 65535
lauf "EGA 4 Farben, 256 KB" src/drv/VGA16.C EGA4 28000 3 65535
lauf "EGA 4 Farben, 128 KB" src/drv/VGA16.C EGA4 28000 1 32767
lauf "EGA 320x200, 256 KB" src/drv/VGA16.C EGA320 8000 3 65535
[ $F = 0 ] && echo "vrneu: alle ok"; exit $F
