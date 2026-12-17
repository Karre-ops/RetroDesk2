/* SHELLX.C - selten gebrauchte Teile der Shell als verwerfbares Modul (Karsten, 30.10.2026):
 * das Info-Fenster (Eigenschaften und Suchen macht seit 17.12.2026 RDEIGEN.MOD). Die Shell laedt es bei Bedarf (ModLoad),
 * ruft eine Funktion und gibt es gleich wieder frei. Dialoge und Texte kommen aus SHELL.EXE (inst).
 * Alle Funktionen: WORD f(HINST inst, LPSTR a, LPSTR b, WORD w). */
#include "RD2.H"
static char buf[256];
static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, n - l); }
static char *zahl(char *p, DWORD v) { char t[11]; short i = 0; do t[i++] = (char)('0' + v % 10); while (v /= 10); while (i) *p++ = t[--i]; *p = 0; return p; }
static void fmt(char *d, LPCSTR t, LPCSTR a, LPCSTR b)   /* %s nacheinander durch a, b */
{
    WORD n = 0;
    while (*t && n < sizeof buf - 1) {
        if (t[0] == '%' && t[1] == 's') { LPCSTR s = a ? a : ""; a = b; b = 0; while (*s && n < sizeof buf - 1) d[n++] = *s++; t += 2; }
        else d[n++] = *t++;
    }
    d[n] = 0;
}

/* 1: Info (a: short[2] Schirmbreite, -hoehe) */
static LPCSTR nte(LPCSTR t, WORD i) { while (i-- && *t) while (*t++); return t; }   /* i-tes Wort aus "a\0b\0" */
static void zk(char *p, WORD v) { p = zahl(p, v / 10); *p++ = ','; zahl(p, v % 10); }   /* 0,1-Einheiten */
WORD RDEXPORT ShxInfo(HINST inst, LPSTR a, LPSTR b, WORD w)
{
    static const char cpu[] = "8088\0" "8086\0" "NEC V20\0" "80186\0" "80286\0" "80386\0" "80486\0" "Pentium\0";
    static const char gfx[] = "?\0" "CGA\0" "Hercules\0" "VGA mono\0" "EGA\0" "VGA\0" "VESA\0" "EGA 320\0" "EGA mono\0" "EGA 4\0" "VGA 4\0" "EGA 200\0" "VESA 16\0" "MCGA\0" "VESA 800\0" "VESA 1024\0" "CGA 4\0";
    SYSINFO si; char t[12], u[24], *p; WORD v = KernVersion(); short FAR *wh = (short FAR *)a;
    (void)b; (void)w;
    KernInfo(&si);
    p = zahl(t, v >> 8); *p++ = '.'; zahl(p, v & 0xFF);
    fmt(buf, StrGet(inst, 1), t, 0);                                        /* RetroDesk 2, API x.y */
    scat(buf, StrGet(inst, 21), sizeof buf); scat(buf, nte(cpu, si.cpu), sizeof buf);
    if (si.mhz10) { scat(buf, ", ca. ", sizeof buf); zk(t, si.mhz10); scat(buf, t, sizeof buf); scat(buf, " MHz", sizeof buf); }
    scat(buf, StrGet(inst, 22), sizeof buf);                                 /* Koprozessor */
    if (si.fpu && si.cpu >= CPU_486) scat(buf, StrGet(inst, 30), sizeof buf);   /* 486DX und spaeter: eingebaut */
    else if (si.fpu) { zahl(t, si.fpu == 87 ? 8087 : 80000u + si.fpu); scat(buf, t, sizeof buf); } else scat(buf, StrGet(inst, 26), sizeof buf);
    scat(buf, StrGet(inst, 23), sizeof buf); zahl(t, si.kb_konv); scat(buf, t, sizeof buf);   /* Speicher */
    scat(buf, StrGet(inst, 24), sizeof buf); zahl(t, (WORD)(MemAvail(MEMA_KONV) >> 10)); scat(buf, t, sizeof buf); scat(buf, " KB", sizeof buf);
    if (si.kb_ext) { scat(buf, " + XMS ", sizeof buf); zahl(t, si.kb_ext); scat(buf, t, sizeof buf); scat(buf, " KB", sizeof buf); }
    scat(buf, "\nDOS ", sizeof buf); p = zahl(t, si.dos >> 8); *p++ = '.'; zahl(p, si.dos & 0xFF); scat(buf, t, sizeof buf);
    {   HDC d = GetDC(0); WORD g = (WORD)GetCaps(d, CAPS_GFX);   /* laufende Grafikart (RDGDI); keine GfxList-Tabelle auf dem Stapel (408 Bytes, ueberlief ihn: Reste nach Info) */
        ReleaseDC(0, d); if (!g) g = si.grafik;
        scat(buf, StrGet(inst, 25), sizeof buf); scat(buf, nte(gfx, g <= GFX_CGA4 ? g : 0), sizeof buf); }   /* Grafik */
    scat(buf, " ", sizeof buf); zahl(t, wh[0]); scat(buf, t, sizeof buf); scat(buf, "x", sizeof buf); zahl(t, wh[1]); scat(buf, t, sizeof buf);
    scat(buf, StrGet(inst, 27), sizeof buf);                                 /* Sound */
    {   WORD sc = SndCaps();                      /* geladener Klangtreiber (RDSND), SYSINFO kennt ihn nicht */
        scat(buf, sc & SC_OPL3 ? "Sound Blaster/OPL3" : sc & SC_OPL2 ? "AdLib" : sc & SC_SPEAKER ? "PC-Speaker" : sc ? "Sound Blaster" : StrGet(inst, 26), sizeof buf); }
    scat(buf, StrGet(inst, 98), sizeof buf);                                 /* Lizenz (GPL v2 Abschnitt 2 c) */
    scpy(u, StrGet(inst, 5), sizeof u); MsgBox(GetActive(), buf, u, MB_OK | MB_INFO);
    return 0;
}

static struct { WORD n; FARPROC f[1]; } ex = { 1, { (FARPROC)ShxInfo } };
void FAR * RDAPI RdModInit(void) { return &ex; }
