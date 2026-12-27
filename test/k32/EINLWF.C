/* Ein Diskettenlaufwerk (test/einlw.sh): FCB-Kopie von A: nach B:, rohes Schreiben auf A: bei offener Datei */
#include <dos.h>
#include <stdio.h>
#include <string.h>
#include <conio.h>
static union REGS r; static struct SREGS s; static char o[160]; static unsigned char fa[48], fb[48], dta[16384], sek[1024];
static void ps(const char *z) { while (*z) { while (!(inp(0x3FD) & 0x20)) ; outp(0x3F8, *z++); } }
static void okz(const char *t, int g, unsigned a, unsigned c) { sprintf(o, "%s%s (%x %x)\r\n", g ? "ok     " : "FEHLER ", t, a, c); ps(o); }
static unsigned c21(unsigned ax, unsigned bx, unsigned cx, const void *dx) { segread(&s); s.es = s.ds; r.x.ax = ax; r.x.bx = bx; r.x.cx = cx; r.x.dx = (unsigned)dx; intdosx(&r, &r, &s); return r.x.cflag ? r.x.ax : 0; }
static unsigned al(unsigned ah, void *p, unsigned cx) { c21(ah << 8, 0, cx, p); return r.h.al; }
static void __interrupt __far i24(union INTPACK q) { q.h.al = 3; }
static unsigned roh(int wr, unsigned sec) { void *p = sek; static unsigned fl;
  if (wr) __asm { push si
   push di
   push bp
   mov al,0
   mov cx,1
   mov dx,sec
   mov bx,p
   int 26h
   pop cx
   pop bp
   pop di
   pop si
   sbb cx,cx
   mov fl,cx } else __asm { push si
   push di
   push bp
   mov al,0
   mov cx,1
   mov dx,sec
   mov bx,p
   int 25h
   pop cx
   pop bp
   pop di
   pop si
   sbb cx,cx
   mov fl,cx }
  return fl; }
int main(void)
{
    unsigned a, c, n = 0, e, h; _dos_setvect(0x24, (void (__interrupt __far *)())i24); ps("\r\nEINLWF START\r\n"); c21(0x1A00, 0, 0, dta);
    fa[0] = 1; memcpy(fa + 1, "GROSS   DAT", 11); fb[0] = 2; memcpy(fb + 1, "FCB     DAT", 11);
    a = al(0x0F, fa, 0); c = al(0x16, fb, 0); okz("FCB auf A: und B: offen", !a && !c, a, c); *(unsigned *)(fa + 14) = *(unsigned *)(fb + 14) = 128;
    do { a = al(0x27, fa, 128); c = r.x.cx; n += c; if (c && al(0x28, fb, c)) { okz("28h", 0, n, c); break; } } while (!a);
    okz("gelesen", a == 3 || a == 1, a, n); a = al(0x10, fb, 0); c = al(0x10, fa, 0); okz("beide geschlossen", !a && !c, a, c);
    /* A: offene Datei, roh auf die Startdiskette geschrieben (FAT, Bootsektor unveraendert), dann B:, dann wieder A: */
    e = c21(0x3C00, 0, 0, "A:\\ROH.DAT"); h = r.x.ax; e |= c21(0x4000, h, 700, dta); e |= c21(0x6800, h, 0, 0); a = roh(0, 8); sek[300] ^= 0xFF; a |= roh(1, 8); okz("roh auf A:", !a && !e, a, e);
    e = c21(0x3C00, 0, 0, "B:\\DAZU.DAT"); c = r.x.ax; e |= c21(0x4000, c, 300, dta); e |= c21(0x3E00, c, 0, 0); okz("B: dazwischen", !e, e, 0);
    e = c21(0x4000, h, 700, dta); a = c21(0x3E00, h, 0, 0); okz("offene Datei auf A: ueberlebt", !e && !a, e, a); roh(0, 8); sek[300] ^= 0xFF; roh(1, 8);
    e = c21(0x4300, 0, 0, "A:\\GROSS.DAT"); ps("EINLWF ENDE\r\n"); return 0;
}
