/* MOD.C - Module (.MOD, .DRV): laden, ueber Sprungstuecke aufrufen, verwerfen, nachladen
 *
 * Ein Modul ist eine MZ-EXE mit RD2-Anhang "RD2M". Sein Einsprung (RD2MOD.OBJ)
 * wird mit AX=5232h, ES:BX=API gerufen und liefert in DX:AX einen Zeiger auf
 *   WORD anzahl; FARPROC f[anzahl];      (Export 1 = f[0])
 * ModProc liefert nie die echte Adresse, sondern ein Sprungstueck im Kern
 * (8 Bytes: MOV AX,nr / JMP FAR modgate). modgate (KASM.ASM) ruft mod_enter:
 * Modul laden falls verworfen (mit Diskettenabfrage), sperren, Ruecksprung
 * merken; nach der Rueckkehr mod_leave: entsperren, zurueck zum Aufrufer.
 * Ein gesperrtes Modul wird nie verworfen. Verwerfbar sind nur Module mit
 * Flag PF_DISCARD; ihr Zustand (Daten) ist nach dem Nachladen neu.
 *
 * Mit XMS (HIMEM): beim ersten Laden kommt das unberuehrte Bild (vor der Initialisierung)
 * samt Verschiebetabelle in einen XMS-Block. Nachladen holt es von dort, rechnet die
 * Segmente auf die neue Adresse um und braucht keine Diskette. RD2.INI [System] XMS=KB
 * (Vorgabe 256, 0 = aus). Reicht der Block nicht, wird wie ohne XMS nachgeladen. */
#include "KERN.H"

#define MAXMOD 100                                /* nur die Grenze der Nummern: Plaetze zu MJE Stueck holt platz() aus dem freien Speicher (29.12.2026: 16 feste reichten nicht) */
#define MJE 4
#define MAXEXP 250                                /* Nummer passt in ein Byte des Sprungstuecks */
#define MAXTHUNK 160
#define PF_DISCARD 0x0080

typedef struct {
    BYTE  used, loaded, drive;
    WORD  refs, lock, flags, base, paras;
    DWORD serial, stamp;
    char  label[12];
    char  path[66];
    WORD  cs, ip;                                 /* Einsprung relativ zum Bild */
    DWORD xo; WORD xp, xr, xseg;                  /* XMS: Bild ab xo, xp Paragraphen, xr Verschiebungen, geladen fuer xseg */
    WORD  nexp;
    void __far * __far *tab;                      /* Exporttabelle im Modul selbst (nach jedem Laden neu) */
    BYTE  rest[8];                                /* auf 128 Bytes: jeder Platz beginnt an einem Paragraphen */
} MODUL;
typedef char MODUL_128[sizeof(MODUL) == 128 ? 1 : -1];
static WORD ms[MAXMOD + 1];                       /* HMOD 1..MAXMOD: Segment des Platzes, 0 = keiner geholt. Plaetze wandern nie */
#define MD(m) ((MODUL __far *)MK_FP(ms[m], 0))
#define DA(m) ((m) >= 1 && (m) <= MAXMOD && ms[m] && MD(m)->used)
static char pf[66];                               /* Pfad im Kern-DS fuer k_imgload und k_auf */
static const char *pfad(MODUL __far *x) { WORD i = 0; while ((pf[i] = x->path[i]) != 0) i++; return pf; }
static WORD platz(void)                           /* freier Platz oder 0 */
{
    WORD m, i, s;
    for (m = 1; m <= MAXMOD; m++) if (ms[m] && !MD(m)->used) return m;
    for (m = 1; m <= MAXMOD && ms[m]; m += MJE) ;
    if (m > MAXMOD) return FAIL(RD_ERR_FULL);
    i = mem_resv; mem_resv = 0; s = mem_get(MJE * 8, 0, 0); mem_resv = i;   /* wie load(): gehoert zum Modul */
    if (!s) return FAIL(RD_ERR_NOMEM);
    rd_pfill(s, MJE * 8, 0); for (i = 0; i < MJE; i++) ms[m + i] = s + i * 8;
    return m;
}
static void zurueck(WORD m)                       /* der Platz wurde frei: sind es alle des Blocks, geht er zurueck */
{
    WORD a = ((m - 1) & ~(MJE - 1)) + 1, i, s = ms[a];
    for (i = 0; i < MJE; i++) if (MD(a + i)->used) return;
    for (i = 0; i < MJE; i++) ms[a + i] = 0;
    mem_put(s);
}
static struct { BYTE mod, nr; } th[MAXTHUNK];
static BYTE thcode[MAXTHUNK][8];
static WORD nth;
extern DWORD k_stamp;

/* ---- XMS-Ablage ---- */
static WORD xh; static DWORD xtop, xsize;
#pragma pack(push, 1)
static struct { DWORD len; WORD sh; DWORD so; WORD dh; DWORD dofs; } xmv;
#pragma pack(pop)
WORD xrb[64];                              /* 32 Verschiebungen (Offset, Segment) */
static int xmove(WORD sh, DWORD so, WORD dh, DWORD dofs, DWORD len)
{
    xmv.len = (len + 1) & ~1UL; xmv.sh = sh; xmv.so = so; xmv.dh = dh; xmv.dofs = dofs;
    return rd_xms(0x0B00, 0, (WORD)&xmv) == 1;
}
#define KONV(seg) (((DWORD)(seg)) << 16)          /* Handle 0: Adresse Segment:0 */
void mod_xinit(void)
{
    WORD kb = (WORD)ProfileGetInt("RD2.INI", "System", "XMS", 256), fr;
    kr.ax = 0x4300; rd_int(0x2F, &kr);
    if (!kb || (kr.ax & 0xFF) != 0x80) return;
    kr.ax = 0x4310; rd_int(0x2F, &kr);
    k_xmsent = MK_FP(kr.es, kr.bx);
    fr = rd_xms(0x0800, 0, 0);                    /* groesster freier Block in KB */
    if (fr < kb) kb = fr;
    if (kb < 16 || rd_xms(0x0900, kb, 0) != 1) { k_xmsent = 0; return; }
    xh = k_xdx; xsize = (DWORD)kb << 10;
    k_hex("XMS-Ablage", xsize, 3);
}
void mod_xdone(void)
{
    if (xh) { rd_xms(0x0A00, xh, 0); xh = 0; }
}
/* gerade geladenes, noch nicht initialisiertes Bild ablegen */
static void xsave(MODUL __far *x, WORD seg, WORD paras)
{
    WORD imgp = paras - k_mz.minalloc, n, i, f; DWORD need = ((DWORD)imgp << 4) + 4UL * k_mz.crlc, o = xtop;
    if (!xh || x->xp || xtop + need > xsize) return;
    if (!xmove(0, KONV(seg), xh, o, (DWORD)imgp << 4)) return;
    o += (DWORD)imgp << 4;
    if (!k_auf(pfad(x))) return;
    f = kr.ax;
    for (i = 0; i < k_mz.crlc; i += n) {
        if (!(n = xrel(f, i)) || !xmove(0, (DWORD)(void __far *)xrb, xh, o, n * 4)) break;
        o += n * 4;
    }
    k_zu(f);
    if (i < k_mz.crlc) return;
    x->xo = xtop; x->xp = imgp; x->xr = k_mz.crlc; x->xseg = seg;
    xtop = (o + 15) & ~15UL;
}
/* Bild aus XMS holen und umrechnen. 0 = ok */
static WORD xload(MODUL __far *x, WORD *seg)
{
    WORD i, n, k, d; DWORD o = x->xo + ((DWORD)x->xp << 4);
    if (!(*seg = mem_get(x->paras, B_HIGH, 0))) return RD_ERR_NOMEM;
    if (!xmove(xh, x->xo, 0, KONV(*seg), (DWORD)x->xp << 4)) { mem_put(*seg); return RD_ERR_FORMAT; }
    d = *seg - x->xseg;
    for (i = 0; i < x->xr; i += n, o += n * 4) {
        n = x->xr - i > 32 ? 32 : x->xr - i;
        if (!xmove(xh, o, 0, (DWORD)(void __far *)xrb, n * 4)) { mem_put(*seg); return RD_ERR_FORMAT; }
        for (k = 0; k < n; k++) *(WORD __far *)MK_FP(*seg + xrb[2 * k + 1], xrb[2 * k]) += d;
    }
    return 0;
}

/* Bild laden (Datei oder XMS) und initialisieren. 0 = ok */
static WORD load2(WORD m)
{
    MODUL __far *x = MD(m); WORD e; static WORD seg, paras; DWORD tab;
    WORD __far *t;
    if (x->xp) { if ((e = xload(x, &seg)) != 0) return e; paras = x->paras; k_out("Modul aus XMS", 2); }
    else {
        if ((e = k_imgload(pfad(x), "MD", &seg, &paras)) != 0) return e;
        x->cs = k_mz.cs; x->ip = k_mz.ip; x->flags = k_rb.flags; x->paras = paras;
        if (x->flags & PF_DISCARD) xsave(x, seg, paras);
    }
    tab = rd_enter(seg + x->cs, x->ip, (void __far *)rd_api, m, 0, (char __far *)x->path);
    t = (WORD __far *)MK_FP((WORD)(tab >> 16), (WORD)tab);
    if (!tab || t[0] > MAXEXP) { mem_put(seg); return RD_ERR_FORMAT; }
    x->nexp = t[0];
    x->tab = (void __far * __far *)(t + 1);       /* 0 = Export fehlt */
    k_hex(x->path, seg, 0);                       /* nur Protokoll: Ladeadresse */
    x->base = seg; x->loaded = 1; x->stamp = ++k_stamp;
    mem_mod(seg, m);
    x->lock = (x->flags & PF_DISCARD) ? 0 : 0x8000;           /* 0x8000: nie verwerfen */
    return 0;
}

/* Laden darf die Reserve nutzen; danach waechst sie auf das groesste verwerfbare Modul */
static WORD load(WORD m)
{
    WORD r = mem_resv, e;
    mem_resv = 0;
    if (!(e = load2(m)) && (MD(m)->flags & PF_DISCARD) && MD(m)->paras > r) r = MD(m)->paras;
    mem_resv = r;
    return e;
}

static DWORD mstamp(WORD m)
{
    if (!DA(m) || !MD(m)->loaded || MD(m)->lock) return 0xFFFFFFFFUL;
    return MD(m)->stamp;
}
static int mdiscard(WORD m)
{
    if (!DA(m) || !MD(m)->loaded || MD(m)->lock) return 0;
    MD(m)->loaded = 0;
    k_txt("RD2: Modul verworfen: ", 0); k_out(MD(m)->path, 0);
    return 1;
}

/* Verworfenes Modul zurueckholen: richtige Diskette verlangen, neu laden */
static WORD reload(WORD m)
{
    MODUL __far *x = MD(m); WORD e;
    if (x->xp) { if (!(e = load(m))) return 0; if (e == RD_ERR_NOMEM) return e; x->xp = 0; }   /* XMS kaputt: von Diskette */
    for (;;) {
        if (x->drive && DiskRequest(x->drive, x->serial, x->label)) return RD_ERR_NODISK;
        if (!(e = load(m))) { k_out("Modul nachgeladen", 2); return 0; }
        if (e == RD_ERR_NOMEM) return e;
        if (!x->drive) return e;
        /* Diskette passte, Laden ging trotzdem schief: ausdruecklich fragen, nie still im Kreis */
        if (!k_askdisk(x->drive - 1, x->label)) return RD_ERR_NODISK;
    }
}

static WORD medium(MODUL __far *x, WORD d)        /* Kennung der Diskette merken; k_media braucht DS-Zeiger */
{
    static DWORD sn; static char lab[12]; WORD i, e;
    sn = 0; lab[0] = 0; e = k_media(d, &sn, lab); x->serial = sn; for (i = 0; i < 12; i++) x->label[i] = lab[i];
    return e;
}
/* Treiber fehlt im RD2-Ordner: aus <Laufwerk>:\TREIBER\ laden; auf Diskette um "RD2 TREIBER" bitten und danach um die
 * vorige Diskette (docs/HARDWARE.md, Treiberdiskette, 21.12.2026). */
static BYTE still;                                /* ModLoad("?NAME"): nicht nach der Treiberdiskette fragen */
static WORD treiber(WORD m)
{
    MODUL __far *x = MD(m); WORD e, i, d; static DWORD sn; static char lab[12], nm[13]; char *n; char __far *p, __far *q;   /* static: k_media braucht DS-Zeiger */
    sn = 0;
    if (x->path[1] != ':') return RD_ERR_NOTFOUND;
    for (p = q = x->path; *p; p++) if (*p == '\\') q = p + 1;
    for (i = 0; i < 12 && q[i]; i++) nm[i] = q[i];
    nm[i] = 0;
    /* nur Treiber (*.DRV, RDFB.MOD): fehlende Zusatzmodule (RDSYMB, SHELLX ...) bleiben stilles NOTFOUND */
    if (i < 5 || ((nm[i-4] | 0x20) != '.' || (nm[i-3] | 0x20) != 'd' || (nm[i-2] | 0x20) != 'r' || (nm[i-1] | 0x20) != 'v')) {
        static const char fb[] = "RDFB.MOD"; for (e = 0; fb[e] && (nm[e] & 0xDF) == (fb[e] & 0xDF); e++) ;
        if (fb[e] || nm[e]) return RD_ERR_NOTFOUND;
    }
    p = x->path + 2; n = "\\TREIBER\\";
    while (*n) *p++ = *n++;
    for (i = 0; nm[i]; ) *p++ = nm[i++];
    *p = 0; d = (WORD)((x->path[0] | 0x20) - 'a');
    if (d < 2) { k_media(d, &sn, lab); if (k_wart || INIRAM[0] == INIRAM_DA) still = 1; }   /* RD2SETUP "I": mit den Grundtreibern laufen, INSTALL holt den Treiber spaeter */
    while ((e = load(m)) == RD_ERR_NOTFOUND && d < 2 && !still)
        if (!k_askdisk(d, "RD2 TREIBER")) { e = RD_ERR_NODISK; break; }
    if (d < 2) {
        if (!e) { x->drive = (BYTE)(d + 1); medium(x, d); }   /* fuer reload */
        if (sn) DiskRequest(d + 1, sn, lab);      /* vorige Diskette zurueck */
    }
    return e;
}
HMOD RDK ModLoad(LPCSTR name)
{
    WORD m, n = 0, i, e; LPCSTR s; MODUL __far *x;
    if ((still = (BYTE)(*name == '?')) != 0) name++;
    for (s = name; *s; s++) if (*s == ':' || *s == '\\') break;
    /* schon geladen? (gleicher Pfad) */
    for (i = 1; i <= MAXMOD; i++) if (DA(i)) {
        const char __far *a = MD(i)->path; LPCSTR b = name; WORD j = 0;
        if (!*s) {
            const char *h = k_home; while (*h && *a == *h) a++, h++;
            if (*h) { h = "\\TREIBER\\"; a = MD(i)->path + 2; while (*h && *a == *h) a++, h++; if (*h || MD(i)->path[1] != ':') continue; }   /* oder aus <LW>:\TREIBER\ */
        }
        while (*a && *b && (*a | 0x20) == (*b | 0x20)) a++, b++, j++;
        if (!*a && !*b) { MD(i)->refs++; return i; }
    }
    if (!(m = platz())) return 0;
    x = MD(m);
    if (!*s) { const char *h = k_home; while (*h && n < 50) x->path[n++] = *h++; }
    while (*name && n < 65) x->path[n++] = *name++;
    x->path[n] = 0;
    x->used = 1; x->refs = 1; x->lock = 0; x->loaded = 0; x->drive = 0; x->xp = 0;
    if (x->path[1] == ':') {
        WORD d = (WORD)((x->path[0] | 0x20) - 'a');
        if (d < 2 && !medium(x, d)) x->drive = (BYTE)(d + 1);
    }
    if ((e = load(m)) != 0 && (e != RD_ERR_NOTFOUND || *s || (e = treiber(m)) != 0)) { x->used = 0; zurueck(m); return FAIL(e); }
    return m;
}
/* KernHome (22.12.2026): Die Installation hat Diskette 1 kopiert, RD2 laeuft ab jetzt von der Festplatte. Module, Programme und der
 * Rest fuer den Neustart zeigen danach auf den neuen Ordner; niemand fragt mehr nach Diskette 1. */
static void umzug(char __far *p, LPCSTR neu)      /* p liegt im alten Ordner: Pfad umschreiben */
{
    char t[80]; WORD i = 0, n = 0;
    while (k_home[i] && (p[i] | 0x20) == (k_home[i] | 0x20)) i++;
    if (k_home[i]) return;
    while (*neu && n < 60) t[n++] = *neu++;
    while (p[i] && n < 65) t[n++] = p[i++];
    t[n] = 0;
    for (i = 0; i <= n; i++) p[i] = t[i];
}
WORD RDK KernHome(LPCSTR neu)
{
    WORD i;
    profile_flush(); INIRAM[0] = 0;               /* INSTALL hat RD2.INI schon in den neuen Ordner geschrieben */
    for (i = 1; i <= MAXMOD; i++) if (DA(i)) { umzug(MD(i)->path, neu); if (MD(i)->path[0] == neu[0]) MD(i)->drive = 0; }
    for (i = 1; i < MAXTASK; i++) if (k_task[i].state != T_FREE && k_task[i].xs) umzug(TX(&k_task[i])->path, neu);
    for (i = 0; neu[i] && i < 64; i++) k_home[i] = neu[i];
    k_home[i] = 0; k_stubhome();
    k_out(k_home, 2);
    return 0;
}
/* Modul wirklich entfernen, wenn niemand es mehr braucht und kein Aufruf darin laeuft */
static void unload(WORD m)
{
    MODUL __far *x = MD(m); WORD i;
    if (x->refs || (x->lock & 0x7FFF)) return;
    if (x->loaded) mem_put(x->base);
    x->used = x->loaded = 0;
    for (i = 0; i < nth; i++) if (th[i].mod == m) th[i].mod = 0;   /* alte Sprungstuecke ungueltig */
    zurueck(m);
}
void RDK ModFree(HMOD m)
{
    if (!DA(m) || !MD(m)->refs) return;
    MD(m)->refs--;
    unload(m);
}
FARPROC RDK ModProc(HMOD m, WORD nr)
{
    WORD i; BYTE *c; WORD __far *g = (WORD __far *)&rd_gateptr;
    if (!DA(m) || nr < 1) return (FARPROC)FAIL(RD_ERR_HANDLE);
    if (MD(m)->loaded && nr > MD(m)->nexp) return (FARPROC)FAIL(RD_ERR_NOTFOUND);
    for (i = 0; i < nth; i++) if (th[i].mod == m && th[i].nr == nr) break;
    if (i == nth) for (i = 0; i < nth && th[i].mod; i++) ;          /* freies Sprungstueck? */
    if (i == nth) {
        if (nth >= MAXTHUNK) return (FARPROC)FAIL(RD_ERR_FULL);
        nth++;
    }
    if (th[i].mod != m || th[i].nr != nr) {
        th[i].mod = (BYTE)m; th[i].nr = (BYTE)nr;
        c = thcode[i];
        c[0] = 0xB8; c[1] = (BYTE)i; c[2] = (BYTE)(i >> 8);  /* MOV AX, i */
        c[3] = 0xEA;                                        /* JMP FAR modgate */
        c[4] = (BYTE)g[0]; c[5] = (BYTE)(g[0] >> 8); c[6] = (BYTE)g[1]; c[7] = (BYTE)(g[1] >> 8);
    }
    return (FARPROC)(void __far *)thcode[i];
}

static RUECK rs0[6];                              /* der Kern selbst (Task 0) hat keinen TASKX und ruft nicht verschachtelt */
#define RS(t) ((t)->xs ? TX(t)->rs : (RUECK __far *)rs0)
/* aus modgate: Ziel liefern, Ruecksprung merken. Laeuft mit dem Stack des Aufrufers. */
DWORD __cdecl mod_enter(WORD idx, WORD ip, WORD cs)
{
    TASK *t = &k_task[k_cur]; RUECK __far *r; WORD m = th[idx].mod, nr = th[idx].nr; MODUL __far *x = MD(m);
    /* ungueltig, Stapel voll, nicht nachladbar oder Funktion fehlt (Grund: RD /D, Modulliste): sagen, noch einmal, sonst Programm beenden */
    while (!m || !ms[m] || !x->used || t->rsp >= (k_cur ? RSMAX : 6) || (!x->loaded && reload(m)) || nr > x->nexp || !x->tab[nr - 1]) {
        k_out("Modulaufruf scheitert", 2);
        if (!k_askdisk(FR_MODUL, t->name)) TaskKill(k_cur, 0xFFFE);
    }
    r = RS(t) + t->rsp++; r->ip = ip; r->cs = cs; r->mod = (BYTE)m;
    x->lock++; x->stamp = ++k_stamp;
    return (DWORD)x->tab[nr - 1];
}
DWORD __cdecl mod_leave(void)
{
    TASK *t = &k_task[k_cur]; RUECK __far *r; WORD m;
    if (!t->rsp) { k_out("mod_leave ohne mod_enter", 2); TaskKill(k_cur, 0xFFFD); }   /* Ruecksprungkette kaputt: Task beenden statt blind springen (Audit 24.11.) */
    r = RS(t) + --t->rsp;
    m = r->mod;
    MD(m)->lock--;
    if (!MD(m)->refs) unload(m);                   /* ModFree waehrend des Aufrufs */
    return ((DWORD)r->cs << 16) | r->ip;
}
void mod_unwind(TASK *t)
{
    WORD m;
    while (t->rsp) { t->rsp--; m = RS(t)[t->rsp].mod; MD(m)->lock--; if (!MD(m)->refs) unload(m); }
}

/* Systemmodul (RDGDI, spaeter RDUSER ...): Export k+2 wird API base+k, extra: Paare
   (Export, API), mit 0 beendet. Export 1 ist der Abschluss beim Beenden von RD.
   Nicht verwerfbare Systemmodule bleiben bis zum Ende fest im Speicher: ihre Exporte kommen
   direkt in die API-Tabelle (ohne Sprungstueck, spart je Aufruf mod_enter/mod_leave). */
static FARPROC sysp(HMOD m, WORD nr) { return (MD(m)->flags & PF_DISCARD) ? ModProc(m, nr) : (FARPROC)MD(m)->tab[nr - 1]; }
HMOD k_sysmod(const char *name, WORD base, WORD n, const WORD *extra)
{
    HMOD m = ModLoad(name); WORD k;
    if (!m) return 0;
    for (k = 0; k < n && k + 2 <= MD(m)->nexp; k++)
        if (MD(m)->tab[k + 1]) rd_api[base + k] = sysp(m, k + 2);
    for (; extra && extra[0]; extra += 2)
        if (extra[0] <= MD(m)->nexp && MD(m)->tab[extra[0] - 1]) rd_api[extra[1]] = sysp(m, extra[0]);
    if (MD(m)->flags & PF_DISCARD) { mem_put(MD(m)->base); MD(m)->loaded = 0; }   /* verwerfbar: erst beim ersten Aufruf laden */
    return m;
}
void k_modrest(HMOD ausser)                       /* Ende von RD: von Programmen geladene Module (RDTCP ueber RDKX); RDAUSL nicht (ausser, endet nach der Speicherpruefung) */
{
    WORD m;
    for (m = 1; m <= MAXMOD; m++) if (m != ausser && DA(m) && MD(m)->refs) { MD(m)->refs = 1; if (MD(m)->flags & PF_DISCARD) ModFree(m); else k_sysend(m); }   /* verwerfbare (RDHW, SHELLX, DATFTP ...): Export 1 ist dort eine gewoehnliche Funktion mit Parametern */
}
void __far *k_modraw(HMOD m, WORD nr)
{
    MODUL __far *x = MD(m);
    if (!DA(m) || !x->loaded || nr < 1 || nr > x->nexp) return 0;
    return x->tab[nr - 1];
}
void k_sysend(HMOD m)
{
    MODUL __far *x;
    if (!DA(m)) return;
    x = MD(m);
    if (x->loaded && x->nexp && x->tab[0])
        ((void (__far __pascal *)(void))x->tab[0])();
    ModFree(m);
}

void mod_api(void)
{
    mem_mod_discard = mdiscard; mem_mod_stamp = mstamp;
    KAPI(KernHome, KernHome); KAPI(ModLoad, ModLoad); KAPI(ModFree, ModFree); KAPI(ModProc, ModProc);
}
