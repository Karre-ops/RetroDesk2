/* DOS.C - DOS-Schicht des RD2-Kerns: INT 20h, 21h, 25h bis 27h, 2Fh, Programme, Speicherbloecke, CONFIG.SYS (docs/KERN32.md)
 * Alle Strukturen, die Programme lesen (PSP, JFT, MCB, Umgebung, InDOS), liegen wie bei DOS im unteren Speicher. */
#include "K.H"
u8 aktlw; int letztlw;
static u16 cur, wurzel, dtas, dtao, strat, retcode, lasterr; static u8 brk_, verify_;
static u16 jahr; static u8 monat, tag;
static char pfad[128], pfad2[128]; static u8 kopf[512];
u8 pause; static u8 conpend; static char zeile[256], vorige[256]; static u32 zl, zp; static int vorl;   /* angefangene Eingabezeile von CON; die Zeile davor und ihre Laenge */
#define PSP(s) ((u8 *)((u32)(u16)(s) << 4))
#define KRIT (*(u8 *)(INDOS - 1))
#define MB(s) PSP(s)

#define gross fat_gross
/* ---- Zeit ---- */
static u8 bcd(u8 v) { return (u8)((v >> 4) * 10 + (v & 15)); }
static u8 zubcd(u32 v) { return (u8)(v / 10 << 4 | v % 10); }
static u8 mtage(void) { static const u8 t[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return (u8)(monat == 2 && !(jahr & 3) && jahr != 2100 ? 29 : t[monat - 1]); }
static u32 ticks(void)
{
    FRAME r; fclr(&r); v86_int(0x1A, &r);
    if (AL(&r)) { if (++tag > mtage()) { tag = 1; if (++monat > 12) { monat = 1; jahr++; } } }
    return (u32)CX(&r) << 16 | DX(&r);
}
static u32 hsek(void) { u32 t = ticks(); t = t * 5 + t * 591 / 1200; return t > 8639999UL ? 8639999UL : t; }
u32 k_zeit(void) { u32 h; v86_fest++; h = hsek() / 100; v86_fest--; return h / 3600 << 11 | h / 60 % 60 << 5 | h % 60 / 2; }
u32 k_datum(void) { v86_fest++; ticks(); v86_fest--; return (u32)(jahr - 1980) << 9 | (u32)monat << 5 | tag; }
static u8 wtag(void) { static const u8 t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 }; u32 y = jahr - (monat < 3); return (u8)((y + y / 4 - y / 100 + y / 400 + t[monat - 1] + tag) % 7); }
static void uhr_init(void)
{
    FRAME r; int i; u32 t; jahr = 1980; monat = tag = 1;
    for (i = 0; i < 4; i++) {                     /* waehrend sich die Uhr stellt, meldet das BIOS CF */
        fclr(&r); r.eax = 0x0400; v86_int(0x1A, &r); if (!(r.fl & F_CF)) break;
        for (t = D(0x46C); D(0x46C) == t; ) v86_wait();
    }
    if (!(r.fl & F_CF) && DH(&r)) { jahr = (u16)(bcd(CH(&r)) * 100 + bcd(CL(&r))); monat = bcd(DH(&r)); tag = bcd(DL(&r)); }
    if (jahr < 1900) jahr = (u16)(jahr % 100 + 1900); if (jahr < 1980) jahr += 100;   /* alte BIOS schalten das Jahrhundert nicht um */
    if (jahr > 2099 || monat < 1 || monat > 12 || tag < 1) { jahr = 1980; monat = tag = 1; }
}

/* ---- Speicherbloecke ---- */
#define MOBEN ((u8 *)(ki.conv << 10))
static u8 mkaputt[16];
static u8 *mnaechst(u8 *m) { u8 *n = m + ((u32)W(m + 3) + 1) * 16; if (m[0] == 'Z') return 0; return n < MOBEN ? n : mkaputt; }   /* fuehrt die Laenge hinaus, endet dort jede Suche */
static int msammeln(void)                         /* freie Nachbarn zusammenlegen; 7 = Kette zerstoert */
{
    u8 *m = MB(MCB0), *n;
    for (;;) {
        if (m[0] != 'M' && m[0] != 'Z') { kprintf("K32: Speicherkette zerstoert bei %x\n", (u32)m >> 4); return 7; }
        if (!(n = mnaechst(m))) { if (m + (W(m + 3) + 1UL) * 16 <= MOBEN) return 0; m = mkaputt; continue; }
        if (!W(m + 1) && (n[0] == 'M' || n[0] == 'Z') && !W(n + 1) && n + (W(n + 3) + 1UL) * 16 <= MOBEN) { m[0] = n[0]; W(m + 3) += W(n + 3) + 1; continue; }
        m = n;
    }
}
static int mhol(u16 n, u16 eig, u16 *seg, u16 *gr)
{
    u8 *m, *w = 0; u16 g = 0; int s = strat & 3;
    if (msammeln()) return 7;
    for (m = MB(MCB0); m; m = mnaechst(m)) if (!W(m + 1)) {
        if (W(m + 3) > g) g = W(m + 3);
        if (W(m + 3) >= n && (!w || s >= 2 || s == 1 && W(m + 3) < W(w + 3))) w = m;
    }
    if (gr) *gr = g;
    if (!w) return 8;
    if (W(w + 3) > n) {
        if (s >= 2) { u16 r = (u16)(W(w + 3) - n - 1); m = w + ((u32)r + 1) * 16; m[0] = w[0]; W(m + 3) = n; w[0] = 'M'; W(w + 3) = r; W(w + 1) = 0; w = m; }
        else { m = w + ((u32)n + 1) * 16; m[0] = w[0]; W(m + 1) = 0; W(m + 3) = (u16)(W(w + 3) - n - 1); w[0] = 'M'; W(w + 3) = n; }
    }
    W(w + 1) = eig; kset(w + 5, 0, 11); *seg = (u16)(((u32)w >> 4) + 1); return 0;
}
static u8 *mfind(u16 seg) { u8 *m; for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (((u32)m >> 4) + 1 == seg) return m; return 0; }
#define RESIDENT 'R'                               /* Byte 5 im Kopf: Block eines residenten Programms, setzt beenden() */
static int resident(u16 p) { u8 *m = mfind(p); return m && m[5] == RESIDENT && W(m + 1) == p; }
static int mgroesse(u16 seg, u16 n, u16 *gr)
{
    u8 *m = mfind(seg), *x; u32 ges; int e = msammeln();
    if (e) return e; if (!m) return 9;
    x = mnaechst(m); ges = W(m + 3); if (x && !W(x + 1)) ges += W(x + 3) + 1UL;
    if (ges > W(m + 3)) { m[0] = x[0]; W(m + 3) = (u16)ges; }
    if (n > ges) { *gr = (u16)ges; return 8; }    /* wie DOS: trotzdem auf das Moegliche vergroessert */
    if (ges > n) { x = m + ((u32)n + 1) * 16; x[0] = m[0]; W(x + 1) = 0; W(x + 3) = (u16)(ges - n - 1); m[0] = 'M'; W(m + 3) = n; }
    msammeln(); return 0;
}

/* ---- Konsole ---- */
static void caus(u8 c) { FRAME r; fclr(&r); r.eax = c; v86_int(0x29, &r); }
static void sagen(const char *s) { for (; *s; s++) { if (*s == '\n') caus('\r'); caus(*s); } }
static void tausgabe(u8 c)                         /* mit Tabulatoren: Spalte laut BIOS */
{
    u32 n; if (c != 9) { caus(c); return; } for (n = 8 - (*(u8 *)(0x450 + 2 * (*(u8 *)0x462 & 7)) & 7); n; n--) caus(' ');
}
/* Tastaturpuffer des BIOS: naechste Taste ansehen und wegnehmen, ohne Umweg ueber INT 16h, denn das geschieht vor jedem ausgegebenen Zeichen */
static int taste(u16 *t) { u32 k = W(0x41A); if (k == W(0x41C) || k > 0x3FE) return 0; *t = W(0x400 + k); return 1; }
static void tasteweg(void) { u16 a = W(0x480), e = W(0x482), k = (u16)(W(0x41A) + 2); if (!a || e <= a) { a = 0x1E; e = 0x3E; } W(0x41A) = k >= e ? a : k; }
static int strgpause(void)                        /* INT 1Bh kam: der Merker faellt, mit ihm das Wort 0, das dazu im Puffer steht */
{
    u16 t; if (!pause) return 0; pause = 0; if (taste(&t) && !t) tasteweg(); return 1;
}
static int strgc(void) { u16 t; if (strgpause()) return 1; if (!taste(&t) || (u8)t != 3) return 0; tasteweg(); return 1; }   /* Strg+C als naechste Taste oder Strg+Pause */
static int cda(void)
{
    FRAME r; for (;;) {
        if (conpend || pause) return 1; fclr(&r); r.eax = 0x0100; v86_int(0x16, &r); if (r.fl & F_ZF) return 0; if (AX(&r) || pause) return 1;
        fclr(&r); v86_int(0x16, &r);              /* Wort 0 ohne Merker: das Programm hat INT 1Bh selbst */
    }
}
static u8 cein(void)
{
    FRAME r; u8 c;
    if (conpend) { c = conpend; conpend = 0; return c; }
    while (!cda()) { fclr(&r); v86_int(0x28, &r); v86_wait(); }
    if (strgpause()) return 3; fclr(&r); v86_int(0x16, &r); c = AL(&r);
    if (!c) conpend = AH(&r); return c;
}
static void beenden(FRAME *f, u8 code, u8 art, u16 bleibt);
/* Strg+C: INT 23h laeuft nicht als Aufruf des Kerns, sondern auf dem Stapel des Programms: springt der Behandler heraus, bleibt nichts haengen. Mit
 * IRET geht es ueber S_23R zurueck und der Aufruf beginnt von vorn, mit RETF und CF endet das Programm. Der Aufrufer kehrt sofort mit -1 zurueck */
#define M23A 0x23CC                               /* Bit 1 ist 0: kein Flagwort */
#define M23B 0x32DD
static void abbruch(FRAME *f)
{
    u8 *m; zl = zp = 0; conpend = 0; sagen("^C\n");
    if (dpmi_psp() == cur && dpmi_irq(f, 0x23)) { f->cs = STUBS >> 4; f->eip = S_21 * 4; f->fl = F_VM | 0x3002; return; }   /* Behandler im Schutzmodus: danach beginnt der Aufruf von vorn */
    if (W(0x23 * 4 + 2) == STUBS >> 4) { beenden(f, 0, 1, 0); return; }   /* dort steht nur IRET */
    *(u16 *)&f->esp -= 28; m = LIN(f->ss, f->esp); W(m) = S_23R * 4; W(m + 2) = STUBS >> 4; W(m + 4) = F_IF | 0x3002; W(m + 6) = M23A; W(m + 8) = M23B;
    W(m + 10) = AX(f); W(m + 12) = BX(f); W(m + 14) = CX(f); W(m + 16) = DX(f); W(m + 18) = SI(f); W(m + 20) = DI(f); W(m + 22) = BP(f); W(m + 24) = (u16)f->ds; W(m + 26) = (u16)f->es;
    f->fl &= ~(u32)(F_IF | F_TF); f->eip = W(0x23 * 4); f->cs = W(0x23 * 4 + 2);
}
void dos_23(FRAME *f)
{
    u8 *m = LIN(f->ss, f->esp); int cf = 0; if (W(m) != M23A && W(m + 2) == M23A) { cf = (int)(f->fl & F_CF); *(u16 *)&f->esp += 2; m += 2; }   /* RETF: das Flagwort blieb liegen */
    if (W(m) != M23A || W(m + 2) != M23B) { dos_sturz(f, "Sprung in den Kern", 0); return; }
    AX(f) = W(m + 4); BX(f) = W(m + 6); CX(f) = W(m + 8); DX(f) = W(m + 10); SI(f) = W(m + 12); DI(f) = W(m + 14); BP(f) = W(m + 16); f->ds = W(m + 18); f->es = W(m + 20); *(u16 *)&f->esp += 22;
    if (cf) { beenden(f, 0, 1, 0); return; } f->cs = STUBS >> 4; f->eip = S_21 * 4; f->fl = F_VM | 0x3002;
}
/* Zeile lesen, max Zeichen ohne CR; -1 = abgebrochen. v: vorige Zeile mit vn Zeichen, aus ihr holen F1 und Pfeil rechts ein Zeichen, F3 den Rest, F2 bis
 * zum naechsten Zeichen; Entf und F4 uebergehen, F5 macht die Eingabe zur Vorlage, F6 ist Strg+Z. ein: aus einer umgeleiteten Eingabe, Echo auf Handle 1 */
static int reinhol(FRAME *f); static int raushaus(FRAME *f, u8 c);
static int zlesen(FRAME *f, char *b, int max, const char *v, int vn, int ein)
{
    static char vor[256]; int n = 0, k = 0, i, g, z, einf = 0; u32 s0 = *(u8 *)(0x450 + 2 * (*(u8 *)0x462 & 7)); u8 c;
    if (vn > 255) vn = 255; kcpy(vor, v, vn);
    for (;;) {
        if (ein) { i = reinhol(f); if (i < 0) return -1; if (i > 255) return n; c = (u8)i; if (c == 10) continue; } else c = cein();
        if (c == 3) { abbruch(f); return -1; }
        if (c == 13) return n;
        g = 0;                                    /* so viele Zeichen kommen aus der Vorlage */
        if (c == 0 && !ein) {
            c = cein(); if (c == 59 || c == 77) g = 1; else if (c == 61) g = 255; else if (c == 83) { if (k < vn) k++; } else if (c == 82) einf ^= 1;
            else if (c == 60 || c == 62) { u8 w = cein(); if (!w) { cein(); continue; } for (i = k + 1; i < vn && (u8)vor[i] != w; i++) ; if (i < vn) { if (c == 60) g = i - k; else k = i; } }
            else if (c == 63) { kcpy(vor, b, n); vn = n; caus('@'); sagen("\n"); n = k = 0; s0 = 0; }
            if (c == 64) c = 26; else if (c == 75) c = 8; else if (!g) continue; else { for (; g && k < vn && n < max; g--) { c = (u8)vor[k++]; b[n++] = (char)c; if (c < 32 && c != 9) { caus('^'); c += 64; } tausgabe(c); } continue; }
        }
        if (c == 8 || c == 27) {
            if (c == 27) k = 0; while (n) {       /* Breite des letzten Zeichens: Tabulator nach der Spalte, Steuerzeichen als ^X */
                for (i = 0, g = (int)s0; i < n; i++) { z = (u8)b[i] == 9 ? 8 - (g & 7) : (u8)b[i] < 32 ? 2 : 1; g += z; }
                n--; if (c == 8 && k) k--; while (z--) { if (ein) { raushaus(f, 8); raushaus(f, ' '); raushaus(f, 8); } else { caus(8); caus(' '); caus(8); } } if (c == 8) break;
            } continue;
        }
        if (n >= max) { caus(7); continue; } b[n++] = (char)c; if (!einf && k < vn) k++;
        if (c < 32 && c != 9) { if (ein) raushaus(f, '^'); else caus('^'); c += 64; } if (ein) raushaus(f, c); else tausgabe(c);
    }
}

/* Ein Diskettenlaufwerk, zwei Buchstaben: erst INT 2Fh AX=4A00h (CX = FFFFh: der Behandler hat selbst gefragt; mit BX = 5244h wie RD2 steht
 * in AX, ob der Benutzer bestaetigt (1) oder aufgibt (0), dann nie Text), sonst Text und Taste, an jeder Umleitung
 * vorbei. Kein INT 28h: das Dateisystem ist mitten in einem Aufruf. nochmal: 1 falsche, 2 dieselbe Diskette; 1 = aufgegeben (Esc), 2 = dieselbe benutzen */
int dos_lwfrage(int d, const char *text, int nochmal)
{
    static u8 selbst; FRAME r; u8 c; fclr(&r); r.eax = 0x4A00; r.edx = (u32)d << 8 | phantom; ++*(u8 *)INDOS; v86_int(0x2F, &r); --*(u8 *)INDOS;
    if (!nochmal) selbst = 0; if (CX(&r) == 0xFFFF && BX(&r) == 0x5244 && AX(&r) < 2) return !AX(&r); if (CX(&r) == 0xFFFF && ++selbst < 4) return 0;
    while (cda()) cein(); sagen("\n"); sagen(text); sagen(" in Laufwerk "); caus((u8)('A' + d)); sagen(nochmal == 2 ? ": einlegen, dann Taste (Esc: Abbruch, G: dieselbe) " : nochmal ? ": einlegen, dann Taste (Esc: Abbruch) " : ": einlegen, dann Taste druecken ");
    while (!cda()) v86_wait(); c = cein(); if (!c) cein(); sagen("\n"); return !nochmal ? 0 : c == 27 ? 1 : nochmal == 2 && gross(c) == 'G' ? 2 : 0;
}

/* ---- Netz- und CD-Laufwerke: INT 2Fh AH=11h an den, der den Laufwerkseintrag belegt hat (RDCD, MSCDEX, SHSUCDX) ---- */
static u8 nsft[MAXSFT][60];
#define CDS(d) ((u8 *)(CDSB + (d) * 88UL))
#define SDA ((u8 *)SDAB)
static int netzlw(int d) { return d >= 0 && d < 26 && (W(CDS(d) + 67) & 0xC000) == 0xC000; }
int lw_da(int d) { return drv_gibt(d) || netzlw(d); }
void lw_wurzel(int d) { drv[d].cwd[0] = 0; kcpy(CDS(d) + 2, "\\", 2); }   /* den aktuellen Ordner gibt es nicht mehr */
static int lwfrei(int d) { return d > 1 && d < MAXDRV && !drv_gibt(d) && !W(CDS(d) + 67); }
int lw_neu(int bios, int d)                       /* Laufwerk eines Treibers: gewuenschter Buchstabe, sonst der naechste freie; -1 = keiner */
{
    DRV *v; if (!lwfrei(d)) for (d = 2; d < MAXDRV && !lwfrei(d); d++) ;
    if (d >= MAXDRV) return -1;
    for (; ndrv <= d; ndrv++) { kset(&drv[ndrv], 0, sizeof(DRV)); drv[ndrv].bios = KEINLW; }
    v = &drv[d]; kset(v, 0, sizeof *v); v->bios = (u8)bios; v->frei = 0xFFFFFFFFUL; *(u8 *)(SYSV + 0x20) = (u8)ndrv;
    kcpy(CDS(d) + 1, ":\\", 3); W(CDS(d) + 67) = 0x4000; return d;
}
void lw_weg(int d)
{
    fat_neuedisk(drv[d].bios); drv[d].bios = KEINLW; W(CDS(d) + 67) = 0; if (aktlw == d) aktlw = (u8)bootdrv;
    while (ndrv > 2 && drv[ndrv - 1].bios == KEINLW) ndrv--; *(u8 *)(SYSV + 0x20) = (u8)ndrv;
}
static int netz(u8 fn, FRAME *r, const char *n1, const char *n2)   /* 0 oder DOS-Fehler */
{
    int d = -1; letztlw = -2;
    if (n1) { kcpy(SDA + 0x9E, n1, kslen(n1) + 1); d = n1[0] - 'A'; } if (n2) kcpy(SDA + 0x11E, n2, kslen(n2) + 1);
    if (d >= 0) { D(SDA + 0x282) = (u32)(CDSB >> 4) << 16 | d * 88; SDA[0x16] = (u8)d; }
    W(SDA + 0x10) = cur; r->eax = 0x1100 | fn; r->ds = SDAB >> 4; r->fl |= F_CF; v86_int(0x2F, r);
    return r->fl & F_CF ? AX(r) == (0x1100 | fn) || !AX(r) ? 1 : AX(r) : 0;
}
static int npfad(u8 fn, const char *z) { FRAME r; fclr(&r); return netz(fn, &r, z, 0); }
static int nauf(const char *z, SFT *s, u8 fn)   /* 16h oeffnen, 17h anlegen */
{
    FRAME r; u8 *q = (u8 *)NSFT; int e;
    kset(q, 0, 60); W(q) = 1; W(q + 2) = s->mode; SDA[0x24E] = s->mode; W(SDA + 0x2DD) = 1; W(SDA + 0x2E1) = s->mode; SDA[0x24D] = 0x16;
    fclr(&r); r.es = NSFT >> 4;
    if ((e = netz(fn, &r, z, 0)) != 0) return e;
    kcpy(nsft[s - sft], q, 60); s->art = 5; s->drv = (u8)(z[0] - 'A'); s->attr = q[4]; s->zeit = W(q + 13); s->datum = W(q + 15); s->size = D(q + 17); return 0;
}
static int ndatei(SFT *s, u8 fn, u8 *b, u32 *n)
{
    FRAME r; u8 *q = (u8 *)NSFT; int e;
    kcpy(q, nsft[s - sft], 60); D(q + 21) = s->pos; fclr(&r); r.es = NSFT >> 4; r.ecx = *n; D(SDA + 0x0C) = ((u32)b >> 4) << 16 | ((u32)b & 15);
    e = netz(fn, &r, 0, 0); s->pos = D(q + 21); s->size = D(q + 17); kcpy(nsft[s - sft], q, 60); *n = CX(&r); D(SDA + 0x0C) = (u32)dtas << 16 | dtao; return e;
}

static int nblock(SFT *s, u8 fn, u8 *b, u32 n, u32 *got)   /* lesen, schreiben. FCB-Aufrufe reichen bis 64 KB, in CX passt das nicht: 0 hiesse Dateiende und beim Schreiben abschneiden */
{
    u32 k, m; int e; *got = 0;
    do { k = m = n - *got > 0xFFFF ? 0x8000 : n - *got; if ((e = ndatei(s, fn, b + *got, &k)) != 0) { *got = 0; return e; } *got += k; } while (k == m && *got < n);
    return 0;
}

/* ---- Handles ---- */
static u8 *jft(u16 p) { u8 *z = PSP(p) + 0x34; return LIN(W(z + 2), W(z)); }
static u32 jn(u16 p)                              /* Eintraege der Handletabelle; 0, wenn der Zeiger nicht in einen belegten Block zeigt */
{
    u8 *z = PSP(p) + 0x32, *t = jft(p), *m; u32 n = W(z); if (t == PSP(p) + 0x18) return n > 20 ? 20 : n;
    for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (t > m + 15 && t < m + (W(m + 3) + 1UL) * 16) return W(m + 1) && t + n <= m + (W(m + 3) + 1UL) * 16 ? n : 0;
    return 0;
}
static SFT *hsft(u16 h) { u8 n; if (h >= jn(cur)) return 0; n = jft(cur)[h]; return n < MAXSFT && sft[n].ref ? &sft[n] : 0; }
static int hfrei(void) { u32 i, n = jn(cur); u8 *j = jft(cur); for (i = 0; i < n; i++) if (j[i] == 0xFF) return (int)i; return -1; }
static u16 sfteig[MAXSFT];                        /* wer die Datei geoeffnet hat */
static SFT *sfrei(void) { int i; for (i = 0; i < MAXSFT; i++) if (!sft[i].ref) { kset(&sft[i], 0, sizeof(SFT)); sfteig[i] = cur; return &sft[i]; } return 0; }
static int nurfrei;                               /* naechstes szu() schreibt nicht mehr */
static int szu(SFT *s)
{
    int e = 0;
    if (s->ref == 1 && s->art == 5) { u32 n = 0; e = ndatei(s, 6, 0, &n); }
    if (!s->art && !nurfrei) e = fat_close(s);    /* auch wenn noch ein Handle bleibt: residente Programme schliessen eine umgeleitete Ausgabe nie */
    if (s->ref == 1 && !s->art && drv[s->drv].offen) drv[s->drv].offen--;
    s->ref--; nurfrei = 0; return e;
}
static int hzu(u16 h) { SFT *s = hsft(h); if (!s) return 6; jft(cur)[h] = 0xFF; return szu(s); }
static int hzu3e(u16 h)                           /* 3Eh: bei einem Geraetefehler bleibt das Handle offen, bis INT 24h entschieden hat */
{
    SFT *s = hsft(h); int e;
    if (s && !s->art) { e = fat_close(s); if (e >= 19 && e <= 31) return e; nurfrei = 1; hzu(h); return e; }
    return hzu(h);
}
static int geraet(const char *n)                  /* Geraetename? Art, darueber die Nummer des Anschlusses; sonst 0. Eine Endung zaehlt nicht */
{
    static const char g[] = "CON NUL AUX COM1COM2COM3COM4PRN LPT1LPT2LPT3"; static const u8 a[] = { 1, 2, 3, 3, 0x13, 0x23, 0x33, 4, 4, 0x14, 0x24 };
    const char *p = n; u8 f[11]; int i;
    for (; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') n = p + 1;
    fat_fcb(n, f); if (!kcmp(f, "CLOCK$  ", 8)) return 2; if (kcmp(f + 4, "    ", 4)) return 0;
    for (i = 0; i < 11; i++) if (!kcmp(f, g + i * 4, 4)) return a[i];
    return 0;
}
static int npfad(u8 fn, const char *z);
static int gerpfad(const char *n)                 /* gibt es den Ordner, der vor dem Geraetenamen steht? 0 oder 3 */
{
    static char z[128], v[128]; u32 k = kslen(n), c; int e; while (k && n[k - 1] != '\\' && n[k - 1] != '/' && n[k - 1] != ':') k--;
    if (!k) return 0; if (k > 120) return 3; kcpy(z, n, k); if (z[k - 1] == ':') z[k++] = '.'; z[k] = 0;
    if (k == 5 && fat_gross(z[1]) == 'D' && fat_gross(z[2]) == 'E' && fat_gross(z[3]) == 'V') return 0;   /* \DEV\ geht wie bei DOS immer */
    if (fat_pfad(z, v)) return 3; if (netzlw(v[0] - 'A')) return v[3] && npfad(5, v) ? 3 : 0; e = fat_dir(v, &c); return e == 2 || e == 18 ? 3 : e;
}
static int name(FRAME *f, u16 seg, u16 off, char *z) { (void)f; return fat_pfad((char *)LIN(seg, off), z); }
static int wild(const char *p) { for (; *p; p++) if (*p == '*' || *p == '?') return 1; return 0; }
/* art: 0 oeffnen, 1 anlegen oder leeren, 2 nur anlegen; Handle nach AX */
static int oeffnen(FRAME *f, const char *roh, int art, u8 mode, u8 attr)
{
    SFT *s; int h = hfrei(), e, g;
    if (!*roh) return 2; if ((mode & 7) > 2) return 12;
    if (h < 0) return 4; if (!(s = sfrei())) return 4;
    s->mode = mode; g = geraet(roh);
    if (g) { if ((e = gerpfad(roh)) != 0) return e; s->art = (u8)(g & 15); s->port = (u8)(g >> 4); }
    else {
        if ((e = fat_pfad(roh, pfad)) != 0) return e; if (fat_strich) return 3;
        if (art && attr & 8 && !netzlw(pfad[0] - 'A')) {   /* Name des Datentraegers; das Handle dazu nimmt nur an */
            u8 n[11]; u32 i = kslen(pfad); if (i < 4) return 5; while (pfad[i - 1] != '\\') i--; fat_fcb(pfad + i, n); if ((e = fat_name(pfad[0] - 'A', n, 1)) != 0) return e == 80 && art == 1 ? 5 : e;
            s->art = 2; s->ref = 1; jft(cur)[h] = (u8)(s - sft); AX(f) = (u16)h; return 0;
        }
        if (wild(pfad)) return art ? 3 : 2;
        if (netzlw(pfad[0] - 'A')) { if ((e = nauf(pfad, s, (u8)(art ? 0x17 : 0x16))) != 0) return e; } else
        if ((e = art ? fat_neu(pfad, attr, s, art == 2) : fat_open(pfad, s)) != 0) return e;
    }
    s->ref = 1; jft(cur)[h] = (u8)(s - sft); AX(f) = (u16)h; return 0;
}
static int fread_(SFT *s, u8 *b, u32 n, u32 *g);
static int hlesen(FRAME *f, SFT *s, u8 *b, u32 n, u32 *got)
{
    u32 k = 0; int r;
    *got = 0; if ((s->mode & 3) == 1) return 5;
    if (!s->art) return fat_read(s, b, n, got);
    if (s->art == 5) return nblock(s, 8, b, n, got);
    if (s->art == 3) for (;;) {                   /* serieller Anschluss: auf das erste Zeichen warten, dann bis zum Zeilenende */
        FRAME r; if (k >= n) { *got = k; return 0; }
        fclr(&r); r.eax = 0x0300; r.edx = s->port; v86_int(0x14, &r);
        if (!(AH(&r) & 1)) { fclr(&r); r.eax = 0x0100; v86_int(0x16, &r); if (!(r.fl & F_ZF) && AL(&r) == 3) { cein(); abbruch(f); return -1; } v86_wait(); continue; }
        fclr(&r); r.eax = 0x0200; r.edx = s->port; v86_int(0x14, &r); if (AH(&r) & 0x80) continue;
        if (AL(&r) == 26 && !(s->attr & 0x20)) { *got = k; return 0; } b[k++] = AL(&r); if (AL(&r) == 13 && !(s->attr & 0x20)) { *got = k; return 0; }
    }
    if (s->art != 1) return 0;
    if (s->attr & 0x20) { while (k < n) { b[k++] = cein(); if (!cda()) break; } *got = k; return 0; }   /* roh */
    if (zp >= zl) { r = zlesen(f, zeile, 250, vorige, vorl, 0); if (r < 0) return -1; kcpy(vorige, zeile, r); vorl = r; zeile[r] = 13; zeile[r + 1] = 10; sagen("\n"); zl = r + 2; zp = 0; }
    while (k < n && zp < zl) b[k++] = zeile[zp++];
    *got = k; return 0;
}
static u32 druckab; static u8 gerfehl;            /* so viele Zeichen des Aufrufs hat der Drucker schon, falls INT 24h wiederholt; Geraet mit Fehler (Art, Anschluss) */
static int drucke(int port, u8 c)                 /* 1 = Fehler. Bit 5 (Papier) allein ist keiner; Bit 0 zaehlt nicht, wenn es der Anschluss selbst dauernd zeigt */
{
    FRAME r; u8 a; fclr(&r); r.eax = c; r.edx = port; v86_int(0x17, &r); a = AH(&r); if (!(a & 9)) return 0; if (a & 8) return 1;
    fclr(&r); r.eax = 0x0200; r.edx = port; v86_int(0x17, &r); return !(AH(&r) & 1) || !(a & 0xC0);
}
static int hschreiben(FRAME *f, SFT *s, const u8 *b, u32 n, u32 *got)
{
    u32 i; FRAME r;
    *got = 0; if (!(s->mode & 3)) return 5;
    if (!s->art) return fat_write(s, b, n, got);
    if (s->art == 5) return nblock(s, 9, (u8 *)b, n, got);
    i = 0; if (s->art == 4) { i = druckab; druckab = 0; }
    for (; i < n; i++) {
        if (s->art == 1) { if (s->attr & 0x20) { caus(b[i]); continue; } if (b[i] == 26) break; if (AH(f) != 6 && strgc()) { abbruch(f); return -1; } tausgabe(b[i]); }
        else if (s->art == 4) { if (drucke(s->port, b[i])) { druckab = i; gerfehl = (u8)(s->port << 4 | 4); return 28; } }
        else if (s->art == 3) { fclr(&r); r.eax = 0x0100 | b[i]; r.edx = s->port; v86_int(0x14, &r); }
    }
    *got = i; return 0;
}
static int raushaus(FRAME *f, u8 c) { SFT *s = hsft(1); u32 g; if (!s) { tausgabe(c); return 0; } return hschreiben(f, s, &c, 1, &g) < 0 ? -1 : 0; }   /* -1: mit Strg+C abgebrochen */
static int reinhol(FRAME *f)                      /* Zeichen von Handle 0; -1 abgebrochen, 26 + 256 Ende der Datei */
{
    SFT *s = hsft(0); u32 g = 0; u8 c = 26; if (!s || s->art == 1) return cein();
    if (!s->art || s->art == 5) fread_(s, &c, 1, &g); else if (hlesen(f, s, &c, 1, &g) < 0) return -1; return g ? c : 26 + 256;
}
static int reinda(void) { SFT *s = hsft(0); if (!s || s->art == 1) return cda(); return (!s->art || s->art == 5) && s->pos < s->size; }

/* ---- Programme ---- */
static void setzpsp(u16 p) { cur = p; W(SDA + 0x10) = p; }   /* beides liest mancher im DOS-Datenbereich */
static void setzdta(u16 s, u16 o) { dtas = s; dtao = o; D(SDA + 0x0C) = (u32)s << 16 | o; }
#define NEB 24
static EBENE eb[NEB];                             /* je Programm: auf welcher Kernebene es laeuft (0, oder tiefer, wenn es aus einem gespiegelten INT 21h kam) */
static struct { u16 psp, bleibt; u8 code, art; } ende_;   /* Programmende, das auf einen Treiber wartet */
/* Was ein Absturz beschaedigt haben kann, vor dem Start des Programms gesichert, je Programm eine Kernseite */
#define SUNTEN 0xE00                              /* Vektoren, BIOS-Daten, Einspruenge des Kerns */
typedef struct { u8 unten[SUNTEN], elt[256], psp[24], stap[24], name[8]; u16 eltern, ss, sp; u8 m1, m2; } BILD;
static u32 bild_[NEB]; static u16 davor[NEB]; static int sturzzahl; static u16 oben, sturz; static const char *sturzg; static u32 sturzcs, sturzip; static u8 sturzpm; u8 dos_raeumt;
static const char *haltg; static FRAME haltf;      /* zweiter Absturz beim Aufraeumen, mitten im Dateisystem: anhalten, sobald das fertig ist */
/* oben: zuletzt gestartetes Programm; sturz: abgestuerztes, das noch zu beenden ist; dos_raeumt: das Aufraeumen laeuft, ein Fehler darin haelt den Rechner an */
static BILD *bild(u16 p) { int i; for (i = 0; i < NEB; i++) if (p && eb[i].psp == p) return bild_[i] ? (BILD *)P2V(bild_[i]) : 0; return 0; }
static void ebeneweg(u16 p) { int i; for (i = 0; i < NEB; i++) if (p && eb[i].psp == p) { if (oben == p) oben = davor[i]; if (bild_[i]) pg_free(bild_[i]); bild_[i] = 0; eb[i].psp = 0; } }
static void ebeneneu(u16 p)                       /* cur ist noch das Elternprogramm, dessen Register liegen schon auf seinem Stapel */
{
    int i, k = 0; BILD *b; u8 *q = PSP(cur); ebeneweg(p); for (i = 0; i < NEB; i++) if (!eb[i].psp) k = i;
    if (eb[k].psp) ebeneweg(eb[k].psp); k_ebene(&eb[k]); eb[k].psp = p; if (ende_.psp == p) ende_.psp = 0; eb[k].indos = (u8)(*(u8 *)INDOS ? *(u8 *)INDOS - 1 : 0);
    if ((bild_[k] = pg_alloc()) != 0) {
        b = (BILD *)P2V(bild_[k]); kcpy(b->unten, 0, SUNTEN); kcpy(b->elt, q, 256); kcpy(b->psp, PSP(p), 24); b->eltern = cur; b->sp = W(q + 0x2E); b->ss = W(q + 0x30); kcpy(b->stap, LIN(b->ss, b->sp), 24);
        kcpy(b->name, PSP(p) - 8, 8); b->m1 = k_inb(0x21); b->m2 = k_inb(0xA1);
    }
    davor[k] = oben; oben = p;
}
const EBENE *dos_ebene(u16 p) { int i; for (i = 0; i < NEB; i++) if (p && eb[i].psp == p) return &eb[i]; return 0; }
static void pspneu(u16 p, u16 ende, u16 eltern)
{
    u8 *q = PSP(p); int i; u8 *j; u32 n;
    kset(q, 0, 256); q[0] = 0xCD; q[1] = 0x20; W(q + 2) = ende; q[5] = 0x9A; W(q + 6) = 0xFEF0; W(q + 8) = 0xF01D;
    D(q + 0x0A) = D(0x22 * 4); D(q + 0x0E) = D(0x23 * 4); D(q + 0x12) = D(0x24 * 4); W(q + 0x16) = eltern;
    W(q + 0x32) = 20; W(q + 0x34) = 0x18; W(q + 0x36) = p; D(q + 0x38) = 0xFFFFFFFFUL; W(q + 0x40) = 0x0A07;
    q[0x50] = 0xCD; q[0x51] = 0x21; q[0x52] = 0xCB; q[0x81] = 13; kset(q + 0x5D, ' ', 11); kset(q + 0x6D, ' ', 11);
    kset(q + 0x18, 0xFF, 20);
    if (eltern && eltern != p) for (j = jft(eltern), n = jn(eltern), i = 0; i < 20 && i < (int)n; i++)
        if (j[i] < MAXSFT && sft[j[i]].ref && !(sft[j[i]].mode & 0x80)) { q[0x18 + i] = j[i]; sft[j[i]].ref++; }
}
static int mende(u8 *m)                           /* fuehrt die Kette von hier lueckenlos bis ganz oben? */
{
    for (; m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (m[0] == 'Z') return m + (W(m + 3) + 1UL) * 16 == MOBEN; return 0;
}
#define WGR 0x50                                  /* Absaetze der obersten PSP */
static void mflick(void)                          /* zerstoerte Kette: das Stueck bis zum naechsten heilen Kopf (sonst alles darueber) wird frei */
{
    u8 *m = MB(MCB0), *n, *x;
    if (m[0] == 'M' || m[0] == 'Z') while (m[0] == 'M' && ((n = mnaechst(m))[0] == 'M' || n[0] == 'Z')) m = n;
    else { m[0] = 'M'; W(m + 1) = wurzel; W(m + 3) = WGR; return; }   /* der erste Block gehoert immer dem Kern */
    n = m + (W(m + 3) + 1UL) * 16; if (m[0] == 'M' && W(m + 1) && n < MOBEN) { m = n; W(m + 1) = 0; }   /* belegter Block mit guter Laenge: der Kopf dahinter ist zerstoert */
    for (x = m + 16; x < MOBEN && ((x[0] != 'M' && x[0] != 'Z') || !mende(x)); x += 16) ;
    m[0] = (u8)(x < MOBEN ? 'M' : 'Z'); W(m + 3) = (u16)(((u32)(x - m) >> 4) - 1); kprintf("K32: Speicherkette repariert ab %x\n", (u32)m >> 4);
}
static void mweg(u16 p) { u8 *m; int i; for (i = 0; i < 8; i++) { for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (W(m + 1) == p) W(m + 1) = 0; if (!msammeln()) break; mflick(); } }
static int fread_(SFT *s, u8 *b, u32 n, u32 *g)  /* auch vom Netzlaufwerk; Ziele im Kern ueber den Plattenpuffer */
{
    u32 k; int e;
    if (s->art != 5) return fat_read(s, b, n, g);
    for (*g = 0; n; ) { k = n > 8192 ? 8192 : n; if ((e = ndatei(s, 8, (u8 *)BOUNCE, &k)) != 0) return e; if (!k) break; kcpy(b, (u8 *)BOUNCE, k); b += k; n -= k; *g += k; }
    return 0;
}
static int lies(SFT *s, u32 pos, void *b, u32 n) { u32 g; int e; s->pos = pos; e = fread_(s, b, n, &g); return e ? e : g == n ? 0 : 11; }
static int reloc(SFT *s, u16 basis, u16 plus)
{
    static u8 t[512]; u32 n = W(kopf + 6), o = W(kopf + 0x18), k, i; int e;
    while (n) {
        k = n > 128 ? 128 : n; if ((e = lies(s, o, t, k * 4)) != 0) return e;
        for (i = 0; i < k; i++) W(LIN(W(t + i * 4 + 2) + basis, W(t + i * 4))) += plus;
        n -= k; o += k * 4;
    }
    return 0;
}
/* Wie bei DOS: bei jedem INT 21h die Register auf den Stapel des Programms, SS:SP in seine PSP. Dorthin kehrt beenden() zurueck, auch wenn ein Debugger das
 * Kind mit 4B01h geladen und selbst angesprungen hat, und ein Behandler von INT 24h findet dort die Register des Aufrufers */
static int regauf(FRAME *f)
{
    u16 sp = (u16)f->esp; u8 *m; if (sp < 18) return 0; sp -= 18; m = LIN(f->ss, sp);
    W(m) = AX(f); W(m + 2) = BX(f); W(m + 4) = CX(f); W(m + 6) = DX(f); W(m + 8) = SI(f); W(m + 10) = DI(f); W(m + 12) = BP(f); W(m + 14) = (u16)f->ds; W(m + 16) = (u16)f->es;
    m = PSP(cur); W(m + 0x2E) = sp; W(m + 0x30) = (u16)f->ss; return 1;
}
static void regzu(FRAME *f)                       /* und zurueck, SS:SP zeigt auf sie */
{
    u8 *m = LIN(f->ss, f->esp); AX(f) = W(m); BX(f) = W(m + 2); CX(f) = W(m + 4); DX(f) = W(m + 6); SI(f) = W(m + 8); DI(f) = W(m + 10); BP(f) = W(m + 12); f->ds = W(m + 14); f->es = W(m + 16); *(u16 *)&f->esp += 18;
}
static int gepackt(SFT *s, u32 hdr)               /* mit EXEPACK gepackt? Vor dem Einsprung steht dann "RB" */
{
    u8 b[2]; u16 ip = W(kopf + 0x14); return ip >= 0x10 && ip <= 0x14 && !lies(s, hdr + ((u32)W(kopf + 0x16) << 4) + ip - 2, b, 2) && b[0] == 'R' && b[1] == 'B';
}
/* Der Vorspann von EXEPACK rechnet mit Segmenten, die unter 0 durchlaufen, und meldet bei eingeschaltetem A20 unterhalb von 1000h "Packed file is corrupt".
 * A20 ist hier immer an: solche Programme liegen darum darueber, wie unter DOS mit LOADFIX. Der freie Speicher darunter bekommt bis zum Programmende den Besitzer eig */
#define FUELL 0xFFFD
#define FUELLM 'F'                                /* Byte 6 im Kopf: solcher Block. Bleibt das Programm resident, wird er frei */
static void tieffuellen(u16 eig, u16 von)
{
    u8 *m, *x; u32 d, k; for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) {
        if (von) { if (W(m + 1) == von && (von == FUELL || m[6] == FUELLM)) { W(m + 1) = eig; m[6] = (u8)(eig ? FUELLM : 0); } continue; }
        d = ((u32)m >> 4) + 1; if (W(m + 1) || d >= 0xFF0) continue; k = 0xFEF - d; if (k < W(m + 3)) { x = m + (k + 1) * 16; x[0] = m[0]; W(x + 1) = 0; W(x + 3) = (u16)(W(m + 3) - k - 1); kset(x + 5, 0, 11); m[0] = 'M'; W(m + 3) = (u16)k; }
        W(m + 1) = eig;
    }
}
static int startlade(FRAME *f, SFT *s, u8 *pb, u8 al)
{
    u32 bild, hdr = 0, n, el, pl; u16 seg, env = 0, par = cur, max, gr, want, src; int exe, e; u8 *q, *m, *t; u32 g; FRAME r; int pack = 0;
    s->pos = 0; kset(kopf, 0, 512); if ((e = fread_(s, kopf, 512, &g)) != 0) return e;
    exe = g >= 28 && (W(kopf) == 0x5A4D || W(kopf) == 0x4D5A);
    if (exe) { hdr = (u32)W(kopf + 8) << 4; bild = ((u32)W(kopf + 4) << 9) - (W(kopf + 2) & 511 ? 512 - (W(kopf + 2) & 511) : 0); if (bild < hdr) return 11; bild -= hdr; if (s->size < hdr) return 11; if (bild > s->size - hdr) bild = s->size - hdr; }
    else { bild = s->size; if (al != 3 && bild > 0xFE00) return 8; }
    if (al == 3) {                                /* Ueberlagerung */
        if (bild > 0x110000UL - ((u32)W(pb) << 4)) return 8; if ((e = lies(s, hdr, LIN(W(pb), 0), bild)) != 0) return e;
        return exe ? reloc(s, W(pb), W(pb + 2)) : 0;
    }
    src = W(pb); if (!src && !(src = dpmi_env(par))) src = W(PSP(par) + 0x2C); t = LIN(src, 0); el = 0;
    if (src) { while (el < 32766 && (t[el] || t[el + 1])) el++; el++; }
    pl = kslen(pfad) + 1;
    if ((e = mhol((u16)((el + 1 + 2 + pl + 1 + 15) >> 4), par, &env, 0)) != 0) return e;
    q = LIN(env, 0); if (src) kcpy(q, t, el); else { q[0] = 0; el = 1; } q[el++] = 0; W(q + el) = 1; kcpy(q + el + 2, pfad, pl);
    n = ((bild + 15) >> 4) + 16; max = 0xFFFF;
    if (exe) { if (W(kopf + 0x0C) || W(kopf + 0x0A)) { want = W(kopf + 0x0C); if (want < W(kopf + 0x0A)) want = W(kopf + 0x0A); max = (u16)(n + want > 0xFFFF ? 0xFFFF : n + want); } n += W(kopf + 0x0A); } else n += 16;
    if (exe && (pack = gepackt(s, hdr)) != 0) tieffuellen(FUELL, 0);
    e = mhol(0xFFFF, par, &seg, &gr);             /* schlaegt immer fehl und nennt den groessten Block */
    if (pack && gr < n) { tieffuellen(0, FUELL); pack = 0; e = mhol(0xFFFF, par, &seg, &gr); }
    if (gr < n || max < n) { tieffuellen(0, FUELL); mfind(env)[1] = 0; mfind(env)[2] = 0; msammeln(); return 8; }
    if (max > gr) max = gr;
    if ((e = mhol(max, par, &seg, 0)) == 0) {
        W(mfind(seg) + 1) = seg; W(mfind(env) + 1) = seg; if (pack) tieffuellen(seg, FUELL);
        e = lies(s, hdr, LIN(seg + 16, 0), bild); if (!e && exe) e = reloc(s, (u16)(seg + 16), (u16)(seg + 16));
        if (e) { mweg(seg); return e; }
    } else { tieffuellen(0, FUELL); W(mfind(env) + 1) = 0; return e; }
    /* Name in den MCB */
    m = mfind(seg); { const char *p = pfad, *b = pfad; int i; for (; *p; p++) if (*p == '\\') b = p + 1; for (i = 0; i < 8 && b[i] && b[i] != '.'; i++) m[8 + i] = b[i]; }
    /* Register des Aufrufers auf seinen Stapel, Ruecksprung in INT 22h */
    m = LIN(f->ss, f->esp);
    W(0x22 * 4) = W(m); W(0x22 * 4 + 2) = W(m + 2);
    pspneu(seg, (u16)(seg + max), par); q = PSP(seg); W(q + 0x2C) = env;
    m = LIN(W(pb + 4), W(pb + 2)); kcpy(q + 0x80, m, 128);
    kcpy(q + 0x5C, LIN(W(pb + 8), W(pb + 6)), 16); kcpy(q + 0x6C, LIN(W(pb + 12), W(pb + 10)), 16);
    regauf(f); if (al == 0) ebeneneu(seg); { u16 t; if (pause && !(taste(&t) && !t)) pause = 0; }   /* Strg+Pause galt noch dem vorigen Programm, es hat die Taste schon abgeholt */
    setzpsp(seg); setzdta(seg, 0x80);
    r = *f; r.ds = r.es = seg;
    if (exe) { r.cs = (u16)(seg + 16 + W(kopf + 0x16)); r.eip = W(kopf + 0x14); r.ss = (u16)(seg + 16 + W(kopf + 0x0E)); r.esp = W(kopf + 0x10); }
    else { r.cs = r.ss = seg; r.eip = 0x100; r.esp = max >= 0x1000 ? 0xFFFE : ((u32)max << 4) - 2; W(LIN(seg, r.esp)) = 0; }
    if (al == 1) { *(u16 *)&r.esp -= 2; W(LIN(r.ss, r.esp)) = 0; W(pb + 14) = (u16)r.esp; W(pb + 16) = (u16)r.ss; W(pb + 18) = (u16)r.eip; W(pb + 20) = (u16)r.cs; return 0; }
    r.eax = 0; r.ebx = 0; r.ecx = 0xFF; r.edx = seg; r.esi = r.eip; r.edi = r.esp; r.ebp = 0x91C; r.fs = r.gs = 0;
    r.fl = F_VM | 0x3202; *f = r; return -1;      /* -1: Rahmen ist fertig */
}
static int ausfuehren(FRAME *f, const char *roh, u8 *pb, u8 al)
{
    SFT *s; int e;
    if (al != 0 && al != 1 && al != 3) return 1;
    if ((e = fat_pfad(roh, pfad)) != 0) return e;
    if (wild(pfad)) return 2; if (!(s = sfrei())) return 4;
    if ((e = netzlw(pfad[0] - 'A') ? nauf(pfad, s, 0x16) : fat_open(pfad, s)) != 0) return e;
    if (al != 3 && fat_wart) fat_flush(-1);       /* stuerzt das Programm ab, ist wenigstens alles davor sicher */
    s->ref = 1; e = startlade(f, s, pb, al); szu(s); return e;
}
u8 in24;                                          /* INT 24h laeuft oder kam nicht zurueck */
static void beenden(FRAME *f, u8 code, u8 art, u16 bleibt)   /* art 0 normal, 1 Strg+C, 2 Fehler, 3 resident */
{
    u8 *q = PSP(cur), *m; u16 par = W(q + 0x16), gr, i, n; const EBENE *eb_ = dos_ebene(cur); EBENE ziel;
    if (kdrv_wartet(eb_)) dos_spaeter(cur, code, art, bleibt);
    retcode = (u16)(art << 8 | code); im2f = in24 = 0; i13da = (u8)(eb_ ? eb_->i13 : 0);   /* das Programm kann mitten in einem INT 13h enden */
    fat_stumm(cur); if (par == cur) { kprintf("K32: oberstes Programm endet nicht\n"); par = wurzel; }
    if (art == 3) { mgroesse(cur, bleibt, &gr); if ((m = mfind(cur)) != 0) m[5] = RESIDENT; tieffuellen(0, cur); msammeln(); }
    else { n = (u16)jn(cur); for (i = 0; i < n; i++) if (jft(cur)[i] != 0xFF) hzu(i); for (i = 0; i < MAXSFT; i++) if (sfteig[i] == cur) { if (sft[i].ref && sft[i].fcb) szu(&sft[i]); sfteig[i] = 0; } xms_weg(cur, 1); }   /* die PSP-Nummer bekommt bald ein anderes Programm */
    D(0x22 * 4) = D(q + 0x0A); D(0x23 * 4) = D(q + 0x0E); D(0x24 * 4) = D(q + 0x12);
    { u32 r = D(q + 0x0A); if (art != 3) mweg(cur);
      dpmi_weg(cur); fat_flush(-1); dos_raeumt = 0; if (haltg) panik(haltg, &haltf); if (ende_.psp == cur) ende_.psp = 0; setzpsp(par); setzdta(par, 0x80); q = PSP(par);
      if (W(q + 0x30) || W(q + 0x2E)) { f->ss = W(q + 0x30); f->esp = W(q + 0x2E); regzu(f); } else *(u16 *)&f->esp -= 6;   /* das Elternprogramm hat DOS noch nie gerufen: sein Stapel ist unbekannt */
      m = LIN(f->ss, f->esp); W(m) = (u16)r; W(m + 2) = (u16)(r >> 16); W(m + 4) = (u16)((W(m + 4) & ~F_CF) | F_IF);
      f->cs = STUBS >> 4; f->eip = 2 * 4 + 1; f->fl = F_VM | 0x3002; AX(f) = 0;
      if (eb_) { ziel = *eb_; ebeneweg(ziel.psp); if (k_tiefer(&ziel)) k_basis(f, &ziel); } else if (v86_stufe()) k_basis(f, 0); }   /* 2 = S_21: dort steht das IRET */
}
void dos_spaeter(u16 p, u8 code, u8 art, u16 bleibt)   /* ein Treiber wartet noch fuer dieses Programm: er rechnet mit luft() zu Ende, danach folgt dos_faellig() */
{
    if (!ende_.psp) { ende_.psp = p; ende_.code = code; ende_.art = art; ende_.bleibt = bleibt; } k_abbruch(kdrv_wartet(dos_ebene(p)));
}
/* ---- Absturz ----
 * Der Kern beendet das Programm (und was es gestartet hat) und bringt den Rechner auf den Stand vor dessen Start. Getan wird das in
 * sturzende() auf der Ebene des Programms: dorthin fuehrt ein HLT-Stueck (S_STURZ), geschachtelte Aufrufe sind dann verworfen. Wartet noch ein
 * Treiber oder das Dateisystem, rechnet es erst zu Ende (dos_faellig). */
static void sturzstub(const EBENE *e) { FRAME r; fclr(&r); r.cs = STUBS >> 4; r.eip = S_STURZ * 4; r.ss = VSTAPEL >> 4; r.esp = VSTGR; r.fl = F_VM | 0x3002; ende_.psp = 0; k_basis(&r, e); }
static int lebt(u16 seg, u16 off)                 /* zeigt der Vektor in den Block eines Programms, das nicht abgestuerzt ist (etwa eines residenten)? */
{
    u8 *m, *a = LIN(seg, off); for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (a > m + 15 && a < m + (W(m + 3) + 1UL) * 16) return W(m + 1) && W(m + 1) != sturz; return 0;
}
static void vektoren(BILD *b) { u32 i; if (b && !haltg) for (i = 0; i < 1024; i += 4) if (D(i) != D(b->unten + i) && !lebt(W(i + 2), W(i))) D(i) = D(b->unten + i); }
static void einspr(BILD *b) { if (b) { kcpy((u8 *)STUBS, b->unten + STUBS, S_ZAHL * 4); kcpy((u8 *)PSTUBS, b->unten + PSTUBS, SUNTEN - PSTUBS); } }   /* gleich gebraucht: S_STURZ */
void dos_sturz(FRAME *f, const char *g, u16 p)
{
    const EBENE *e; if (!p) p = oben;
    /* ein residentes Programm stuerzt weiter ab, waehrend das Dateisystem fuer das Aufraeumen schreibt: ohne die Haken der Programme zu Ende
     * schreiben lassen (der Aufruf scheitert und wird wiederholt), dann haelt beenden() an */
    if (dos_raeumt && !k_halt && !haltg && (e = kdrv_wartet(0)) != 0) { haltg = g; haltf = *f; v86_not(); k_abbruch(e); }
    if (k_halt || dos_raeumt || haltg || !p || !(e = dos_ebene(p))) panik(g, f);
    kprintf("K32: ABSTURZ PSP %x: %s\n", p, g); k_register(f); if (!sturz) { sturz = p; sturzg = g; sturzcs = f->cs; sturzip = f->eip; sturzpm = (u8)!(f->fl & F_VM); vektoren(bild(p)); einspr(bild(p)); }
    if (kdrv_wartet(e)) dos_spaeter(p, 0xFF, 0, 0); sturzstub(e);
}
static void hex(char *z, u32 v, int n) { while (n--) { z[n] = "0123456789ABCDEF"[v & 15]; v >>= 4; } }
static void nls(void);
static int geerbt(int i)                          /* Handles residenter Programme auf diese Datei */
{
    u8 *m; u32 j, n; int k = 0; u16 p;
    for (m = MB(MCB0); m && (m[0] == 'M' || m[0] == 'Z'); m = mnaechst(m)) if (resident(p = (u16)(((u32)m >> 4) + 1))) for (n = jn(p), j = 0; j < n; j++) if (jft(p)[j] == i) k++;
    return k;
}
static void opfer(u16 p)                          /* Handles; dann Dateien, die ueber die Handletabelle nicht mehr zu finden sind; XMS */
{
    int i, k; u32 j; cur = p; for (j = jn(p); j-- > 0; ) if (jft(p)[j] != 0xFF) hzu((u16)j);
    for (i = 0; i < MAXSFT; i++) if (sft[i].ref && sfteig[i] == p) { sfteig[i] = 0; if (sft[i].ref > (k = geerbt(i))) { sft[i].ref = (u8)(k + 1); szu(&sft[i]); } } xms_weg(p, 0);
}
void dos_sturzende(FRAME *f)
{
    BILD *b; u8 *q; u32 i; u16 p; char t[20]; if (!sturz) dos_sturz(f, "Sprung in den Kern", 0); dos_raeumt = 1;
    if (cur != sturz && cur != wurzel && !dos_ebene(cur) && !resident(cur)) { p = cur; dpmi_weg(p); mweg(p); }   /* mit Funktion 50h gewechselt; ein residentes Programm bleibt */
    for (;;) {                                    /* von innen nach aussen */
        p = oben; if (!p) p = sturz; dpmi_weg(p); b = bild(p); vektoren(b); if (p == sturz) break; opfer(p); mweg(p); ebeneweg(p);
    }
    cur = sturz; q = PSP(cur); nls(); conpend = 0; zl = zp = 0; nurfrei = 0; KRIT = in24 = 0;
    if (b) {
        kcpy((u8 *)0x600, b->unten + 0x600, SUNTEN - 0x600); *(u8 *)(SYSV + 0x20) = (u8)ndrv; kcpy(q, b->psp, 24); kcpy(PSP(b->eltern), b->elt, 256); kcpy(LIN(b->ss, b->sp), b->stap, 24);
        kcpy((u8 *)0x400, b->unten + 0x400, 0x17); kcpy((u8 *)0x475, b->unten + 0x475, 15); kcpy((u8 *)0x4A8, b->unten + 0x4A8, 4);
        W(0x417) = 0; *(u8 *)0x419 = 0; W(0x41A) = W(0x41C) = 0x1E; *(u8 *)0x496 &= 0x10;
        for (p = (u16)(b->m2 << 8 | b->m1), i = 0; i < 16; i++) { u32 v = (i < 8 ? 8 + i : 0x68 + i) * 4; if (D(v) != D(b->unten + v)) p &= (u16)~(1 << i | (i > 7 ? 4 : 0)); }   /* ein residentes Programm hat diesen IRQ uebernommen */
        v86_stand((u8)p, (u8)(p >> 8));
    }
    for (i = 0; i < 26; i++) if (drv_gibt((int)i)) W(CDS(i) + 67) = 0x4000;
    { FRAME r; fclr(&r); r.eax = b && b->unten[0x449] == 7 ? 7 : 3; v86_int(0x10, &r); }
    sagen("Programm "); for (i = 0; b && i < 8 && b->name[i]; i++) caus(b->name[i]); sagen(" abgestuerzt: "); sagen(sturzg); sagen(" bei ");
    hex(t, sturzcs, 4); t[4] = ':'; hex(t + 5, sturzip, sturzpm ? 8 : 4); t[sturzpm ? 13 : 9] = 0; sagen(t); sagen("\nEs wurde beendet.\n");
    p = b ? b->eltern : W(q + 0x16); sturz = 0; opfer(cur); if (p == wurzel) sturzzahl++; beenden(f, 0xFF, 0, 0);
}
void dos_faellig(FRAME *f)                        /* aus trap(): f ist der Rahmen, mit dem es weiterginge */
{
    const EBENE *e; u8 c = ende_.code, a = ende_.art;
    if (dos_raeumt) return; if (sturz) { if (!kdrv_wartet(e = dos_ebene(sturz))) sturzstub(e); return; }
    if (!ende_.psp || ende_.psp != cur) return; e = dos_ebene(cur); if (kdrv_wartet(e) || (e ? k_tiefer(e) : v86_stufe())) return;
    ende_.psp = 0; if (f->fl & F_VM) beenden(f, c, a, ende_.bleibt); else { dpmi_ende(f, (u16)((a == 3 ? 0x3100 : 0x4C00) | c)); DX(f) = ende_.bleibt; }
}

/* 52h: Ketten der offenen Dateien und der Laufwerke, wie DOS sie im Speicher fuehrt. Sie gelten fuer den Augenblick des Aufrufs; Platz ist fuer die ersten
 * 22 Dateieintraege (die Nummern stimmen mit der Handletabelle ueberein) und 11 Laufwerke */
static u16 angabe(SFT *s) { return (u16)(s->art == 1 ? 0x80D3 | s->attr : s->art == 2 ? 0x80C4 : s->art == 5 ? 0x8040 | s->drv : s->art == 4 ? 0xA0C0 : s->art ? 0x80C0 : s->drv | (s->neu ? 0 : 0x40)); }
static void listen(void)
{
    static const char ger[] = "CON        NUL        AUX        PRN        "; u8 *q, *s0 = (u8 *)SYSV; int i, k = 0, d; SFT *s; u32 weg = 0xFFFFFFFFUL;
    for (d = ndrv - 1; d >= 0; d--) if (drv_gibt(d)) k++; q = (u8 *)DPBL + (k > 11 ? 11 : k) * 61;
    for (d = ndrv - 1; d >= 0; d--) if (drv_gibt(d) && k-- <= 11) {   /* von hinten, so kennt jeder den naechsten */
        q -= 61; if (!drv[d].da && !TAUSCH(drv[d].bios)) drv_bereit(d);
        if (drv[d].da) dpb_bau(d, q); else { kset(q, 0, 61); q[0] = q[1] = (u8)d; W(q + 2) = 512; W(q + 0x13) = (SYSV & 15) + 0x22; W(q + 0x15) = SYSV >> 4; q[0x17] = 0xF0; q[0x18] = 0xFF; }   /* noch nie gelesen */
        D(q + 0x19) = weg; weg = (u32)(DPBL >> 4) << 16 | (u32)(q - (u8 *)DPBL);
    }
    D(s0) = weg; D(s0 + 4) = (u32)(SFTB1 >> 4) << 16; q = (u8 *)SFTB1; D(q) = (u32)(SFTB2 >> 4) << 16; W(q + 4) = 19; D(SFTB2) = 0xFFFFFFFFUL; W(SFTB2 + 4) = 3;
    for (i = 0; i < 22; i++) {
        q = (u8 *)(i < 19 ? SFTB1 + 6 + i * 59 : SFTB2 + 6 + (i - 19) * 59); s = &sft[i]; kset(q, 0, 59); if (!s->ref) continue;
        if (s->art == 5) { kcpy(q, nsft[i], 59); W(q) = s->ref; continue; }
        W(q) = s->ref; W(q + 2) = s->mode; q[4] = s->attr; W(q + 5) = angabe(s); W(q + 0x31) = sfteig[i];
        if (s->art) { D(q + 7) = (u32)(SYSV >> 4) << 16 | (SYSV & 15) + 0x22; kcpy(q + 0x20, ger + (s->art - 1) * 11, 11); continue; }
        W(q + 0x0B) = (u16)s->start; W(q + 0x0D) = s->zeit; W(q + 0x0F) = s->datum; D(q + 0x11) = s->size; D(q + 0x15) = s->pos; D(q + 0x1B) = s->lba; q[0x1F] = (u8)(s->off >> 5); kcpy(q + 0x20, s->name, 11);
    }
}

/* ---- Suchen ---- */
static void treffer(u8 *t, DENT *e)
{
    int i, k = 0; t[21] = e->attr; W(t + 22) = e->zeit; W(t + 24) = e->datum; D(t + 26) = e->size; kset(t + 30, 0, 13);
    for (i = 0; i < 8 && e->name[i] != ' '; i++) t[30 + k++] = e->name[i];
    if (e->attr & 8) { for (; i < 8; i++) t[30 + k++] = ' '; for (i = 8; i < 11; i++) { if (i == 8) t[30 + k++] = '.'; t[30 + k++] = e->name[i]; } while (k && (t[29 + k] == ' ' || t[29 + k] == '.')) t[30 + --k] = 0; return; }
    if (e->name[0] != '.' && e->name[8] != ' ') { t[30 + k++] = '.'; for (i = 8; i < 11 && e->name[i] != ' '; i++) t[30 + k++] = e->name[i]; }
}
static DENT gefunden;                             /* Eintrag zum letzten Treffer, fuer die Suche mit FCB */
static int nsuche(u8 *t, int neu, u8 attr)
{
    DENT e; FRAME r; int i, k; u8 *g = SDA + 0x1B3;
    fclr(&r);
    if (neu) {
        for (i = (int)kslen(pfad); i > 3 && pfad[i - 1] != '\\'; i--) ;
        fat_fcb(pfad + i, SDA + 0x22B); SDA[0x24D] = attr; kset(SDA + 0x19E, 0, 53); if ((k = netz(0x1B, &r, pfad, 0)) != 0) return k;
    } else { kcpy(SDA + 0x19E, t, 21); if ((k = netz(0x1C, &r, 0, 0)) != 0) return k; }
    kcpy(t, SDA + 0x19E, 21); kcpy(e.name, g, 11); e.attr = g[11]; e.zeit = W(g + 22); e.datum = W(g + 24); e.size = D(g + 28); e.start = W(g + 26); treffer(t, &e); gefunden = e; return 0;
}
static int suche(u8 *t, int neu, u8 attr)
{
    DENT e; u32 cl, pos = 0; int r, i;
    if (neu ? netzlw(pfad[0] - 'A') : t[0] & 0x80) return nsuche(t, neu, attr);
    if (neu) {
        for (i = (int)kslen(pfad); i > 3 && pfad[i - 1] != '\\'; i--) ;
        fat_fcb(pfad + i, t + 1); t[0] = (u8)(pfad[0] - 'A' + 1); t[12] = attr; pfad[i > 3 ? i - 1 : 3] = 0;
        if (i <= 3 && t[1] == ' ') return 18;
        if ((r = fat_dir(pfad, &cl)) != 0) return r; D(t + 13) = 0; D(t + 17) = cl;
    } else { if (D(t + 13) == 0xFFFFFFFFUL || !drv_gibt(t[0] - 1)) return 18;   /* FFFFFFFFh: war ein Geraet */ if ((r = drv_bereit(t[0] - 1)) != 0) return r; }
    pos = D(t + 13); cl = D(t + 17); r = fat_next(t[0] - 1, cl, &pos, t + 1, t[12], &e); fat_sah(t[0] - 1, r ? 0 : &e, 1); if (r) return r;
    D(t + 13) = pos; treffer(t, &e); gefunden = e; return 0;
}

static int gersuche(const char *z, u8 *t)         /* IF EXIST ORDNER\NUL: ein Geraet gibt es in jedem Ordner, den es gibt */
{
    DENT e; const char *p; int k; if ((k = gerpfad(z)) != 0) return k; for (p = z; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') z = p + 1;
    kset(&e, 0, sizeof e); fat_fcb(z, e.name); kset(e.name + 8, ' ', 3); e.attr = 0x40; e.zeit = (u16)k_zeit(); e.datum = (u16)k_datum();
    kset(t, 0, 21); t[0] = 1; D(t + 13) = 0xFFFFFFFFUL; treffer(t, &e); return 0;   /* danach kommt nichts mehr */
}

static int absolut(int d, u8 *pk, int wr)         /* Paket: LBA, Anzahl, Puffer */
{
    DRV *v = &drv[d]; u32 lba = D(pk), g = v->bios & 0x80 ? v->pn : v->da ? v->nsec : 0; int e;
    if (g && (lba >= g || W(pk + 4) > g - lba)) return 27;   /* dahinter liegt die naechste Partition */
    if ((u32)LIN(W(pk + 8), W(pk + 6)) + W(pk + 4) * 512UL > 0x110000UL) return 27;
    if (wr || v->da && lba < v->fat0 + v->nfat * v->fatsz && lba + W(pk + 4) > v->fat0) fat_ruhe(d); else fat_flush(d);   /* wer die FAT liest, schreibt sie vielleicht so zurueck: der Vermerk muss schon darin stehen */
    e = bios_rw(v->bios, v->lba0 + lba, W(pk + 4), LIN(W(pk + 8), W(pk + 6)), wr);
    if (wr) { fat_weg(d); v->da = 0; if (!e && (!lba || lba <= v->fat0 && lba + W(pk + 4) > v->fat0)) { v->nurles = 0; if (v->verm & 4) v->verm = 0; }   /* wieder beschreibbar erst nach FORMAT oder einer Reparatur, die FAT-Sektor 0 schreiben konnte */
        if (!e && !TAUSCH(v->bios) && (e = fat_cache(d)) != 0) return e; }
    return e ? e == 3 ? 19 : e == 0x80 ? 21 : 31 : 0;
}
/* ---- INT 21h ---- */
static int lwnr(u8 d) { return d ? d - 1 : aktlw; }
/* ---- FCB (0Fh bis 28h ohne die uebrigen dazwischen) ----
 * Zu jedem offenen FCB gehoert ein Eintrag in sft[]; 18h bis 1Bh im FCB nennen ihn. Viele Programme schliessen ihre FCB nie: ab FCBMAX weicht der
 * aelteste, und wer ihn doch noch benutzt, bekommt die Datei neu geoeffnet. Ergebnis > 0 ist ein DOS-Fehler, int21() macht daraus AL = FFh */
#define FCBMAX 24
static u16 fcbuhr, fcbzeit[MAXSFT];
static int istfcb(u8 a) { return a >= 0x0F && a <= 0x17 || a >= 0x21 && a <= 0x24 || a == 0x27 || a == 0x28; }
static int fcberr;                                /* DOS-Fehler hinter dem Ergebnis von fcbio() */
static int fcbname(int lw, const u8 *n, char *z)  /* FCB-Name -> pfad mit aktuellem Ordner; z: 128 Zeichen */
{
    char t[16]; int i, k = 2; t[0] = (char)('A' + lw); t[1] = ':'; if (n[0] == ' ') return 2;
    for (i = 0; i < 8; i++) t[k++] = n[i]; while (t[k - 1] == ' ') k--; if (n[8] != ' ' || n[9] != ' ' || n[10] != ' ') { t[k++] = '.'; for (i = 8; i < 11; i++) t[k++] = n[i]; while (t[k - 1] == ' ') k--; } t[k] = 0;
    return fat_pfad(t, z);
}
static int fcbpasst(SFT *s, u8 *q) { int i; for (i = 0; i < 11 && s->name[i] == gross(q[1 + i]); i++) ; return i == 11 && s->ref && s->fcb && s->drv == lwnr(q[0]); }
/* Viele Programme pruefen mit 0Fh und legen dann mit 16h neu an oder loeschen, ohne zu schliessen: eigene FCB auf diesen Namen vorher schliessen */
static void fcblos(int d, const u8 *n) { u8 q[12]; int i; q[0] = (u8)(d + 1); kcpy(q + 1, n, 11); for (i = 0; i < MAXSFT; i++) if (sfteig[i] == cur && fcbpasst(&sft[i], q)) szu(&sft[i]); }
static void fcbzeigt(u8 *q, SFT *s) { q[0x18] = (u8)(s - sft); q[0x19] = 0xFC; W(q + 0x1A) = fcbzeit[s - sft] = ++fcbuhr; }
static int fcbauf(u8 *q, int neu, u8 attr)        /* neu: anlegen oder leeren */
{
    SFT *s; int i, k, e, g, d = lwnr(q[0]); char t[9]; if (neu) fcblos(d, q + 1); for (;;) {
        for (i = k = 0, g = -1; i < MAXSFT; i++) if (sft[i].ref && sft[i].fcb) { k++; if (g < 0 || (u16)(fcbuhr - fcbzeit[i]) > (u16)(fcbuhr - fcbzeit[g])) g = i; }
        s = k < FCBMAX ? sfrei() : 0; if (s) break; if (g < 0) return 4; if ((e = szu(&sft[g])) != 0) return e;
    }
    for (i = 0; i < 8 && q[1 + i] != ' '; i++) t[i] = q[1 + i]; t[i] = 0; s->mode = 2;
    if ((g = geraet(t)) != 0) { s->art = (u8)(g & 15); s->port = (u8)(g >> 4); }
    else {
        if ((e = fcbname(d, q + 1, pfad)) != 0) return e; if (wild(pfad)) return 2;
        if (netzlw(d)) { if ((e = nauf(pfad, s, (u8)(neu ? 0x17 : 0x16))) == 5 && !neu) { s->mode = 0; e = nauf(pfad, s, 0x16); } }   /* CD und Freigaben nur zum Lesen */
        else if (neu) e = fat_neu(pfad, attr, s, 0); else if ((e = fat_open(pfad, s)) == 5) { s->mode = 0; e = fat_open(pfad, s); }
        if (e) return e;
    }
    s->fcb = 1; s->ref = 1; if (s->art) { kcpy(s->name, q + 1, 11); s->drv = (u8)d; } fcbzeigt(q, s); return 0;
}
static SFT *fcbsft(u8 *q, int *e)                 /* offener Eintrag zum FCB; verdraengt oder kopiert: neu oeffnen */
{
    SFT *s = &sft[q[0x18] % MAXSFT]; *e = 0; if (q[0x19] != 0xFC) { *e = 6; return 0; }
    if (fcbpasst(s, q)) { fcbzeit[s - sft] = ++fcbuhr; if (!s->art && s->gen != drv[s->drv].gen) { *e = 34; return 0; } return s; }   /* andere Diskette: nie eine Datei gleichen Namens dort */
    if ((*e = fcbauf(q, 0, 0)) != 0) return 0; return &sft[q[0x18]];
}
static int fcbio(FRAME *f, u8 *q, u32 satz, u32 zahl, int wr, u32 *fertig)   /* < 0 Rahmen fertig, sonst AL: 0 gut, 1 Ende oder voll, 2 Puffer zu klein, 3 letzter Satz mit 0 aufgefuellt */
{
    SFT *s; int e; u32 g = W(q + 0x0E), n, k; u8 *b = LIN(dtas, dtao); *fertig = 0; if (!(s = fcbsft(q, &e))) { fcberr = e; return 1; }
    n = zahl * g; if (n > 0x10000UL - dtao) { zahl = (0x10000UL - dtao) / g; if (!zahl) return 2; n = zahl * g; e = 2; }
    s->pos = satz * g; if (satz && s->pos / satz != g || !zahl && !wr) return !!zahl;
    if (wr) {
        k = e; e = hschreiben(f, s, b, n, &n); if (e < 0) return -1; if (!s->art || s->art == 5) D(q + 0x10) = s->size; W(q + 0x14) = (u16)k_datum(); W(q + 0x16) = (u16)k_zeit();
        if (e) { fcberr = e; return 1; } *fertig = n / g; return *fertig < zahl ? 1 : (int)k;
    }
    k = e; if ((e = hlesen(f, s, b, n, &n)) != 0) { if (e > 0) fcberr = e; return e < 0 ? -1 : 1; }
    *fertig = (n + g - 1) / g; if (n % g) { kset(b + n, 0, g - n % g); return 3; } return *fertig < zahl ? 1 : (int)k;
}
static int fcbsuche(u8 *x, u8 *q, int neu)        /* 11h, 12h: der Stand steht im FCB ab 0Ch; der Treffer mit Kopf und Verzeichniseintrag im DTA */
{
    static u8 t[43]; int e, d = lwnr(q[0]); u8 *z = LIN(dtas, dtao), attr = x != q ? x[6] : 0;
    if (neu) { if ((e = fcbname(d, q + 1, pfad)) != 0) return e; q[0x14] = (u8)d; }
    else { d = q[0x14] & 0x7F; t[0] = q[0x14] & 0x80 ? q[0x15] : (u8)(d + 1); for (e = 1; e < 12; e++) t[e] = gross(q[e]); t[12] = attr; D(t + 13) = D(q + 0x0C); D(t + 17) = D(q + 0x10); }
    if ((e = suche(t, neu, attr)) != 0) return e;
    if (neu && netzlw(d)) { q[0x14] |= 0x80; q[0x15] = t[0]; } D(q + 0x0C) = D(t + 13); D(q + 0x10) = D(t + 17);   /* Netz: 0Dh bis 14h des Suchblocks fuehrt der Umleiter, 00h steht in 15h */
    if (x != q) { kcpy(z, x, 7); z += 7; } *z++ = (u8)(d + 1); kset(z, 0, 32); kcpy(z, gefunden.name, 11); z[11] = gefunden.attr; W(z + 22) = gefunden.zeit; W(z + 24) = gefunden.datum; W(z + 26) = (u16)gefunden.start; D(z + 28) = gefunden.size; return 0;
}
static int fcbmenge(u8 *q, u8 attr, int um)       /* 13h loeschen, 17h umbenennen: alle Treffer. Der neue Name steht ab 11h, ? uebernimmt das Zeichen */
{
    static u8 t[43]; static char ord[128]; int e, i, k, n = 0, d = lwnr(q[0]); u8 name[11]; u32 z; const u8 *neu = q + 0x11;
    if (attr & 8) return netzlw(d) ? 5 : fat_name(d, um ? neu : 0, 2);
    if ((e = fcbname(d, q + 1, pfad)) != 0) return e; kcpy(ord, pfad, 128); for (k = (int)kslen(ord); ord[k - 1] != '\\'; k--) ;
    for (z = 0; z < 65536UL; z++) {               /* nach jedem Umbenennen weiter hinter dem Eintrag, sonst kaeme der neue Name noch einmal */
        if ((e = suche(t, !z, attr)) != 0) break; if (t[21] & 0x10) continue;
        kcpy(pfad, ord, k); kcpy(pfad + k, t + 30, 13); if (geraet(pfad)) continue;
        if (um) {
            for (i = 0; i < 11; i++) name[i] = neu[i] == '?' ? gefunden.name[i] : fat_gross(neu[i]);
            if ((e = fcbname(d, name, pfad2)) != 0) return e; if (geraet(pfad2)) return 5;
            if (netzlw(d)) { FRAME r; fclr(&r); e = netz(0x11, &r, pfad, pfad2); } else e = fat_ren(pfad, pfad2);
        } else if (netzlw(d)) { SDA[0x24D] = 0x16; e = npfad(0x13, pfad); } else { fcblos(d, gefunden.name); e = fat_del(pfad); }
        if (e) return e; n++;
    }
    return e == 18 ? n ? 0 : 2 : e;
}
static int fcbfn(FRAME *f)
{
    u8 *x = LIN(f->ds, DX(f)), *q = *x == 0xFF ? x + 7 : x, a = AH(f), attr = (u8)(x != q ? x[6] : 0); SFT *s; u32 n, k, z; int e;
    if (a == 0x0F || a == 0x16) {
        if (a == 0x16 && attr & 8) return netzlw(lwnr(q[0])) ? 5 : (e = fat_name(lwnr(q[0]), q + 1, 1)) != 0 ? e : (AL(f) = 0, -2);
        if (a == 0x0F && attr & 8) return 2; if ((e = fcbauf(q, a == 0x16, (u8)(attr & 0x27))) != 0) return e; s = &sft[q[0x18]];
        if (!q[0]) q[0] = (u8)(aktlw + 1); W(q + 0x0C) = 0; W(q + 0x0E) = 128; D(q + 0x10) = s->art && s->art != 5 ? 0 : s->size; W(q + 0x14) = s->datum; W(q + 0x16) = s->zeit; if (a == 0x16) q[0x20] = 0; AL(f) = 0; return -2;
    }
    if (a == 0x11 || a == 0x12) { if ((e = fcbsuche(x, q, a == 0x11)) == 0) { AL(f) = 0; return -2; } return e; }
    if (a == 0x13 || a == 0x17) { if ((e = fcbmenge(q, attr, a == 0x17)) == 0) { AL(f) = 0; return -2; } return e; }
    if (a == 0x10) {
        if (q[0x19] != 0xFC) return 6; s = &sft[q[0x18] % MAXSFT]; if (!fcbpasst(s, q)) { q[0x19] = 0; AL(f) = 0; return -2; }   /* schon verdraengt, also geschlossen */
        if (!s->art && (e = fat_close(s)) >= 19 && e <= 31) return e; nurfrei = !s->art; e = szu(s); q[0x19] = 0; if (e) return e; AL(f) = 0; return -2;
    }
    if (!W(q + 0x0E)) W(q + 0x0E) = 128; n = W(q + 0x0C) * 128UL + (q[0x20] & 127); z = W(q + 0x0E) < 64 ? D(q + 0x21) : D(q + 0x21) & 0xFFFFFFUL;
    if (a == 0x23) {
        DENT t; if ((e = fcbname(lwnr(q[0]), q + 1, pfad)) != 0) return e; if (wild(pfad)) return 2; if (netzlw(pfad[0] - 'A')) { static u8 u[43]; if ((e = suche(u, 1, 7)) != 0) return e; t = gefunden; } else if ((e = fat_such(pfad, &t)) != 0) return e; if (t.attr & 0x18) return 2;
        n = (t.size + W(q + 0x0E) - 1) / W(q + 0x0E); if (W(q + 0x0E) < 64) D(q + 0x21) = n; else { W(q + 0x21) = (u16)n; q[0x23] = (u8)(n >> 16); } AL(f) = 0; return -2;
    }
    if (a == 0x24) { if (W(q + 0x0E) < 64) D(q + 0x21) = n; else { W(q + 0x21) = (u16)n; q[0x23] = (u8)(n >> 16); } AL(f) = 0; return -2; }
    fcberr = 0; if (a > 0x20) { n = z; W(q + 0x0C) = (u16)(n >> 7); q[0x20] = (u8)(n & 127); }
    e = fcbio(f, q, n, a >= 0x27 ? CX(f) : 1, !(a & 1) ^ (a < 0x20), &k); if (e < 0) return -1; if (fcberr >= 19 && fcberr <= 31 || fcberr == 34 && falschd) return fcberr;
    if (a >= 0x27) { CX(f) = (u16)k; n += k; if (W(q + 0x0E) < 64) D(q + 0x21) = n; else { W(q + 0x21) = (u16)n; q[0x23] = (u8)(n >> 16); } }
    else if (a < 0x20 && k) n++;
    if (a >= 0x27 || a < 0x20) { W(q + 0x0C) = (u16)(n >> 7); q[0x20] = (u8)(n & 127); }
    if (fcberr) lasterr = (u16)fcberr; AL(f) = (u8)e; return -2;
}
static const u8 *fehlart(u16 e)                   /* 59h: Klasse, Massnahme, Ort */
{
    static const u8 t[] = { 1, 7, 4, 1, 2, 8, 3, 2, 3, 8, 3, 2, 4, 1, 4, 1, 5, 3, 3, 1, 6, 7, 4, 1, 7, 7, 5, 5, 8, 1, 4, 5, 9, 7, 4, 5, 10, 7, 4, 5, 11, 9, 3, 1, 12, 7, 4, 1, 15, 8, 3, 2, 16, 3, 3, 2, 17, 13, 3, 2, 18, 8, 3, 2,
        19, 11, 7, 2, 20, 4, 5, 1, 21, 5, 7, 2, 22, 4, 5, 1, 23, 11, 4, 2, 24, 4, 5, 1, 25, 5, 1, 2, 26, 11, 7, 2, 27, 11, 4, 2, 28, 1, 7, 4, 31, 13, 4, 1, 32, 10, 2, 2, 34, 11, 7, 2, 39, 1, 4, 2, 80, 12, 3, 2, 0, 13, 5, 1 };
    const u8 *p = t; if (!e) return (const u8 *)"\0\0\0"; while (p[0] && p[0] != e) p += 4; return p;
}
static void land(u8 *p) { static const u8 l[] = { 1, 0, 'D', 'M', 0, 0, 0, '.', 0, ',', 0, '.', 0, ':', 0, 3, 2, 1 }; kset(p, 0, 34); kcpy(p, l, sizeof l); W(p + 18) = S_LAND * 4; W(p + 20) = STUBS >> 4; p[22] = ';'; }
static int tu21(FRAME *f)                         /* 0 ok (CF 0), > 0 Fehler, -1 Rahmen nicht anfassen, -2 CF lassen */
{
    u8 *dx = LIN(f->ds, DX(f)), *p; SFT *s; u32 n, g; int e, d; u16 w, w2; if (istfcb(AH(f))) return fcbfn(f);
    switch (AH(f)) {
    case 0x00: beenden(f, 0, 0, 0); return -1;
    case 0x01: case 0x08: case 0x07:
        { int c = reinhol(f); if (c < 0) return -1; if (c == 3 && AH(f) != 7) { abbruch(f); return -1; } if (AH(f) == 1 && raushaus(f, (u8)c) < 0) return -1; AL(f) = (u8)c; return -2; }
    case 0x02: if (raushaus(f, DL(f)) < 0) return -1; AL(f) = DL(f); return -2;
    case 0x05: { FRAME r; fclr(&r); r.eax = DL(f); v86_int(0x17, &r); return -2; }
    case 0x06:
        if (DL(f) != 0xFF) { if (raushaus(f, DL(f)) < 0) return -1; AL(f) = DL(f); return -2; }
        p = LIN(f->ss, (u16)f->esp + 4); if (reinda()) { if ((e = reinhol(f)) < 0) return -1; AL(f) = (u8)e; W(p) &= ~F_ZF; } else { AL(f) = 0; W(p) |= F_ZF; } return -2;
    case 0x09: for (n = 0; n < 0x10000UL && dx[n] != '$'; n++) if (raushaus(f, dx[n]) < 0) return -1; AL(f) = '$'; return -2;
    case 0x0A: if (!dx[0]) return -2; s = hsft(0); d = dx[1] < dx[0] && dx[2 + dx[1]] == 13 ? dx[1] : 0;
        e = zlesen(f, (char *)dx + 2, dx[0] - 1, (char *)dx + 2, d, s && s->art != 1); if (e < 0) return -1; dx[1] = (u8)e; dx[2 + e] = 13; if (s && s->art != 1) raushaus(f, 13); else caus(13); return -2;
    case 0x0B: AL(f) = (u8)(reinda() ? 0xFF : 0); return -2;
    case 0x0C: while (cda()) cein(); if (AL(f) == 1 || AL(f) == 6 || AL(f) == 7 || AL(f) == 8 || AL(f) == 10) { AH(f) = AL(f); return tu21(f); } AL(f) = 0; return -2;
    case 0x0D: fat_ruhe(-1); for (d = 0; d < ndrv; d++) if (!drv[d].offen) { fat_weg(d); drv[d].da = 0; } return -2;
    case 0x0E: if (lw_da(DL(f))) aktlw = DL(f); AL(f) = (u8)(ndrv < 5 ? 5 : ndrv); return -2;
    case 0x19: AL(f) = aktlw; return -2;
    case 0x1A: setzdta((u16)f->ds, DX(f)); return -2;
    case 0x25: W(AL(f) * 4UL) = DX(f); W(AL(f) * 4UL + 2) = (u16)f->ds; return -2;
    case 0x26: p = PSP(DX(f)); kcpy(p, PSP(cur), 256); D(p + 0x0A) = D(0x22 * 4); D(p + 0x0E) = D(0x23 * 4); D(p + 0x12) = D(0x24 * 4); return -2;
    case 0x29: {
        const char *q = (char *)LIN(f->ds, SI(f)), *q0 = q; u8 *z = LIN(f->es, DI(f)), m[11]; char t[80]; int k = 0, a = AL(f), pk = 0;   /* a: Bit 0 Trenner uebergehen, 1 bis 3 Laufwerk, Name, Endung nur aendern, wenn genannt */
        if (AL(f) & 1) while (*q == ' ' || *q == 9 || *q == ';' || *q == ',' || *q == '=') q++; else while (*q == ' ' || *q == 9) q++;
        AL(f) = 0; if (q[0] && q[1] == ':') { d = gross(q[0]) - 'A'; z[0] = (u8)(d + 1); if (!lw_da(d)) AL(f) = 0xFF; q += 2; } else if (!(a & 2)) z[0] = 0;
        while ((u8)*q > ' ' && *q != '/' && *q != '\\' && *q != ':' && *q != ';' && *q != ',' && *q != '=' && *q != '"' && *q != '<' && *q != '>' && *q != '|' && *q != '+') { if (*q == '.') pk = 1; if (k < 79) t[k++] = *q; q++; }
        t[k] = 0; fat_fcb(t, m); if (!(a & 4) || k && t[0] != '.') kcpy(z + 1, m, 8); if (!(a & 8) || pk) kcpy(z + 9, m + 8, 3); D(z + 12) = 0; for (k = 1; k < 12; k++) if (z[k] == '?' && !AL(f)) AL(f) = 1;
        SI(f) += (u16)(q - q0); return -2; }
    case 0x2A: ticks(); CX(f) = jahr; DH(f) = monat; DL(f) = tag; AL(f) = wtag(); return -2;
    case 0x2B: {
        FRAME r; u16 j = jahr; u8 m = monat, t = tag; if (CX(f) < 1980 || CX(f) > 2099 || DH(f) < 1 || DH(f) > 12) { AL(f) = 0xFF; return -2; }
        jahr = CX(f); monat = DH(f); if (!DL(f) || DL(f) > mtage()) { jahr = j; monat = m; tag = t; AL(f) = 0xFF; return -2; } tag = DL(f);
        fclr(&r); r.eax = 0x0500; CH(&r) = zubcd(jahr / 100); CL(&r) = zubcd(jahr % 100); DH(&r) = zubcd(monat); DL(&r) = zubcd(tag); v86_int(0x1A, &r); AL(f) = 0; return -2; }
    case 0x2C: n = hsek(); CH(f) = (u8)(n / 360000UL); CL(f) = (u8)(n / 6000 % 60); DH(f) = (u8)(n / 100 % 60); DL(f) = (u8)(n % 100); return -2;
    case 0x2D: {
        FRAME r; if (CH(f) > 23 || CL(f) > 59 || DH(f) > 59 || DL(f) > 99) { AL(f) = 0xFF; return -2; }
        n = (CH(f) * 3600UL + CL(f) * 60 + DH(f)) * 100 + DL(f); n = n / 5 - n / 5 * 591 / 6591; if (n > 0x1800AFUL) n = 0x1800AFUL; ticks();
        fclr(&r); r.eax = 0x0100; r.ecx = n >> 16; r.edx = n & 0xFFFF; v86_int(0x1A, &r);
        fclr(&r); r.eax = 0x0300; CH(&r) = zubcd(CH(f)); CL(&r) = zubcd(CL(f)); DH(&r) = zubcd(DH(f)); v86_int(0x1A, &r); AL(f) = 0; return -2; }
    case 0x2E: verify_ = AL(f); return -2;
    case 0x2F: f->es = dtas; BX(f) = dtao; return -2;
    case 0x30: AX(f) = 0x0A07; BX(f) = 0xFD00; CX(f) = 0; return -2;
    case 0x31: beenden(f, AL(f), 3, DX(f) < 6 ? 6 : DX(f)); return -1;
    case 0x33:
        switch (AL(f)) {
        case 0: DL(f) = brk_; return 0; case 1: brk_ = DL(f) & 1; return 0; case 2: d = brk_; brk_ = DL(f) & 1; DL(f) = (u8)d; return 0;
        case 5: DL(f) = (u8)(bootdrv + 1); return 0; case 6: BX(f) = 0x0A07; DX(f) = 0; return 0;
        } AL(f) = 0xFF; return -2;
    case 0x34: f->es = INDOS >> 4; BX(f) = INDOS & 15; return -2;
    case 0x35: f->es = W(AL(f) * 4UL + 2); BX(f) = W(AL(f) * 4UL); return -2;
    case 0x36:
        d = lwnr(DL(f)); if (netzlw(d)) { FRAME r; fclr(&r); r.es = CDSB >> 4; r.edi = d * 88UL; if (netz(0x0C, &r, 0, 0)) { AX(f) = 0xFFFF; return -2; } AX(f) = AX(&r); BX(f) = DX(&r); CX(f) = CX(&r); DX(f) = BX(&r); return -2; }
        if (drv_bereit(d)) { AX(f) = 0xFFFF; return -2; }
        { DRV *v = &drv[d]; u32 fr = fat_frei(d), sp = v->spc, t = v->ncl; while ((t > 0xFFF6 || fr > 0xFFF6) && sp < 64) { t >>= 1; fr >>= 1; sp <<= 1; } if (t > 0xFFF6) t = 0xFFF6; if (fr > 0xFFF6) fr = 0xFFF6;   /* hoechstens 2 GB: mehr ueberlaeuft in alten Programmen */
          AX(f) = (u16)sp; BX(f) = (u16)fr; CX(f) = 512; DX(f) = (u16)t; } return -2;
    case 0x37: if (!AL(f)) DL(f) = '/'; AL(f) = 0; return -2;
    case 0x38: if (DX(f) == 0xFFFF) return 0; land(dx); BX(f) = 49; AX(f) = 49; return 0;
    case 0x39: case 0x3A: if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0) return e; if (wild(pfad)) return 3; if (AH(f) == 0x39 && geraet(pfad)) return 5; if (netzlw(pfad[0] - 'A')) return npfad((u8)(AH(f) == 0x39 ? 3 : 1), pfad); return AH(f) == 0x39 ? fat_mk(pfad) : fat_rm(pfad);
    case 0x3B: if (!*dx) return 3; if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0) return e; if ((e = netzlw(pfad[0] - 'A') ? npfad(5, pfad) : fat_dir(pfad, &n)) != 0) return e; if (kslen(pfad) > 66) return 3; kcpy(CDS(pfad[0] - 'A'), pfad, kslen(pfad) + 1); kcpy(drv[pfad[0] - 'A'].cwd, pfad + 3, kslen(pfad + 3) + 1); return 0;
    case 0x3C: return oeffnen(f, (char *)dx, 1, 2, (u8)(CX(f) & 0x2F));
    case 0x3D: return oeffnen(f, (char *)dx, 0, AL(f), 0);
    case 0x3E: return hzu3e(BX(f));
    case 0x3F: if (!(s = hsft(BX(f)))) return 6; n = s->pos; if ((e = hlesen(f, s, dx, CX(f), &g)) == 0) AX(f) = (u16)g; else s->pos = n; return e;   /* INT 24h kann wiederholen */
    case 0x40: if (!(s = hsft(BX(f)))) return 6; n = s->pos; if ((e = hschreiben(f, s, dx, CX(f), &g)) == 0) AX(f) = (u16)g; else s->pos = n; return e;
    case 0x41: if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0) return e; if (fat_strich) return 3; if (wild(pfad)) return 2; if (netzlw(pfad[0] - 'A')) { SDA[0x24D] = 0x16; return npfad(0x13, pfad); } return fat_del(pfad);
    case 0x42:
        if (!(s = hsft(BX(f)))) return 6; n = (u32)CX(f) << 16 | DX(f); if (AL(f) > 2) return 1;
        if (s->art && s->art != 5) { DX(f) = AX(f) = 0; return 0; } if (s->art == 5) s->size = D(nsft[s - sft] + 17);
        s->pos = AL(f) == 0 ? n : AL(f) == 1 ? s->pos + n : s->size + n; DX(f) = (u16)(s->pos >> 16); AX(f) = (u16)s->pos; return 0;
    case 0x43: if (AL(f) > 1) return 1; if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0) return e; if (fat_strich) return 3; if (wild(pfad)) return 2;
        if (netzlw(pfad[0] - 'A')) { FRAME r; fclr(&r); if (AL(f)) return 5; if ((e = netz(0x0F, &r, pfad, 0)) != 0) return e; AX(f) = CX(f) = AX(&r); return 0; }
        e = fat_attr(pfad, AL(f) ? CX(f) : -1); if (e < 0) return -e; if (!AL(f)) AX(f) = CX(f) = (u16)e; return 0;
    case 0x44:
        switch (AL(f)) {
        case 0: if (!(s = hsft(BX(f)))) return 6; AX(f) = DX(f) = angabe(s); return 0;
        case 1: if (!(s = hsft(BX(f)))) return 6; if (!s->art) return 1; s->attr = DL(f) & 0x20; return 0;
        case 6: if (!(s = hsft(BX(f)))) return 6; AL(f) = (u8)(s->art == 1 ? (cda() || zp < zl ? 0xFF : 0) : s->art || s->pos < s->size ? 0xFF : 0); return 0;
        case 7: if (!hsft(BX(f))) return 6; AL(f) = 0xFF; return 0;
        case 8: d = lwnr(BL(f)); if (netzlw(d)) return 1; if (!drv_gibt(d)) return 15; AX(f) = (u16)(TAUSCH(drv[d].bios) ? 0 : 1); return 0;
        case 9: d = lwnr(BL(f)); if (netzlw(d)) { DX(f) = 0x1000; return 0; } if (!drv_gibt(d)) return 15; DX(f) = (u16)(WL(drv[d].bios) ? 0x0842 : drv[d].bios & 0x80 ? 2 : 0); return 0;
        case 10: if (!hsft(BX(f))) return 6; DX(f) = 0; return 0;
        case 11: return 0;                        /* Wiederholungen bei Zugriffskonflikten: hier greift immer nur einer zu */
        case 13: case 17:                         /* Blockgeraet: Parameter, Spuren, Kennung */
            d = lwnr(BL(f)); if (netzlw(d)) return 1; if (!drv_gibt(d)) return 15; if ((CH(f) & 0xBF) != 8) return 1;
            if (AL(f) == 17) return CL(f) == 0x40 || CL(f) == 0x60 || CL(f) == 0x42 || CL(f) == 0x62 || CL(f) == 0x41 || CL(f) == 0x61 || CL(f) == 0x46 || CL(f) == 0x66 ? 0 : 1;
            return ioctl_blk(d, CL(f), CH(f) == 0x48, dx);
        case 14: case 15:                         /* ein Laufwerk, zwei Buchstaben */
            d = lwnr(BL(f)); if (netzlw(d)) { AL(f) = 0; return 0; } if (!drv_gibt(d)) return 15; if (d > 1 || !fat_einlw()) { AL(f) = 0; return 0; }
            if (AL(f) == 15) fat_phantom(d); AL(f) = (u8)(phantom + 1); return 0;
        } return 1;
    case 0x45: if (!(s = hsft(BX(f)))) return 6; if ((d = hfrei()) < 0) return 4; jft(cur)[d] = (u8)(s - sft); s->ref++; AX(f) = (u16)d; return 0;
    case 0x46: if (!(s = hsft(BX(f))) || CX(f) >= jn(cur)) return 6; if (BX(f) == CX(f)) return 0; if (hsft(CX(f))) hzu(CX(f)); jft(cur)[CX(f)] = (u8)(s - sft); s->ref++; return 0;
    case 0x47: d = lwnr(DL(f)); if (!lw_da(d)) return 15; p = LIN(f->ds, SI(f)); kcpy(p, drv[d].cwd, kslen(drv[d].cwd) + 1); AX(f) = 0x100; return 0;
    case 0x48: if ((e = mhol(BX(f), cur, &w, &w2)) != 0) { BX(f) = w2; return e; } AX(f) = w; return 0;
    case 0x49: if (!(p = mfind((u16)f->es))) return 9; W(p + 1) = 0; return msammeln();
    case 0x4A: if ((e = mgroesse((u16)f->es, BX(f), &w)) != 0) { if (e == 8) BX(f) = w; return e; } return 0;
    case 0x4B: return ausfuehren(f, (char *)dx, LIN(f->es, BX(f)), AL(f));
    case 0x4C: beenden(f, AL(f), 0, 0); return -1;
    case 0x4D: AX(f) = retcode; retcode = 0; return 0;
    case 0x4E:
        if (!*dx) return 2; if (!wild((char *)dx) && geraet((char *)dx)) return gersuche((char *)dx, LIN(dtas, dtao));
        if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0) return e; if (fat_strich) return 3; return suche(LIN(dtas, dtao), 1, CL(f));
    case 0x4F: return suche(LIN(dtas, dtao), 0, 0);
    case 0x50: setzpsp(BX(f)); return -2;
    case 0x51: case 0x62: BX(f) = cur; return -2;
    case 0x52: listen(); f->es = SYSV >> 4; BX(f) = SYSV & 15; return -2;
    case 0x54: AL(f) = verify_; return -2;
    case 0x55: pspneu(DX(f), SI(f), cur); W(PSP(DX(f)) + 0x2C) = W(PSP(cur) + 0x2C); setzpsp(DX(f)); return -2;
    case 0x56: if ((e = name(f, (u16)f->ds, DX(f), pfad)) != 0 || (e = name(f, (u16)f->es, DI(f), pfad2)) != 0) return e; if (wild(pfad) || wild(pfad2)) return 2; if (geraet(pfad2)) return 5; if (netzlw(pfad[0] - 'A')) { FRAME r; fclr(&r); return netz(0x11, &r, pfad, pfad2); } return fat_ren(pfad, pfad2);
    case 0x57: if (!(s = hsft(BX(f)))) return 6; if (!AL(f)) { CX(f) = s->zeit; DX(f) = s->datum; return 0; } if (AL(f) > 1) return 1; s->zeit = CX(f); s->datum = DX(f); if (s->neu != 3) s->neu = 2; return 0;
    case 0x58:
        switch (AL(f)) { case 0: AX(f) = strat; return 0; case 1: if ((BL(f) & 0x3F) > 2 || BL(f) >= 0xC0) return 1; strat = BL(f); return 0; case 2: AL(f) = 0; return 0; } return 1;
    case 0x59: AX(f) = lasterr; p = (u8 *)fehlart(lasterr); BX(f) = (u16)(p[1] << 8 | p[2]); CH(f) = p[3]; return -2;
    case 0x5D: if (AL(f) == 6) { f->ds = SDAB >> 4; SI(f) = 0; CX(f) = 0x7A0; DX(f) = 0x18; return 0; } if (AL(f) == 10) { lasterr = W(dx); return 0; } return 1;   /* 10: Fehler fuer 59h setzen */
    case 0x5E: if (AL(f)) return 1; kset(dx, ' ', 15); dx[15] = 0; CX(f) = 0; return 0;   /* Rechnername: keiner */
    case 0x5F: if (AL(f) == 7 && lw_da(DL(f))) return 0; return AL(f) == 7 ? 15 : 1;   /* Laufwerk einschalten: ist es immer */
    case 0x5A: {
        char *z = (char *)dx; int l = (int)kslen(z), i; n = ticks(); if (l && z[l - 1] != '\\' && z[l - 1] != '/') z[l++] = '\\';
        for (g = 0; g < 100; g++, n++) { for (i = 0; i < 8; i++) z[l + i] = (char)('A' + ((n >> (i * 4)) & 15)); z[l + 8] = 0; e = oeffnen(f, z, 2, 2, (u8)(CX(f) & 0x27)); if (e != 80) return e; } return 80; }
    case 0x5B: return oeffnen(f, (char *)dx, 2, 2, (u8)(CX(f) & 0x2F));
    case 0x60:
        if ((e = name(f, (u16)f->ds, SI(f), pfad)) != 0) return e; p = LIN(f->es, DI(f));
        for (n = g = 0, e = 0; (p[g] = pfad[n]) != 0 && g < 126; n++) {   /* * wird zu ? bis zum Ende von Name oder Endung */
            if (pfad[n] == '\\') { e = 0; g++; } else if (pfad[n] == '.') { e = 9; g++; } else if (pfad[n] != '*') { e++; g++; } else { d = e < 9 ? 8 : 12; while (e < d && g < 126) { p[g++] = '?'; e++; } while (pfad[n + 1] && pfad[n + 1] != '.' && pfad[n + 1] != '\\') n++; }
        }
        p[g] = 0; return 0;
    case 0x63: return 1;
    case 0x65:
        if (AL(f) == 0x20) { DL(f) = gross(DL(f)); return 0; }
        if (AL(f) == 0x21) { for (n = 0; n < CX(f); n++) dx[n] = gross(dx[n]); return 0; }
        if (AL(f) == 0x22) { for (; *dx; dx++) *dx = gross(*dx); return 0; }
        if (AL(f) == 1) { p = LIN(f->es, DI(f)); if (CX(f) < 41) return 1; p[0] = 1; W(p + 1) = 38; W(p + 3) = 49; W(p + 5) = 437; land(p + 7); CX(f) = 41; return 0; }
        if (AL(f) == 0x23) { d = gross(DL(f)); AX(f) = (u16)(d == 'J' || d == 'Y' ? 1 : d == 'N' ? 0 : 2); return 0; }
        if (AL(f) >= 2 && AL(f) <= 7 && AL(f) != 3) {   /* Tabellen im unteren Speicher, siehe nls() */
            static const u16 lage[6] = { 0, 0, 0, 130, 158, 154 }; if (CX(f) < 5) return 1; p = LIN(f->es, DI(f)); p[0] = AL(f); W(p + 1) = (u16)(NLSB & 15) + lage[AL(f) - 2]; W(p + 3) = NLSB >> 4; CX(f) = 5; return 0; }
        return 1;
    case 0x66: if (AL(f) == 1) { BX(f) = DX(f) = 437; } return 0;
    case 0x67:
        w = (u16)jn(cur); if (BX(f) <= w) return 0;
        if ((e = mhol((u16)((BX(f) + 15) >> 4), cur, &w2, 0)) != 0) return e;
        p = LIN(w2, 0); kset(p, 0xFF, (BX(f) + 15) & ~15); kcpy(p, jft(cur), w); { u8 *q = PSP(cur); if (W(q + 0x36) != cur && (p = mfind(W(q + 0x36))) != 0) W(p + 1) = 0; W(q + 0x32) = BX(f); W(q + 0x34) = 0; W(q + 0x36) = w2; } return 0;
    case 0x68: case 0x6A: if (!(s = hsft(BX(f)))) return 6; return s->art ? 0 : (e = drv_bereit(s->drv)) != 0 || (e = fat_close(s)) != 0 ? e : fat_flush(s->drv);
    case 0x69: if (AL(f)) return 1; d = lwnr(BL(f)); if ((e = drv_bereit(d)) != 0) return e; W(dx) = 0; D(dx + 2) = drv[d].serial; kcpy(dx + 6, "NO NAME    ", 11); kcpy(dx + 17, drv[d].ft == 12 ? "FAT12   " : drv[d].ft == 16 ? "FAT16   " : "FAT32   ", 8); return 0;
    case 0x6C: {
        char *z = (char *)LIN(f->ds, SI(f)); u8 m = BL(f), a = (u8)(CX(f) & 0x27); w = DX(f); e = oeffnen(f, z, 0, m, 0);
        if (!e) { if ((w & 15) == 1) { CX(f) = 1; return 0; } hzu(AX(f)); if (!(w & 15)) return 80; e = oeffnen(f, z, 1, m, a); if (!e) CX(f) = 3; return e; }
        if (e != 2 || !(w & 0x10)) return e; e = oeffnen(f, z, 1, m, a); if (!e) CX(f) = 2; return e; }
    case 0x71: AX(f) = 0x7100; setcf(f, 1); return -2;
    case 0x73:
        if (AL(f) == 3) {
            DRV *v; if ((e = fat_pfad((char *)dx, pfad)) != 0) return e; if (netzlw(pfad[0] - 'A')) return 1; if ((e = drv_bereit(pfad[0] - 'A')) != 0) return e; v = &drv[pfad[0] - 'A'];
            p = LIN(f->es, DI(f)); kset(p, 0, 44); W(p) = 44; D(p + 4) = v->spc; D(p + 8) = 512; D(p + 12) = D(p + 28) = fat_frei(pfad[0] - 'A'); D(p + 16) = D(p + 32) = v->ncl; D(p + 20) = D(p + 12) * v->spc; D(p + 24) = v->ncl * v->spc; return 0;
        }
        if (AL(f) == 2) { d = lwnr(DL(f)); if (netzlw(d)) return 15; if (CX(f) < 63) return 24; if ((e = drv_bereit(d)) != 0) return e; p = LIN(f->es, DI(f)); W(p) = 61; dpb_bau(d, p + 2); return 0; }
        if (AL(f) == 4) { d = lwnr(DL(f)); if (!drv_gibt(d)) return 15; fat_ruhe(d); fat_weg(d); drv[d].da = 0; return 0; }
        if (AL(f) == 5) { d = lwnr(DL(f)); if (CX(f) != 0xFFFF) return 1; if ((e = drv_bereit(d)) != 0 && e != 26 && (e == 21 || !drv[d].spt)) return e;   /* 26: unformatiert darf roh gelesen und beschrieben werden */
            return absolut(d, LIN(f->ds, BX(f)), SI(f) & 1); }
        AX(f) = 0x7300; setcf(f, 1); return -2;
    }
    if (AH(f) == 0x1F || AH(f) == 0x32) {
        d = AH(f) == 0x1F ? aktlw : lwnr(DL(f)); AL(f) = 0xFF; if (netzlw(d) || drv_bereit(d)) return -2;
        dpb_bau(d, (u8 *)DPBB); f->ds = DPBB >> 4; BX(f) = DPBB & 15; AL(f) = 0; return -2; }
    if (AH(f) == 0x1B || AH(f) == 0x1C) {         /* wie 36h, dazu die Kennung des Datentraegers */
        d = AH(f) == 0x1B ? aktlw : lwnr(DL(f)); AL(f) = 0xFF; if (netzlw(d)) return -2; if (drv_bereit(d)) return -2;
        { DRV *v = &drv[d]; u32 sp = v->spc, t = v->ncl; while (t > 0xFFF6 && sp < 64) { t >>= 1; sp <<= 1; } if (t > 0xFFF6) t = 0xFFF6; dpb_bau(d, (u8 *)DPBB); AL(f) = (u8)sp; CX(f) = 512; DX(f) = (u16)t; }
        f->ds = DPBB >> 4; BX(f) = (DPBB & 15) + 0x17; return -2; }
    if (AH(f) == 0x18 || AH(f) >= 0x1D && AH(f) <= 0x20 || AH(f) == 0x61 || AH(f) == 0x6B || AH(f) > 0x6C) { AL(f) = 0; return -2; }   /* gibt es auch bei DOS nicht */
    kprintf("K32: INT 21h AX=%x fehlt (PSP %x)\n", AX(f), cur); return 1;
}

static int kritfest(u8 a) { return a <= 0x0C || a == 0x25 || a >= 0x2A && a <= 0x2D || a == 0x30 || a >= 0x33 && a <= 0x35 || a == 0x50 || a == 0x51 || a == 0x59 || a == 0x62 || a == 0x64 || a == 0x65; }   /* darf ein Behandler von INT 24h rufen */
static int strgfest(u8 a) { return !a || a == 6 || a == 7 || a > 12 && !brk_ || a == 0x31 || a == 0x33 || a == 0x4C || a == 0x4D || a == 0x50 || a == 0x51 || a == 0x59 || a == 0x62 || a == 0x64; }   /* hier wird nicht nach Strg+C gesehen; BREAK ON: bei allen anderen */
static void fertig(FRAME *f, int e)               /* Ergebnis von tu21() an das Programm */
{
    druckab = 0; if (AH(f) == 0x3E && e >= 19 && e <= 31) { nurfrei = 1; hzu(BX(f)); nurfrei = 0; }   /* nicht wiederholt: das Handle ist trotzdem zu */
    if (e > 0) { lasterr = (u16)e; if (istfcb(AH(f))) { AL(f) = (u8)(AH(f) == 0x14 || AH(f) == 0x15 || AH(f) >= 0x21 && AH(f) != 0x23 ? 1 : 0xFF); return; } AX(f) = (u16)e; setcf(f, 1); } else if (!e) setcf(f, 0);
}
/* Geraetefehler: INT 24h laeuft nicht als Aufruf des Kerns, sondern wie INT 23h auf dem Stapel des Programms, darueber dessen Register und sein INT 21h. Der
 * Behandler darf also auch "IP, CS, Flags weg, neun Register holen, IRET". Mit IRET geht es ueber S_24R nach entscheid() */
static u16 ss24, sp24; static u8 e24, halb24, halbneu; static u32 druck24;   /* halbneu, druck24 gelten nur fuer den wiederholten Aufruf, nicht fuer Aufrufe des Behandlers oder aus Interrupts */
static void entscheid(FRAME *f, u8 a)             /* Antwort: 1 wiederholen, 2 beenden, sonst Fehler melden */
{
    KRIT = in24 = 0; f->cs = STUBS >> 4; f->fl = F_VM | 0x3002; f->eip = S_21 * 4;
    if (a == 1) { halbneu = (u8)(halb24 | 0x80); return; } druckab = 0; if (a == 2) { beenden(f, 0, 2, 0); return; }
    f->eip++; fertig(f, e24);
}
void dos_24(FRAME *f)
{
    u8 a = AL(f); if (!in24 || (u16)f->ss != ss24 || (u16)f->esp != sp24) { dos_sturz(f, "Sprung in den Kern", 0); return; } regzu(f); entscheid(f, a);
}
static void frage24(FRAME *f, int e, int wr, u8 halb)
{
    static const char ger[] = "AUX     PRN     "; u16 ax = (u16)(0x1800 | wr << 8 | (letztlw < 0 ? 0 : letztlw)), kopf_ = (SYSV & 15) + 0x22, seg = SYSV >> 4; u8 *m; u8 *indos = (u8 *)INDOS, w;
    if (gerfehl) {                                /* kein Laufwerk: Bit 7, BP:SI nennt das Geraet */
        m = (u8 *)GERK; kset(m, 0, 18); m[18] = 0xCB; D(m) = 0xFFFFFFFFUL; W(m + 4) = 0x8000; W(m + 6) = W(m + 8) = 18; kcpy(m + 10, ger + ((gerfehl & 15) - 3) * 8, 8); if (gerfehl >> 4) { kcpy(m + 10, (gerfehl & 15) == 4 ? "LPT" : "COM", 3); m[13] = (u8)('1' + (gerfehl >> 4)); }
        ax |= 0x8000; seg = GERK >> 4; kopf_ = GERK & 15;
    }
    lasterr = (u16)e; e24 = (u8)e; halb24 = halb; druck24 = druckab; in24 = KRIT = 1; ss24 = (u16)f->ss; sp24 = (u16)(f->esp - 18);
    if (dpmi_psp() == cur) {                      /* Behandler im Schutzmodus (0205h) zuerst */
        FRAME r; fclr(&r); r.eax = ax; r.edi = e - 19; r.ebp = seg; r.esi = kopf_; r.fl = F_VM; w = *indos; *indos = 0; if (dpmi_irq(&r, 0x24)) { *indos = w; entscheid(f, AL(&r)); return; } *indos = w;
    }
    *(u16 *)&f->esp -= 24; m = LIN(f->ss, f->esp); W(m) = S_24R * 4; W(m + 2) = STUBS >> 4; W(m + 4) = F_IF | 0x3002;
    AX(f) = ax; DI(f) = (u16)(e - 19); BP(f) = seg; SI(f) = kopf_; f->fl &= ~(u32)(F_IF | F_TF); f->eip = W(0x24 * 4); f->cs = W(0x24 * 4 + 2);
}
void int21(FRAME *f)
{
    int e, w, neu = 0, auf = 0; u8 a = AH(f), halb = 0; druckab = 0;
    if (halbneu && (u16)f->ss == ss24 && (u16)f->esp == (u16)(sp24 + 18)) { halb = (u8)(halbneu & 0x7F); druckab = druck24; halbneu = 0; }
    if (KRIT && !kritfest(a)) KRIT = 0;           /* wie DOS: das Programm ist aus INT 24h herausgesprungen; sonst schriebe der Kern bis zu seinem Ende nichts mehr */
    if (in24 && !KRIT && (u16)f->ss == ss24 && (u16)f->esp >= sp24) in24 = 0;   /* sicher heraus: sein Stapel ist abgeraeumt. Sonst wird nicht noch einmal gefragt */
    if (a != 0x33 && a != 0x50 && a != 0x51 && a != 0x62 && a != 0x64) auf = regauf(f);
    if (fat_wart) v86_sammeln(1); if (ki.wahl & 0x200) dos_probe();
    if (!strgfest(a) && strgc()) { abbruch(f); return; }
    for (;;) {
        letztlw = -1; gerfehl = 0; fat_halb = 0; falschd = 0; w = a == 0x15 || a == 0x16 || a == 0x22 || a == 0x28 || a == 0x40 || a == 0x3C || a == 0x39 || a == 0x41 || a == 0x56 || a == 5;
        if (halb) { letztlw = halb - 1; e = fat_flush(halb - 1); } else e = tu21(f);   /* halb: getan ist es schon, nur das Schreiben fehlte noch */
        if (e == 34 && falschd) continue;         /* die Diskette des anderen Buchstabens lag drin: nichts ist verloren, drv_bereit() fragt jetzt nach der richtigen */
        if (e == 34 && !neu && a != 0x3E && a != 0x3F && a != 0x40 && a != 0x68 && a != 0x6A) { neu = 1; continue; }   /* andere Diskette, der Name gilt auch dort */
        break;
    }
    if (e >= 19 && e <= 31 && !in24 && !sturz && letztlw >= 0 && letztlw < ndrv) drv[letztlw].sfehl = 0;   /* jetzt erfaehrt es das Programm */
    if (e < 19 || e > 31 || in24 || letztlw == -2 || sturz || !auf) { fertig(f, e); return; }   /* Netzlaufwerke melden selbst */
    frage24(f, e, w, (u8)(a == 0x39 || a == 0x3A || a == 0x41 || a == 0x43 || a == 0x56 ? fat_halb : 0));   /* RD2 merkt sich dort die Nummer und antwortet mit "Fehler melden" */
}
/* CALL 5 wie bei CP/M: CL = Funktion bis 24h. Auf dem Stapel: weiter Ruecksprung (dessen CS gilt), darueber der nahe des Programms */
void dos_c5(FRAME *f)
{
    u8 *m = LIN(f->ss, f->esp); W(m) = W(m + 4); W(m + 4) = (u16)(f->fl | F_IF | 0x3002); f->cs = STUBS >> 4; f->fl = F_VM | 0x3002;
    if (CL(f) > 0x24) { AL(f) = 0; f->eip = S_21 * 4 + 1; return; } AH(f) = CL(f); f->eip = S_21 * 4;
}
u32 dos_par(u16 seg) { u8 *m = mfind(seg); return m ? W(m + 3) : 0; }
int dos_hol(u16 par, u16 *seg, u16 *gr) { return mhol(par, cur, seg, gr); }
int dos_frei(u16 seg) { u8 *p = mfind(seg); if (!p) return 9; W(p + 1) = 0; return msammeln(); }
int dos_gr(u16 seg, u16 par, u16 *gr) { return mgroesse(seg, par, gr); }
u16 dos_psp(void) { return cur; }
void int20(FRAME *f) { beenden(f, 0, 0, 0); }
void int27(FRAME *f) { beenden(f, 0, 3, (u16)((DX(f) + 15UL) >> 4)); }
void int2526(FRAME *f, int wr)
{
    u8 pk[10], *p = LIN(f->ds, BX(f)); int d = AL(f), e;
    if (CX(f) != 0xFFFF) { D(pk) = DX(f); W(pk + 4) = CX(f); W(pk + 6) = BX(f); W(pk + 8) = (u16)f->ds; p = pk; }
    f->fl |= W(LIN(f->ss, (u16)f->esp + 4)) & F_IF;   /* zurueck geht es mit RETF: die Sperre des INT-Befehls hebt sonst niemand auf */
    e = drv_bereit(d); if (e == 26) e = 0;   /* unformatiert darf roh gelesen werden */
    if (!e) e = absolut(d, p, wr); else if (drv_gibt(d)) drv[d].sfehl = 0;
    if (e) { AX(f) = (u16)(e == 19 ? 0x0300 : e == 21 ? 0x8002 : e == 15 ? 0x0101 : 0x0408); f->fl |= F_CF; } else { AX(f) = 0; f->fl &= ~(u32)F_CF; }
}
void int2f(FRAME *f)
{
    if (AH(f) == 0xD7) { setcf(f, kdrv_api(f, LIN(f->ds, SI(f)), LIN(f->es, DI(f)))); return; }
    if (kdrv_2fda(AH(f))) { setcf(f, kdrv_2f(f, LIN(f->ds, DX(f)), LIN(f->ds, SI(f)), LIN(f->es, DI(f)), W(LIN(f->ss, (u16)f->esp + 4)) & F_CF)); return; }
    switch (AX(f)) {
    case 0x4300: if (!ohnexms) AL(f) = 0x80; break;
    case 0x4310: f->es = STUBS >> 4; BX(f) = 0x80; break;
    case 0x1687: if (!ohnexms) dpmi_melden(f); break;
    case 0x1680: v86_wait(); AL(f) = 0; break;    /* wartet und stellt den Interrupt gleich zu */
    case 0x4A01: case 0x4A02: BX(f) = 0; f->es = 0xFFFF; DI(f) = 0xFFFF; break;   /* HMA gehoert keinem DOS */
    }                                             /* alles andere unveraendert zurueck = nicht vorhanden */
}
void landruf(FRAME *f) { AL(f) = gross(AL(f)); }

/* ---- Start: CONFIG.SYS, dann ein Programm nach dem anderen ---- */
static u8 cfg[4097]; static u32 cp; static int shell, abstuerze; static char shz[160]; static u8 *envp; static u32 envn;
static int gleich(const char *a, const char *b) { while (*b) { if (gross(*a) != (u8)*b) return 0; a++; b++; } return 1; }
static int starte(FRAME *f, char *z)              /* Zeile "PFAD PARAMETER" */
{
    static u8 pb[22]; char *a = z; u8 *q = LIN(wurzel, 0x100), c; u32 n; int e;
    while (*a && *a != ' ' && *a != 9 && *a != '/') a++;
    c = *a; *a = 0; kcpy(pfad2, z, kslen(z) + 1); *a = c;
    n = kslen(a); if (n > 126) n = 126;
    q[0] = (u8)n; kcpy(q + 1, a, n); q[n + 1] = 13;
    kset(pb, 0, 22); W(pb + 2) = 0x100; W(pb + 4) = wurzel; W(pb + 6) = W(pb + 10) = 0x5C; W(pb + 8) = W(pb + 12) = wurzel;
    kprintf("K32: starte %s%s\n", pfad2, a);
    e = ausfuehren(f, pfad2, pb, 0);
    if (e != -1) { kprintf("K32: %s: Fehler %d\n", pfad2, e); sagen("RD2-Kern: "); sagen(pfad2); sagen(" startet nicht\n"); }
    return e;
}
static void geraetezeile(char *z)                 /* DEVICE=NAME.K32: Kerntreiber. DOS-Treiber (.SYS) laedt dieser Kern noch nicht */
{
    static char u[160]; u32 i, p = 0; int e; while (*z && *z != '=') z++; if (*z) z++; while (*z == ' ') z++;
    for (i = 0; z[i] && z[i] != ' ' && z[i] != 9; i++) if (z[i] == '\\' || z[i] == '/' || z[i] == ':') p = i + 1;
    if (i - p == 7 && gleich(z + p, "USB.K32") && kdrv_geladen("USB.K32")) return;
    if (i - p == 9 && gleich(z + p, "RDUSB.SYS") && kslen(z) < sizeof u) {   /* DOS-Treiber fuer USB: hier uebernimmt USB.K32 daneben, mit denselben Parametern */
        if (kdrv_geladen("USB.K32")) return;
        kcpy(u, z, p); kcpy(u + p, "USB.K32", 7); kcpy(u + p + 7, z + i, kslen(z + i) + 1); if ((e = kdrv_lade(u)) == 0) return;
        kprintf("K32: %s: Fehler %d\n", u, e); sagen(e == 2 || e == 3 ? "RD2-Kern: USB.K32 fehlt neben RDUSB.SYS, kein USB-Speicher\n" : "RD2-Kern: USB.K32 nicht geladen, kein USB-Speicher\n"); return;
    }
    if (i > 4 && gleich(z + i - 4, ".K32")) { if ((e = kdrv_lade(z)) != 0) { kprintf("K32: %s: Fehler %d\n", z, e); sagen("RD2-Kern: Treiber nicht geladen: "); sagen(z); sagen("\n"); } }
    else kprintf("K32: nicht geladen: %s\n", z);
}
static u32 probet, probei; static u8 probean;     /* Takt und Zahl der Zeitgeber-Interrupts beim Start der Oberflaeche; verbleibende Versuche, 0 = noch nicht gestartet */
/* Der Lader hat diesen Kern auf Probe gestartet (docs/KERN32.md): Ruft die Oberflaeche nach 10 s noch DOS, hat er bestanden. Der Vermerk faellt weg,
 * sonst naehme der Lader beim naechsten Mal den vorigen Kern. Als Lebenszeichen gelten auch HLT und Fragen nach Taste oder Maus: Einrichtung und
 * Schreibtisch warten ohne DOS (V86.C). Zwei Uhren: Die BIOS-Uhr kann jemand stellen, den Zeitgeber ein Programm schneller laufen lassen.
 * Laeuft auch mitten in einem DOS-Aufruf (v86_wait): dessen Angaben fuer INT 24h bleiben */
int dos_bewaehrt(void)
{
    u32 n = *(volatile u32 *)0x46C, t = n - probet; if (n < probet) t += 0x1800B0;   /* Mitternacht */
    return ki.wahl & 0x200 && probean && t >= 182 && irq0 - probei >= 182;
}
void dos_probe(void)
{
    static char z[] = "C:\\RDKERN.TST"; int e, l = letztlw, h = fat_halb; u8 g = gerfehl, d = falschd;
    if (!dos_bewaehrt() || !v86_frei()) return;
    z[0] = (char)('A' + bootdrv); ++*(u8 *)INDOS; e = fat_del(z); --*(u8 *)INDOS; letztlw = l; fat_halb = h; gerfehl = g; falschd = d;
    if (!e || e == 2 || !--probean) { ki.wahl &= ~0x200UL; kprintf("K32: neuer Kern bestaetigt%s\n", e && e != 2 ? ", Vermerk bleibt" : ""); }
    else { probet = *(volatile u32 *)0x46C; probei = irq0; }           /* in 10 s noch einmal */
}
int dos_next(FRAME *f)                            /* 0: hierher gesprungen, waehrend ein Programm laeuft */
{
    char *z; static const char *leer = " \t"; (void)leer; if (cur != wurzel) return 0;
    cur = wurzel; f->ss = wurzel; f->esp = 0x3FA;
    W(LIN(wurzel, 0x3FA)) = S_NEXT * 4; W(LIN(wurzel, 0x3FC)) = STUBS >> 4; W(LIN(wurzel, 0x3FE)) = 0x3202;
    if (retcode) kprintf("K32: Ende mit %x\n", retcode);
    while (cfg[cp]) {
        z = (char *)cfg + cp; while (cfg[cp] && cfg[cp] != 10 && cfg[cp] != 13) cp++;
        while (cfg[cp] == 10 || cfg[cp] == 13) cfg[cp++] = 0;
        while (*z == ' ' || *z == 9 || *z == '!' || *z == '?' || *z >= '0' && *z <= '9') z++;
        if (gleich(z, "SET ")) { u32 n; z += 4; n = kslen(z) + 1; if (envn + n < 1000) { kcpy(envp + envn, z, n); envn += n; envp[envn] = 0; } continue; }
        if (gleich(z, "RDKERN=NOXMS")) { ohnexms = 1; continue; }
        if (!gleich(z, "INSTALL") && !gleich(z, "SHELL")) { if (gleich(z, "DEVICE")) geraetezeile(z); continue; }
        { int sh = gleich(z, "SHELL"); while (*z && *z != '=') z++; if (*z) z++; while (*z == ' ') z++;
          if (sh) { if (kslen(z) < sizeof shz) kcpy(shz, z, kslen(z) + 1); continue; } }
        if (starte(f, z) == -1) return 1;
    }
    if (shell && sturzzahl) {                     /* die Oberflaeche ist abgestuerzt: neu starten, nach dreimal nur noch die Eingabe */
        kputs("K32: Oberflaeche abgestuerzt\n"); if (++abstuerze > 3) kcpy(shz, "C:\\COMMAND.COM /P", 18); if (abstuerze > 3) shz[0] = (char)('A' + bootdrv); if (abstuerze < 7) shell = 0;
    }
    sturzzahl = 0;
    if (shell++) { sagen("\nDie Oberflaeche ist beendet. Taste startet neu.\n"); while (cda()) cein(); cein(); v86_sichern(); kdrv_ende(1); W(0x472) = 0x1234; for (;;) { k_outb(0x64, 0xFE); k_idle(); } }
    if (!shz[0]) { DENT t; kcpy(shz, "C:\\RD2\\RD2.EXE /P", 19); shz[0] = (char)('A' + bootdrv); fat_pfad("\\RD2\\RD2.EXE", pfad); if (fat_such(pfad, &t)) { kcpy(shz, "C:\\COMMAND.COM /P", 18); shz[0] = (char)('A' + bootdrv); } }
    if (!probean) { probean = 5; probet = *(volatile u32 *)0x46C; probei = irq0; }
    { static char s2[160]; kcpy(s2, shz, sizeof s2); if (starte(f, s2) == -1) return 1; }
    sagen("Keine Oberflaeche gefunden (SHELL= in CONFIG.SYS). Diskette wechseln, Taste druecken.\n"); cein(); shell = 0;
    f->cs = STUBS >> 4; f->eip = S_NEXT * 4; f->fl = F_VM | 0x3202; return 1;
}
static void nls(void)                             /* 65h: Grossschreibung (128), Trennzeichen (22), DBCS (0), Sortierung (256), je mit Laenge davor */
{
    static const u8 trenn[] = { 22, 0, 1, 0, 255, 0, 0, 32, 2, 14, '.', '"', '/', '\\', '[', ']', ':', '|', '<', '>', '+', '=', ';', ',' };
    static const u8 sort[] = "CUEAAAACEEEIIIAAEAAOOOUUYOU$$$$$AIOUNN\xA6\xA7?\xA9\xAA\xAB\xAC!\"\"";
    u8 *p = (u8 *)NLSB; int i; W(p) = 128; for (i = 0; i < 128; i++) p[2 + i] = gross((u8)(128 + i)); kcpy(p + 130, trenn, 24); D(p + 154) = 0; p += 158;
    W(p) = 256; for (i = 0; i < 256; i++) p[2 + i] = (u8)(i < 128 ? gross((u8)i) : i < 176 ? sort[i - 128] : i == 225 ? 'S' : i);
}
void dos_init(void)
{
    u8 *s = (u8 *)SYSV, *m = MB(MCB0); int i; nls();
    kset(SDA, 0, 0x7A0); kset(CDS(0), 0, 26 * 88);
    m[0] = 'Z'; W(m + 1) = 0; W(m + 3) = (u16)(ki.conv * 64 - MCB0 - 1); kset(m + 5, 0, 11);
    W(s - 2) = MCB0; D(s) = D(s + 4) = D(s + 8) = 0xFFFFFFFFUL; W(s + 0x10) = 512; D(s + 0x12) = D(s + 0x16) = D(s + 0x1A) = 0xFFFFFFFFUL;
    s[0x21] = 26; D(s + 0x22) = 0xFFFFFFFFUL; W(s + 0x26) = 0x8004; W(s + 0x28) = W(s + 0x2A) = 0x60; kcpy(s + 0x2C, "NUL     ", 8);
    uhr_init(); lw_suchen(); s[0x20] = (u8)ndrv; aktlw = (u8)bootdrv; D(s + 0x16) = (u32)(CDSB >> 4) << 16;
    for (i = 0; i < 3; i++) if (*(u16 *)(0x408 + i * 2)) { FRAME r; fclr(&r); r.eax = 0x0100; r.edx = i; v86_int(0x17, &r); }   /* wie DOS: Drucker zuruecksetzen */
    for (i = 0; i < 26; i++) { u8 *c = CDS(i); c[0] = (u8)('A' + i); c[1] = ':'; c[2] = '\\'; W(c + 67) = (u16)(i < ndrv ? 0x4000 : 0); D(c + 69) = D(c + 73) = 0xFFFFFFFFUL; W(c + 79) = 2; }
    for (i = 0; i < 3; i++) { sft[i].ref = 1; sft[i].mode = 2; sft[i].art = (u8)(i ? i == 1 ? 3 : 4 : 1); }
    mhol(WGR, 0, &wurzel, 0); W(mfind(wurzel) + 1) = wurzel; pspneu(wurzel, (u16)(wurzel + WGR), 0); W(PSP(wurzel) + 0x16) = wurzel;
    { u8 *j = jft(wurzel); j[0] = j[1] = j[2] = 0; j[3] = 1; j[4] = 2; sft[0].ref = 3; }
    setzpsp(wurzel); setzdta(wurzel, 0x80);
    { u16 e; mhol(64, wurzel, &e, 0); envp = LIN(e, 0); kset(envp, 0, 1024); kcpy(envp, "PATH=.", 7); envn = 7; W(PSP(wurzel) + 0x2C) = e; }
}
void dos_start(void)
{
    FRAME f; SFT *s = sfrei(); u32 g = 0; int e;
    s->mode = 0; e = fat_pfad("\\FDCONFIG.SYS", pfad); if (!e) e = fat_open(pfad, s);
    if (e) { fat_pfad("\\CONFIG.SYS", pfad); e = fat_open(pfad, s); }
    if (!e) { s->ref = 1; fat_read(s, cfg, 4096, &g); szu(s); } else kprintf("K32: CONFIG.SYS: %d\n", e);
    for (e = 0; e < (int)g; e++) if (cfg[e] == 26 || !cfg[e]) { cfg[e] = 0; break; } else if ((!e || cfg[e - 1] == 10) && gleich((char *)cfg + e, "RDKERN=COM1")) k_com1();
    for (e = 2; e < ndrv; e++) if (fat_unsauber(e)) { kprintf("K32: %c: nicht sauber beendet\n", 'A' + e); sagen("RD2-Kern: "); caus((u8)('A' + e)); sagen(": nicht sauber beendet, bitte mit DPRUEF pruefen\n"); g = 0xFFFFFFFFUL; }
    if (g == 0xFFFFFFFFUL) { g = *(volatile u32 *)0x46C; while (*(volatile u32 *)0x46C - g < 36) v86_wait(); }   /* 2 s lesbar, gleich kommt die Oberflaeche */
    fclr(&f); f.cs = STUBS >> 4; f.eip = S_NEXT * 4; f.ss = wurzel; f.esp = 0x400; f.fl = F_VM | 0x3202; f.ds = f.es = wurzel;
    v86_go(&f);
}
