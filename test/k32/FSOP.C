/* FSOP: fuehrt Dateibefehle aus A:\OPS.TXT aus, Ergebnis je Zeile auf COM1 (test/datei32.sh) */
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <conio.h>
static unsigned hd[16]; static unsigned char __far *buf; static union REGS r; static struct SREGS s;
static unsigned char dta[64];
static void ps(const char *z) { while (*z) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *z++); } }
static unsigned call(void) { intdosx(&r, &r, &s); return r.x.cflag ? r.x.ax : 0; }
static void ds(void) { segread(&s); s.es = s.ds; }
static char z[256], a[8][90]; static char out[300];
static int krit; static void __interrupt __far i24(union INTPACK q) { krit++; q.h.al = 3; }   /* 03h: Fehler melden */
int main(int argc, char **argv)
{
    FILE *f; int n, i; unsigned e; long nr = 0; unsigned char __far *alt;
    _dos_setvect(0x24, (void (__interrupt __far *)())i24); buf = (unsigned char __far *)_fmalloc(61000U); if (!buf) ps("\n@KEINSPEICHER\n");
    f = fopen(argc > 1 ? argv[1] : "A:\\OPS.TXT", "r"); if (!f) { ps("\n@KEINPLAN\n"); }
    setvbuf(f, 0, _IOFBF, 16384); ps("\n@START\n");
    while (f && fgets(z, sizeof z, f)) {
        nr++; memset(a, 0, sizeof a); n = sscanf(z, "%89s %89s %89s %89s %89s %89s", a[0], a[1], a[2], a[3], a[4], a[5]); if (n < 1) continue;
        ds(); e = 0; out[0] = 0; for (i = 1; i < 6; i++) { char *q = a[i]; for (; *q; q++) if (*q == '~') *q = ' '; else if (*q == '^') *q = '~'; }
        switch (a[0][0]) {
        case 'C': r.h.ah = 0x3C; r.x.dx = (unsigned)a[2]; r.x.cx = atoi(a[3]); if (!(e = call())) hd[atoi(a[1])] = r.x.ax; break;
        case 'c': r.h.ah = 0x5B; r.x.dx = (unsigned)a[2]; r.x.cx = atoi(a[3]); if (!(e = call())) hd[atoi(a[1])] = r.x.ax; break;
        case 'O': r.h.ah = 0x3D; r.h.al = atoi(a[3]); r.x.dx = (unsigned)a[2]; if (!(e = call())) hd[atoi(a[1])] = r.x.ax; break;
        case 'X': r.h.ah = 0x3E; r.x.bx = hd[atoi(a[1])]; e = call(); break;
        case 'W': { unsigned l = atol(a[2]), k, o = atoi(a[4]); unsigned char v = atoi(a[3]); alt = buf + o; for (k = 0; k < l; k++) alt[k] = v + k * 7 + (k >> 8);
            r.h.ah = 0x40; r.x.bx = hd[atoi(a[1])]; r.x.cx = l; r.x.dx = FP_OFF(alt); s.ds = FP_SEG(alt); e = call(); sprintf(out, "%u", e ? 0 : r.x.ax); break; }
        case 'R': { unsigned l = atol(a[2]), k, o = atoi(a[3]), c = 0; alt = buf + o;
            r.h.ah = 0x3F; r.x.bx = hd[atoi(a[1])]; r.x.cx = l; r.x.dx = FP_OFF(alt); s.ds = FP_SEG(alt); e = call(); l = e ? 0 : r.x.ax; for (k = 0; k < l; k++) c = (c << 1 | c >> 15) + alt[k]; sprintf(out, "%u %u", l, c); break; }
        case 'S': { long p = atol(a[3]); r.h.ah = 0x42; r.h.al = atoi(a[2]); r.x.bx = hd[atoi(a[1])]; r.x.cx = (unsigned)(p >> 16); r.x.dx = (unsigned)p; e = call(); sprintf(out, "%lu", (unsigned long)r.x.dx << 16 | r.x.ax); break; }
        case 'D': r.h.ah = 0x41; r.x.dx = (unsigned)a[1]; e = call(); break;
        case 'N': r.h.ah = 0x56; r.x.dx = (unsigned)a[1]; r.x.di = (unsigned)a[2]; e = call(); break;
        case 'M': r.h.ah = 0x39; r.x.dx = (unsigned)a[1]; e = call(); break;
        case 'K': r.h.ah = 0x3A; r.x.dx = (unsigned)a[1]; e = call(); break;
        case 'H': r.h.ah = 0x3B; r.x.dx = (unsigned)a[1]; e = call(); break;
        case 'L': r.h.ah = 0x0E; r.h.dl = a[1][0] - 'A'; call(); e = 0; break;
        case 'A': r.x.ax = 0x4301; r.x.dx = (unsigned)a[1]; r.x.cx = atoi(a[2]); e = call(); break;
        case 'G': r.x.ax = 0x4300; r.x.dx = (unsigned)a[1]; e = call(); sprintf(out, "%u", e ? 0 : r.x.cx); break;
        case 'J': r.x.ax = 0x5701; r.x.bx = hd[atoi(a[1])]; r.x.cx = atol(a[2]); r.x.dx = atol(a[3]); e = call(); break;
        case 'I': r.x.ax = 0x5700; r.x.bx = hd[atoi(a[1])]; e = call(); sprintf(out, "%u %u", r.x.cx, r.x.dx); break;
        case 'E': r.h.ah = 0x68; r.x.bx = hd[atoi(a[1])]; e = call(); break;
        case 'Z': r.h.ah = 0x0D; call(); e = 0; break;
        case 'Q': r.h.ah = 0x36; r.h.dl = a[1][0] - '@'; call(); e = r.x.ax == 0xFFFF; sprintf(out, "%lu %u %u", (unsigned long)r.x.bx * (e ? 0 : r.x.ax), r.x.dx, r.x.ax); break;
        case 'q': { static unsigned char x[48]; r.x.ax = 0x7303; r.x.dx = (unsigned)a[1]; r.x.di = (unsigned)x; r.x.cx = 44; e = call(); sprintf(out, "%lu %lu", *(unsigned long *)(x + 12), *(unsigned long *)(x + 16)); break; }
        case 'B': { unsigned long k = *(unsigned long __far *)MK_FP(0x40, 0x6C), w = atol(a[1]); while (*(volatile unsigned long __far *)MK_FP(0x40, 0x6C) - k < w) { r.x.ax = 0x1680; int86(0x2F, &r, &r); } break; }
        case 'F': case 'f': {   /* F Muster Attr: alle; f: gibt Namen aus und loescht beim Suchen jede zweite */
            unsigned long c = 0; unsigned k = 0, q; int laut = a[0][1] == 'l'; r.h.ah = 0x1A; r.x.dx = (unsigned)dta; call(); ds(); r.h.ah = 0x4E; r.x.cx = atoi(a[2]); r.x.dx = (unsigned)a[1]; e = call();
            while (!e && k < 65000U) { unsigned long h = 0; for (q = 30; dta[q]; q++) h = h * 33 + dta[q]; h = h * 33 + dta[21]; h = h * 33 + (dta[21] & 16 ? 0 : *(unsigned long *)(dta + 26)); c += h; k++;
                if (laut) { sprintf(out, "@- %s %x %lu\n", dta + 30, dta[21], *(unsigned long *)(dta + 26)); ps(out); }
                if (a[0][0] == 'f' && k & 1) { static char p[100]; strcpy(p, a[1]); strcpy(strrchr(p, '\\') + 1, (char *)dta + 30); r.h.ah = 0x41; r.x.dx = (unsigned)p; call(); ds(); }
                r.h.ah = 0x4F; e = call(); }
            sprintf(out, "%u %lu", k, c); break; }
        case 'V': { unsigned long k = *(unsigned long __far *)MK_FP(0x40, 0x6C); sprintf(out, "%lu", k); e = 0; break; }
        case '#': ps(z); break;
        case '!': outp(0xF4, 0); break;
        }
        { char t[40]; sprintf(t, "@%ld %c %u ", nr, a[0][0], e); ps(t); ps(out); ps("\n"); }
    }
    r.h.ah = 0x0D; call(); ps("@ENDE\n"); outp(0xF4, 0); for (;;) ;
}
