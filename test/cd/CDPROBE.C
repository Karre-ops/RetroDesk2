/* CDPROBE.C - prueft den ATAPI-Teil von RDCD.C und die Suche in CDDA.H gegen ein nachgebildetes Laufwerk (test/cdfehler.sh): Ports, BIOS-Takt und
 * Datenbloecke kommen von hier. Aufruf: CDPROBE NR; je Fall eine Zeile "FALL n: ..." auf COM1. Haengt der Treiber, bricht die Nachbildung ab. */
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include "RDCDT.C"                                 /* RDCD.C, Ports und Takt umgeleitet */
#include "CDDAT.H"
BYTE kopf[24], ende[2]; void ruf(BYTE nr) { (void)nr; } DWORD alt2f; void int2f(void) { }
static jmp_buf jb; static DWORD schritte, grenze = 40000000UL;
/* Uhr: mt = Stand, mje = Portzugriffe je Takt (0 = steht), mum = nach diesem Stand kommt 0 (Mitternacht) */
static WORD mt = 1000, mum = 0xFFFF; static DWORD mje = 2000, mz;
static void uhr_(void) { if (++schritte > grenze) longjmp(jb, 1); if (mje && ++mz >= mje) { mz = 0; mt = mt == mum ? 0 : mt + 1; } }
WORD m_takt(void) { uhr_(); return mt; }
/* vier Anschluesse; an 170h ein Laufwerk (Geraet 0) */
static struct { BYTE da, sel, ctl, s[2], cmd; } ka[4];   /* da: 0 niemand (FFh), 1 IDE, 2 fremde Karte */
static BYTE fremd[9]; static WORD schreib, sbef;    /* fremde Karte: Register (8 = Steuerung, 6 nur lesbar); Zahl der Schreibzugriffe, davon auf das Befehlsregister */
static WORD datp, datn, blk, dauer; static BYTE dat[4096]; static BYTE phase, rst, art, haengt_, tot;   /* phase 0 frei, 1 Paket, 2 Daten */
static DWORD fertig;                               /* Schritt, ab dem BSY faellt */
enum { NORMAL, STEHT, NULLBYTES, UNGERADE, ENDLOS };
static BYTE k_(WORD p, WORD *r) { static const WORD b[4] = { 0x1F0, 0x170, 0x1E8, 0x168 }; BYTE i; for (i = 0; i < 4; i++) { if (p >= b[i] && p < b[i] + 8) { *r = p - b[i]; return i; } if (p == b[i] + 0x206) { *r = 8; return i; } } return 0xFF; }
static BYTE status(BYTE k)
{
    BYTE d = (BYTE)(ka[k].sel >> 4 & 1);
    if (k != 1 || d) return ka[k].s[d];
    if (haengt_) return 0x80;
    if (fertig) { if (mt != (WORD)fertig) return 0x80; fertig = 0; }
    return (BYTE)(phase ? 0x58 : 0x50);
}
BYTE m_inp(WORD p)
{
    WORD r; BYTE k = k_(p, &r); uhr_();
    if (k == 0xFF || !ka[k].da) return 0xFF;
    if (ka[k].da == 2) return fremd[r];
    if (r >= 7) return status(k);
    if (r == 2) return (BYTE)(phase == 1 ? 1 : 2);
    if (r == 4) return (BYTE)blk; if (r == 5) return (BYTE)(blk >> 8); if (r == 6) return ka[k].sel;
    return 0;
}
void m_outp(WORD p, BYTE w)
{
    WORD r; BYTE k = k_(p, &r); uhr_();
    if (k == 0xFF) return;
    if (ka[k].da == 2) { schreib++; if (r == 7) sbef++; if (r != 6) fremd[r] = w; return; }
    if (r == 8) ka[k].ctl = w;
    if (r == 6) ka[k].sel = w;
    if (r == 7) { ka[k].cmd = w; if (k == 1 && w == 0xA0) phase = 1; if (k == 1 && w == 8) { rst++; if (!tot) haengt_ = 0; phase = 0; } if (k == 1 && w == 0xA1) { phase = 2; blk = 512; datp = 0; datn = 1; dat[0] = 0; dat[1] = 0x85; } }
}
static void block(void) { datp = 0; if (art == ENDLOS) return; if (!--datn) phase = 0; }
WORD m_inpw(WORD p) { WORD w; (void)p; uhr_(); w = *(WORD *)(dat + (datp & 4094)); datp += 2; if (datp >= blk) block(); return w; }
void m_insw(WORD p, void FAR *z, WORD n) { WORD FAR *q = z; while (n--) *q++ = m_inpw(p); }
void m_outsw(WORD p, void *q, WORD n)
{
    (void)p; (void)q; (void)n; uhr_();
    if (phase != 1) return;
    phase = 0; if (art == STEHT) { haengt_ = 1; return; }
    if (dauer) { WORD i; for (fertig = mt, i = dauer; i--; ) fertig = (WORD)fertig == mum ? 0 : (WORD)fertig + 1; fertig |= 0x10000UL; }
    phase = 2; datp = 0; datn = 1; blk = art == NULLBYTES ? 0 : art == UNGERADE ? 5 : 64;
}
static BYTE c[12], z[256];
static void anfang(BYTE a) { WORD i; memset(ka, 0, sizeof ka); ka[1].da = 1; ka[1].sel = 0xA0; ka[1].ctl = 8; art = a; phase = rst = haengt_ = tot = 0; dauer = 0; fertig = 0; schritte = 0; mje = 2000; mum = 0xFFFF; mt = 1000; io = 0x170; st = 0x376; sl = 0; for (i = 0; i < sizeof dat; i++) dat[i] = (BYTE)(i + 1); memset(z, 0xEE, sizeof z); c[0] = 0x28; schreib = 0; }
int main(int n, char **v)
{
    int f = n > 1 ? atoi(v[1]) : 0; BYTE r = 0xFF, r2 = 0;
    printf("FALL %d: ", f);
    if (setjmp(jb)) { printf("HAENGT\n"); return 1; }
    switch (f) {
    case 1: anfang(STEHT); mje = 0; r = paket(c, z, 64, 9); printf("Uhr steht: %u", r); break;
    case 2: anfang(STEHT); mje = 0; tot = 1; grenze = 400000000UL; r = bereit(); printf("Uhr steht, bereit: %u", r); break;
    case 3: anfang(NORMAL); mt = 0xAE; mum = 0xAF; dauer = 5; r = paket(c, z, 64, 36); printf("Mitternacht: %u %lu", r, da); break;
    case 4: anfang(NULLBYTES); r = paket(c, z, 64, 9); printf("null Bytes: %u, zurueckgesetzt %u", r, rst); break;
    case 5: anfang(UNGERADE); r = paket(c, z, 5, 9); printf("5 Bytes: %u %lu %02X %02X", r, da, z[4], z[5]); break;
    case 6: anfang(ENDLOS); r = paket(c, z, 64, 9); printf("endlose Daten: %u, dahinter %02X", r, z[64]); break;
    case 7: anfang(STEHT); r = paket(c, z, 64, 9); art = NORMAL; r2 = paket(c, z, 64, 9); printf("nach Zeitfehler: %u, zurueckgesetzt %u, naechster Befehl %u %lu", r, rst, r2, da); break;
    case 8: anfang(NORMAL); r = paket(c, z, 64, 9); printf("heil: %u %lu %02X %02X %02X", r, da, z[0], z[63], z[64]); break;
    case 9: anfang(NORMAL); ka[1].da = 0; ka[0].da = 1; ka[0].sel = 0xA0; ka[0].ctl = 8; ka[0].s[0] = 0x50; ka[0].s[1] = 0x80;   /* Festplatte, zweites Geraet belegt */
        r = suche(); printf("Suche, Geraet 1 belegt: %u, gewaehlt %02X, Steuerung %02X", r, ka[0].sel, ka[0].ctl); break;
    case 10: anfang(NORMAL); ka[1].da = 0; ka[0].da = 1; ka[0].sel = 0xA0; ka[0].ctl = 8; ka[0].s[0] = 0x50; ka[0].s[1] = 0x80;
        r = (BYTE)cd_da(); printf("CDDA, Geraet 1 belegt: %u, gewaehlt %02X, Steuerung %02X", r, ka[0].sel, ka[0].ctl); break;
    case 11: anfang(NORMAL); ka[1].da = 0; ka[2].da = 2; memset(fremd, 0, 9); fremd[7] = 0x10; fremd[8] = 0x20; r = suche(); printf("fremde Karte an 1E8h: %u, beschrieben %u", r, schreib);
        memset(fremd, 0, 9); schreib = sbef = 0; suche(); printf(", Befehle bei gleichem Status %u", sbef); break;
    case 12: anfang(NORMAL); r = suche(); r2 = (BYTE)cd_da(); printf("Suche: %u %03X %u, Steuerung %02X", r, io, r2, ka[1].ctl); break;
    case 13: anfang(NORMAL); ka[1].da = 0; ka[0].da = 1; ka[0].sel = 0xB0; ka[0].ctl = 8; ka[0].s[0] = ka[0].s[1] = 0x80; r = (BYTE)cd_da(); printf("CDDA, Anschluss belegt: %u, gewaehlt %02X, Steuerung %02X", r, ka[0].sel, ka[0].ctl); break;
    }
    printf("\n"); return 0;
}
