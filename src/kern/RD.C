/* RD.C - RetroDesk 2 Kern: Start, Ausgabe fuer die Fehlersuche, Systeminfo.
 * Stand Phase 3: Systemmodul RDGDI (Grafik). Phase 2: Speicher (MEM.C), Tasks/Nachrichten/Zeitgeber (TASK.C).
 * Aufruf: RD [/KOOP] programm.exe [parameter] */
#include "KERN.H"

KREGS kr;
WORD  k_lasterr;
char  k_home[66];
const char k_ini[] = "RD2.INI"; static const char k_ms[] = "Maus";   /* einmal fuer alle RD2.INI-Zugriffe */
static WORD k_maus;                               /* Maustasten, 0 = keine Maus */
WORD  k_gfx;
BYTE  k_fpu, k_cpu;
static char cmdline[80]; static BYTE inst;         /* inst: RD2SETUP "I" */
char *k_hpath(const char __far *n)                /* RD2-Verzeichnis + Name, in cmdline (Befehlszeile entsteht erst direkt vor task_load) */
{
    char *d = cmdline; const char *h = k_home;
    while (*h) *d++ = *h++;
    while (*n && d < cmdline + sizeof cmdline - 1) *d++ = *n++;   /* lange Namen: kuerzen statt ueberlaufen */
    *d = 0; return cmdline;
}

/* ---- Ausgabe: COM1 (nur mit SET RDLOG=COM1, 28.12.2026: bremst mit etwa 1 ms je Zeichen und stellt die Schnittstelle um) und Bildschirm (nur im Kern-Kontext) ---------- */
static BYTE seran;                                /* 1 = COM1, FFh = RDLOG.COM (Datei, docs/PROTOKOLL.md) */
BYTE rl_da(void);
#pragma aux rl_da = "mov ax,0DB00h" "int 2Fh" value [al] modify [ah bx];
void com1_an(void);
#pragma aux com1_an = "mov ax,0E3h" "xor dx,dx" "int 14h" modify [ax dx];
void rl_ch(char c);
#pragma aux rl_ch = "mov ax,0DB01h" "int 2Fh" parm [bl] modify [ax];
static void ser(char c)
{
    WORD n = 2000;
    if (!seran) return;
    if (seran != 1) { rl_ch(c); return; }
    while (!(inp(0x3FD) & 0x20) && --n) ;
    outp(0x3F8, c);
}
static void con(char c) { kr.ax = 0x0200; kr.dx = (BYTE)c; rd_int(0x21, &kr); }
/* /D: Protokoll zusaetzlich im Speicher sammeln und nach dem Ende ausgeben
   (DOSBox hat keine serielle Ausgabe in eine Datei; im Grafikmodus kein con()) */
#define DBUF 1536                                 /* nur mit /D, eigener DOS-Block */
static WORD dlog; static char __far *dbuf; static WORD dn;
static void dput(char c) { if (dbuf && dn < DBUF) dbuf[dn++] = c; }
static void k_ch(char c, int scr) { ser(c); dput(c); if (scr & 1) con(c); }
void k_txt(LPCSTR s, int scr) { while (*s) k_ch(*s++, scr); }
void k_out(LPCSTR s, int scr) { if (scr & 2) k_txt("RD2: ", scr); k_txt(s, scr); k_txt("\r\n", scr); }   /* scr: 1 auch auf den Schirm, 2 mit "RD2: " davor */
void k_hex(LPCSTR s, DWORD v, int scr)
{
    WORD i;
    if (scr & 2) k_txt("RD2: ", scr);
    k_txt(s, scr); k_txt(" 0x", scr);
    for (i = 8; i--; v <<= 4) k_ch("0123456789ABCDEF"[(WORD)(v >> 16) >> 12], scr);
    k_txt("\r\n", scr);
}

/* ---- API: Kern ------------------------------------------------------------ */
WORD RDK KernVersion(void)            { return RD2_API_VERSION; }
WORD RDK LastError(void)              { return k_lasterr; }
void RDK SetLastError(WORD e)         { k_lasterr = e; }
void RDK DbgPrint(LPCSTR s)           { k_out(s, 0); }
void RDK DbgHex(LPCSTR s, DWORD v)    { k_hex(s, v, 0); }
WORD RDK KernInfo(SYSINFO FAR *si)
{
    WORD i;
    BYTE FAR *p = (BYTE FAR *)si;
    for (i = 0; i < sizeof(SYSINFO); i++) p[i] = 0;
    si->api = RD2_API_VERSION; si->modus = rd_preempt ? RD_MODE_R : RD_MODE_R | RD_MODE_KOOP; si->cpu = k_cpu;
    si->fpu = k_fpu ? 87 : 0;
    kr.ax = 0x3000; rd_int(0x21, &kr); si->dos = (WORD)((kr.ax & 0xFF) << 8) | (kr.ax >> 8);
    rd_int(0x12, &kr); si->kb_konv = kr.ax;
    si->grafik = k_gfx; si->maus = k_maus; si->sprache = RD_LANG_DE;
    kr.ax = 0x3305; kr.dx = 0; rd_int(0x21, &kr);   /* Startlaufwerk (DOS 4+), sonst das Laufwerk von RD2 */
    si->bootlw = (BYTE)((BYTE)kr.dx >= 1 && (BYTE)kr.dx <= 26 ? (BYTE)kr.dx : ((k_home[0] | 0x20) >= 'a' ? (k_home[0] | 0x20) - 'a' + 1 : 1));
    for (i = 0; i < 65 && k_home[i]; i++) si->home[i] = k_home[i];
    return 0;
}

/* Befehlszeile selbst zerlegen (Diaet: ohne Watcom-argv und damit ohne malloc/Heap aus der clib) */
static char kab[160]; static char *argv[10];
static int kargs(void)
{
    BYTE __far *p; char *d = kab; WORD psp, i, n; int c = 1;
    kr.ax = 0x6200; rd_int(0x21, &kr); psp = kr.bx;
    argv[0] = d;
    if ((i = *(WORD __far *)MK_FP(psp, 0x2C)) != 0) {   /* Programmname hinter der Umgebung; die SHELL= von CONFIG.SYS hat */
        for (p = (BYTE __far *)MK_FP(i, 0), n = 0; (p[0] | p[1]) && n < 0x7FFF; p++, n++) if (*(DWORD __far *)p == 0x4F4C4452UL) seran = 1;   /* "RDLO"G */   /* bei manchem DOS keine */
        if (n < 0x7FFF && *(WORD __far *)(p + 2) >= 1) for (p += 4; *p && d < kab + 66; ) *d++ = *p++;
    }
    *d++ = 0;
    for (p = (BYTE __far *)MK_FP(psp, 0x80), n = *p++, i = 0; c < 9; ) {
        while (i < n && p[i] <= ' ') i++;
        if (i >= n) break;
        if (d >= kab + sizeof kab - 1) break;     /* voll: kein NUL hinter das Feld (Audit 24.11.) */
        for (argv[c++] = d; i < n && p[i] > ' ' && d < kab + sizeof kab - 1; ) *d++ = p[i++];
        *d++ = 0;
    }
    return c;
}

BYTE k_wart;                                      /* RDFORMAT hat waehrend der Installation neu gestartet: 1 Merker auf der Platte, 2 mit RD2.INI (INIRAM.H) */
static BOOL da(const char *f) { kr.ax = 0x4300; kr.dx = (WORD)k_hpath(f); kr.ds = FP_SEG((void __far *)&kr); rd_int(0x21, &kr); return !CARRY; }   /* Datei im RD2-Ordner? */
#define WMODUS (*(WORD __far *)MK_FP(k_wseg, 76)) /* S_MODE in RDSWAP.ASM: 1 Neustart fuer RunDos, 2 Shell */
static void merker(void)
{
    WORD s, d;
    kr.ax = 0x4800; kr.bx = 32; rd_int(0x21, &kr); if (CARRY) return;
    s = kr.ax;
    for (d = 0x80; d < 0x84 && !k_wart; d++) {
        kr.ax = 0x0201; kr.cx = 2; kr.dx = d; kr.bx = 0; kr.es = s; rd_int(0x13, &kr);
        if (!CARRY && *(DWORD __far *)MK_FP(s, 0) == 0x46324452UL) k_wart = *(WORD __far *)MK_FP(s, MK_INI) ? 2 : 1;   /* "RD2F" */
    }
    kr.ax = 0x4900; kr.es = s; rd_int(0x21, &kr);
}
int main(void)
{
    WORD h; int a = 1, i, koop = 0; DWORD vor, nach; HMOD gdi, kxm, user = 0, ctl = 0, ausm = 0, snd;
    static const WORD kx[] = { 2, RDO_TimeGet, 3, RDO_TimeSet, 4, RDO_LangGet, 5, RDO_ResLoad, 6, RDO_ResFree,
                               7, RDO_StrLoad, 8, RDO_StrGet, 9, RDO_DbgBreak,
                               10, RDO_BmpLoad, 11, RDO_BmpLoadFile, 12, RDO_IconDraw, 13, RDO_NetStart,
                               14, RDO_PrnOpen, 15, RDO_PrnPage, 16, RDO_PrnClose, 17, RDO_PrnAbort, 18, RDO_HelpShow, 19, RDO_IconDrawFile, 20, RDO_FileType, 22, RDO_FileIcon, 0 };
    static const WORD ix[] = { 2, RDO_SysInfo, 3, RDO_BedarfCheck, 0 };   /* RDINFO.MOD (verwerfbar) */
    static const WORD ux[] = { 0x46, RDO_SendMessage, 0x47, RDO_DispatchMessage, 0x48, RDO_MsgRegister, 0 };
    static const WORD gdix[] = { 0x3C + 1, RDO_GetDC, 0x3C + 2, RDO_ReleaseDC, 0x3C + 3, RDO_GfxList, 0x3C + 4, RDO_GfxSelect, 0 };
    char *s; int argc = kargs();
    if (!seran) seran = rl_da(); else com1_an();   /* COM1 9600 8N1 */
    for (i = 0, s = argv[0]; *s && i < 64; s++) k_home[i++] = *s;
    while (i > 0 && k_home[i - 1] != '\\' && k_home[i - 1] != ':') i--;
    k_home[i] = 0;
    for (; a < argc && (argv[a][0] == '/' || argv[a][0] == '-'); a++) {
        char c = (char)(argv[a][1] | 0x20);
        if (c == 'k') koop = 1;
        else if (c == 'd') dlog = 1;
        else if (c == 'c') k_gfx = GFX_CGA;
        else if (c == 'h') k_gfx = GFX_HGC;
        else if (c == 'v') k_gfx = GFX_VGAMONO;
        else if (c == 'n') k_maus = 0xFFFF;              /* /NOMAUS: Maus nicht benutzen (Testbilder) */
        else if (c == 's') i = -1;                       /* /SETUP: Einrichtung vorher */
        else if (c == 'p') koop |= 2;                    /* /P: Shell (SHELL= in CONFIG.SYS) */
        else if (c == 'w') for (s = argv[a] + 3; *s; s++) k_wseg = (k_wseg << 4) + (*s <= '9' ? *s - '0' : (*s | 0x20) - 'a' + 10);   /* /W:seg vom RunDos-Rest */
    }
    if (!k_home[0] && a < argc) {                 /* ohne Programmnamen (SHELL= unter DOS 3/4): Ordner des Programms, */
        for (i = 0, s = argv[a]; *s && i < 64; s++) k_home[i++] = *s;   /* RD2SETUP schreibt SHELL=C:\RD2\RD2.EXE /P C:\RD2\SHELL.EXE */
        while (i > 0 && k_home[i - 1] != '\\' && k_home[i - 1] != ':') i--;
        k_home[i] = 0;
    }
    if (!k_wseg) INIRAM[0] = 0;                   /* nach einem Neustart durch den Rest gilt RD2.INI im Speicher weiter */
    /* Shell: RD laeuft unter dem Rest (Modus 2), der es nach dem Ende wieder startet */
    h = (kr.ax = 0x6200, rd_int(0x21, &kr), kr.bx);
    if (((koop & 2) || *(WORD __far *)MK_FP(h, 0x16) == h) && !k_wseg && (h = k_stub(2)) != 0) rd_swaprun(h);
    koop &= 1;
    if (k_wseg && (*(BYTE __far *)MK_FP(0x40, 0x17) & 3) && k_dosshell()) return 0xD5;   /* Notausgang (31.10.): Umschalt beim Start -> COMMAND.COM */
    if (k_wseg && WMODUS == 1) i = 0;             /* Neustart durch den RunDos-Rest: /SETUP aus der alten Befehlszeile gilt nicht noch einmal */
    /* Erkennung macht nur RD2SETUP: beim allerersten Start (kein RD2.INI) oder mit /SETUP */
    if (!da(k_ini)) {                             /* Ausfall mitten in FileSaveSafe: die alte Fassung heisst noch RD2.$$0 */
        static char neu[80]; WORD k; const char *q = k_hpath(k_ini);
        for (k = 0; (neu[k] = q[k]) != 0; k++) ;
        kr.ax = 0x5600; kr.dx = (WORD)k_hpath("RD2.$$0"); kr.ds = FP_SEG((void __far *)&kr); kr.di = (WORD)neu; kr.es = kr.ds; rd_int(0x21, &kr);
        if (CARRY) i = -1; else { kr.ax = 0x4100; kr.dx = (WORD)k_hpath("RD2.$$$"); rd_int(0x21, &kr); }
    }
    k_cpu = (BYTE)rd_cpudet();
    if (!k_gfx && k_cpu >= CPU_386) { kr.ax = 0xD700; rd_int(0x2F, &kr); if (kr.ax == 0x5244 && kr.cx & 0xC00) k_gfx = GFX_VGAMONO; }   /* 32-Bit-Kern, abgesicherter Start */
    if ((k_home[0] | 0x20) < 'c' && k_cpu >= CPU_386 && da("RDFORMAT.EXE")) merker();   /* nur, wo die Shell den Merker auch abarbeiten kann */
    if ((i == -1 && INIRAM[0] != INIRAM_DA) || k_wart == 2) {
        static char tail[] = "\x07 /ERSTW\r";      /* W: Merker da */
        static struct { WORD env; const char __far *cmd; DWORD f1, f2; } pb;
        k_hpath("RD2SETUP.EXE");
        if (!k_wart) { tail[0] = 6; tail[7] = '\r'; }
        pb.cmd = tail;
        kr.ax = 0x4B00; kr.dx = (WORD)cmdline; kr.bx = (WORD)&pb; kr.ds = kr.es = FP_SEG((void __far *)&kr); rd_int(0x21, &kr);
        if (CARRY) k_out("ohne RD2SETUP", 3);
        else { kr.ax = 0x4D00; rd_int(0x21, &kr); if ((BYTE)kr.ax == 3) { inst = 1; if (k_wseg && INIRAM[0] == INIRAM_DA) *(WORD __far *)MK_FP(INIRAM[1] - 1, 1) = *(WORD __far *)MK_FP(h, 0x16); } }   /* 3: "I", Werte im Speicher (INIRAM.H) */
    }
    if (dlog) { kr.ax = 0x4800; kr.bx = DBUF / 16; rd_int(0x21, &kr); if (!(kr.flags & 1)) dbuf = (char __far *)MK_FP(kr.ax, 0); }
    k_fpu = (BYTE)rd_fpudet(k_cpu);
    rd_nsinit();
    KAPI(KernVersion, KernVersion); KAPI(KernInfo, KernInfo); KAPI(LastError, LastError); KAPI(RunDos, RunDos);
    KAPI(SetLastError, SetLastError); KAPI(DbgPrint, DbgPrint); KAPI(DbgHex, DbgHex);
    mem_api();
    task_api();
    file_api();
    mod_api();
    k_out("RetroDesk 2 Kern, API 2.8", 3);
    if (a >= argc) {                              /* ohne Programm: SHELL.EXE aus dem RD2-Verzeichnis */
        static char ksh[80]; char *q = k_hpath("SHELL.EXE");
        for (i = 0; (ksh[i] = q[i]) != 0; i++) ;
        argv[a = argc++] = ksh;
    }
    mem_init(188);                                /* Reserve: DOS und der RunDos-Rest (172 Paragraphen) */
    task_init();
    {  /* RD2.INI erst nach mem_init lesen (Dateischicht braucht den Speicher) */ char m[6]; ProfileGetStr(k_ini, "System", k_ms, "DOS", m, sizeof m); if ((m[0] | 0x20) == 'k') k_maus = 0xFFFF;
      { extern WORD k_dbl; k_dbl = ProfileGetInt(k_ini, k_ms, "Doppelklick", 500); } }
    {  /* Paketreiber nicht geladen: Platz fuer RDNET-Live-Laden lassen ([Netz] Platz=, Paragraphen) */
        const char __far * __far *v = (const char __far * __far *)MK_FP(0, 0x60 * 4); const char __far *q;
        for (i = 0; i <= 0x20; i++) if ((q = v[i]) != 0 && q[3] == 'P' && q[4] == 'K' && q[5] == 'T' && q[8] == 'R') break;
        if (i > 0x20) mem_tsr(ProfileGetInt(k_ini, "Netz", "Platz", 0));
    }
    if (!k_maus) {                                /* Maustreiber da? Vektor 33h gesetzt und kein IRET */
        BYTE __far * __far *v = (BYTE __far * __far *)MK_FP(0, 0x33 * 4);
        if (*v && **v != 0xCF) { kr.ax = 0; kr.bx = 0; rd_int(0x33, &kr); if (kr.ax == 0xFFFF) k_maus = kr.bx == 0xFFFF ? 2 : kr.bx; }
    }
    if (k_maus == 0xFFFF) k_maus = 0;
    if (k_maus) k_maus |= (ProfileGetInt(k_ini, k_ms, "Tempo", 3) | (ProfileGetInt(k_ini, k_ms, "Tasten", 0) ? 0x80 : 0)) << 8;   /* Hochbyte fuer RDGDI: Tempo 1..5, Bit 7 Tasten tauschen */
    if (k_umb_paras) k_hex("UMB", (DWORD)k_umb_paras << 4, 3);
    mod_xinit();
    if (k_xmsent) { rd_xms(0x0800, 0, 0); i = k_xdx; } else { kr.ax = 0x8800; rd_int(0x15, &kr); i = kr.ax; }   /* freies XMS bzw. Erweiterungsspeicher in KB */
    kr.ax = 0x1687; rd_int(0x2F, &kr);            /* DPMI-Host da (RD2/32, PLAN_32BIT 4a): DOS-Speicher fuer seine Seitentabellen lassen */
    if (!kr.ax && kr.es != 0x60) mem_tsr(ProfileGetInt(k_ini, "RD32", "DosPlatz", 1280 + ((WORD)i >> 4)));   /* hoechstens 4095: bis 64 MB */   /* je 4 MB XMS eine Seitentabelle mehr (29.11.2026: sonst haengt der Host ab 16 MB) */   /* Einsprung 0060h: der eigene Kern (docs/KERN32.md) braucht unten nichts */
    if ((ausm = ModLoad("RDAUSL.MOD")) != 0) {   /* Auslagern (XMS, RD2.SWP); RD2.INI Auslagern=0 prueft das Modul */
        mem_sw = (DWORD (__far __pascal *)(WORD, WORD, WORD))k_modraw(ausm, 2);
        if (!mem_sw || !mem_sw(3, FP_SEG((void __far *)&mem_swi), (WORD)&mem_swi)) { mem_sw = 0; ModFree(ausm); ausm = 0; }
    }
    vor = mem_free_bytes(0);                      /* schreibt den INI-Zwischenspeicher vorher */
    kxm = k_sysmod("RDKX.MOD", 0, 0, kx);                 /* Zeit, Sprache, Ressourcen, Texte (verwerfbar) */
    k_sysmod("RDINFO.MOD", 0, 0, ix);                     /* SysInfo, BedarfCheck (verwerfbar, 20.11.2026) */
    gdi = k_sysmod("RDGDI.MOD", RDO_GetCaps, 0x3B, gdix);      /* fehlt es: Grafik liefert RD_ERR_NOTSUP */
    if (!gdi) k_hex("ohne RDGDI", k_lasterr, 3);
    if (gdi) k_mausget = (WORD (__far __pascal *)(WORD __far *))k_modraw(gdi, 0x3C + 5);
    if (gdi) k_gdipause = (void (__far __pascal *)(WORD))k_modraw(gdi, 0x3C + 6);
    if (gdi && (user = k_sysmod("RDUSER.MOD", RDO_RegisterClass, 0x42, ux)) != 0) {   /* Oberflaeche: Fenster, Eingabe */
        ((void (__far __pascal *)(void __far *, void __far *, void __far *, void __far *))k_modraw(user, 0x45))(k_modraw(gdi, 0x3C + 7), k_modraw(gdi, 0x3C + 8), k_modraw(gdi, 0x3C + 1), k_modraw(gdi, 0x3C + 6));
        k_wnd = (DWORD (__far __pascal *)(WORD, HWND, WORD, WORD, DWORD))k_modraw(user, 0x44);
        ctl = k_sysmod("RDCTL.MOD", RDO_DialogRun, 0x20, 0);      /* Steuerelemente, Dialoge (verwerfbar) */
    }
    if ((snd = k_sysmod("RDSND.MOD", RDO_SndCaps, 0x13, 0)) != 0) {   /* Klang (fehlt es: Snd* liefern RD_ERR_NOTSUP) */
        k_sndpause = (void (__far __pascal *)(WORD))k_modraw(snd, 0x16);
        k_sndtick = (void (__far __pascal *)(void))k_modraw(snd, 0x15);
    }
    k_hex("Speicher frei", vor, 3);
    k_hex("CPU", k_cpu, 3);
    k_hex("8087", k_fpu, 3);
    k_out(koop ? "kooperativ" : "Zeitscheiben an", 3);
    rd_preempt = koop ? 0 : 1;
    rd_timer_on(8192);
    rd_api[RDO_NETHAKEN] = (FARPROC)(void __far *)&k_netpause;
    rd_api[RDO_TASKENDE] = (FARPROC)(void __far *)&k_ende;
    { extern BYTE k_tasten[16]; rd_api[RDO_TASTEN] = (FARPROC)(void __far *)k_tasten; }
    if (k_sndpause) k_sndpause(2);                /* Klangtreiber jetzt laden, nicht erst im ersten Programm */
    for (i = a + 1, cmdline[0] = 0, h = 0; i < argc; i++) {
        for (s = argv[i]; *s && h < 78; ) cmdline[h++] = *s++;
        if (i + 1 < argc && h < 78) cmdline[h++] = ' ';
    }
    cmdline[h] = 0;
    if (inst && h < 76) { if (h) cmdline[h++] = ' '; cmdline[h++] = '/'; cmdline[h++] = 'I'; cmdline[h] = 0; }   /* Shell: Installation starten */
    h = task_load(argv[a], cmdline, SW_SHOW);
    if (!h) { rd_timer_off(); k_hex("Fehler beim Laden", k_lasterr, 3); mem_done(); INIRAM[0] = 0; return 2; }
    task_run_all();
    profile_flush();
    if (!k_rseg) {                                /* RD2 endet: USB-Speicher trennen (RDUSB.SYS, Micha 09.12.2026); nicht beim RunDos-Neustart */
        WORD i, n;
        kr.ax = 0x0D00; rd_int(0x21, &kr);        /* DOS-Puffer schreiben */
        kr.ax = 0xD500; kr.bx = 0; rd_int(0x2F, &kr);
        if ((kr.ax & 0xFF) == 0xFF && kr.bx == 0x5552) for (n = kr.dx >> 8, i = 0; i < n; i++) { kr.ax = 0xD503; kr.bx = i; rd_int(0x2F, &kr); }
    }
    clip_done();                                  /* Zwischenablage gehoert dem Kern */
    rd_timer_off();
    k_mausget = 0; k_gdipause = 0; k_wnd = 0;
    k_pausen(0);                                  /* Netz: Paketreiber frei */
    k_sndtick = 0; k_sndpause = 0; k_netpause = 0;
    k_sysend(snd);                                /* still, Treiber aus */
    k_sysend(ctl);
    k_sysend(user);
    k_sysend(gdi);                                /* zurueck in den Textmodus, Maus aus */
    k_sysend(kxm);
    mem_owner_free(B_SYSTEM);                     /* Texte und Symbole von RDKX */
    k_modrest(ausm);
    nach = mem_free_bytes(0);
    k_hex("alle Programme beendet, Speicher frei", nach, 3);
    k_out(vor == nach ? "Speicher vollstaendig zurueck" : "SPEICHERLECK", 3);
    mem_sw = 0; k_sysend(ausm);
    if (dbuf) {
        WORD i; con('-'); con('\r'); con('\n'); for (i = 0; i < dn; i++) con(dbuf[i]);
        kr.ax = 0x4900; kr.es = FP_SEG(dbuf); rd_int(0x21, &kr);
    }
    mem_done();
    if (!k_rseg && k_dosshell()) return 0xD5;     /* Shell beendet: COMMAND.COM, EXIT holt RD2 zurueck */
    if (k_rseg) { if (k_wseg) return 0xD5; rd_swaprun(k_rseg); }   /* RunDos-Neustart: kehrt nicht zurueck */
    if (!k_wseg || WMODUS != 2) INIRAM[0] = 0;    /* DOS gibt den Block mit diesem Programm frei; unter dem Shell-Rest gehoert er dem Rest */
    return 0;
}
