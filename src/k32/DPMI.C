/* DPMI.C - DPMI-0.9-Host im RD2-Kern fuer 16- und 32-Bit-Programme (docs/KERN32.md)
 *
 * Programme laufen in Ring 3 mit IOPL 3 und eigener LDT, im selben Adressraum wie die V86-Aufgabe: linear unter 110000h ist der
 * untere Speicher. Die rohe Umschaltung schreibt nur den Rahmen um und merkt sich nichts, RD2-Tasks duerfen sie also verschraenken.
 * IRQs und Ausnahmen fuer Behandler im Programm laufen geschachtelt auf einem eigenen Stapel; der Rahmen liegt wie bei CWSDPMI:
 * erst der Rueckweg zum Kern, dahinter der unterbrochene Rahmen, den der Behandler aendern darf. */
#include "K.H"
#define NLDT 1024
#define BID(i) (KB_TREIBER + 6 + (i))              /* Kennung der Stuecke eines Blocks in XMS.C */
#define SELS 0x2B                                 /* Ring-3-Code fuer PSTUBS */
#define P_INT 0                                   /* + n: Vorgabe-Interrupt n */
#define P_EX 0x100                                /* + n: Vorgabe-Ausnahme n */
#define P_IRET 0x120
#define P_RETF 0x121
#define P_P2R 0x122
#define P_SAVE 0x123
#define P_CBRET 0x124
#define PMSTK 16384
typedef struct { u16 sel; u32 off; } VEK;
typedef struct CLIENT_ {
    u8 da, b32, envum, em; u16 psp, env, stksel; u32 *ldt, stk, pmsp; u8 bel[NLDT]; VEK pmint[256], ex[32];
} CLIENT;
static struct BLK { u8 da, cl; u16 nx; u32 lin, n; } *blk; static int nblk;   /* n in Seiten; nx: Kette nach lin ab blk[0], 0 = Ende */
static struct { u32 phys, lin, n; u8 tr; } phb[32]; static u32 phlin = 0x80000000UL;

/* Zeiger eines Programms: der Kern prueft die Seiten selbst, denn Ring 0 darf ueberall schreiben. ESD: n Bytes ab ES:(E)DI oder Fehler 8021h */
#define ESD(f, n) if (!(p = zeig2f((u16)(f)->kes, (f)->edi, n))) return 0x8021
static u16 vek(VEK *v); static u8 *zeig2f(u16 s, u32 off, u32 n); static u32 *pte(u32 lin, int neu);
static u8 *da(u32 a, u32 n)                       /* gehoeren die n Bytes ab a dem Programm? Sonst 0 */
{
    u32 r, *t; if (!n) return (u8 *)BOUNCE; if (a < 0x110000UL && n <= 0x110000UL - a) return (u8 *)a;   /* der untere Speicher ist immer da */
    if (a >= KBASE || n > KBASE - a) return 0; for (r = a >> 12; r <= (a + n - 1) >> 12; r++) if (!(t = pte(r << 12, 0)) || (*t & 7) != 7) return 0;
    return (u8 *)a;
}
static u32 basis(u16 s)
{
    u32 *d; if (s == SELS) return PSTUBS; if ((s & ~3) == 0x40) return 0x400; if (!dm.cl || !(s & 4) || (s >> 3) >= NLDT) return 0;
    d = dm.cl->ldt + (s >> 3) * 2; return d[0] >> 16 | (d[1] & 0xFF) << 16 | (d[1] & 0xFF000000UL);
}
static u32 grenze(u16 s) { u32 *d, g; if (s == SELS) return 0x3FF; d = dm.cl->ldt + (s >> 3) * 2; g = (d[0] & 0xFFFF) | (d[1] & 0xF0000UL); return d[1] & 0x800000UL ? g << 12 | 0xFFF : g; }
u16 dpmi_psp(void) { return dm.cl ? dm.cl->psp : 0; }
u16 dpmi_env(u16 p) { int i; for (i = 0; i < dm.ncl; i++) if (dm.kl[i]->psp == p && dm.kl[i]->envum) return dm.kl[i]->env; return 0; }
/* 0E01h: ein Programm mit eigener Nachbildung des Koprozessors braucht EM, solange es im Schutzmodus laeuft, sonst kaeme nie Ausnahme 7. Im V86-Modus
 * bleibt EM, wie es war: dort scheiterte sonst die uebliche Erkennung. em: 1 kein Koprozessor da, 2 vom Programm verlangt */
void k_setcr0(u32 v); u32 k_dr6(void); void k_setdr6(u32 v); void k_setdr7(u32 v); void k_setdr(u32 *v);
#pragma aux k_setcr0 = "mov cr0,eax" parm [eax];
#pragma aux k_dr6 = "mov eax,dr6" value [eax];
#pragma aux k_setdr6 = "mov dr6,eax" parm [eax];
#pragma aux k_setdr7 = "mov dr7,eax" parm [eax];
#pragma aux k_setdr = "mov ecx,[eax]" "mov dr0,ecx" "mov ecx,[eax+4]" "mov dr1,ecx" "mov ecx,[eax+8]" "mov dr2,ecx" "mov ecx,[eax+12]" "mov dr3,ecx" parm [eax] modify [ecx];
void dpmi_em(FRAME *f)
{
    static u8 ist, an; int e = dm.cl && dm.cl->em && !(f->fl & F_VM); if (e == ist) return;
    if (e) { an = (u8)(k_cr0() & 4); k_setcr0(k_cr0() | 4); } else if (!an) k_setcr0(k_cr0() & ~4UL); ist = (u8)e;
}
/* Haltepunkte aus 0B00h: die Adressen liegen im Speicher des Programms, melden kann sich aber auch der Kern, wenn er dorthin schreibt */

static void wsetzen(void) { u32 i, v = dm.w7; for (i = 0; i < 4; i++) if (!(dm.wda >> i & 1)) v &= ~(0xF0000UL << i * 4 | 3UL << i * 2); dm.w7 = v; k_setdr7(0); k_setdr(dm.wadr); k_setdr6(0); k_setdr7(v | 0x300); }
int dpmi_wacht(FRAME *f)
{
    u32 t, i; if (!dm.wda) return 0; t = k_dr6(); k_setdr6(0); if (!(t & dm.wda)) return 0; dm.wtreffer |= (u8)(t & dm.wda);
    for (i = 0; i < 4; i++) if (t & dm.wda & 1 << i && !(dm.w7 >> (16 + i * 4) & 3)) f->fl |= F_RF;   /* Befehl an der Adresse noch ausfuehren */
    return !(f->cs & 3) && !(f->fl & F_VM) || f->fl & F_VM && !(t & 0x4000) || !(f->fl & F_VM) && !vek(&dm.cl->pmint[1]) && !vek(&dm.cl->ex[1]);   /* wer keinen Behandler hat, fragt mit 0B02h */
}
static int wacht(FRAME *f)                        /* 0B00h bis 0B03h */
{
    u32 a = (u32)BX(f) << 16 | CX(f), i = BX(f), n = DL(f);
    if (AL(f)) { if (i > 3 || !(dm.wda >> i & 1) || dm.wcl != dm.ncl) return 0x8023; if (AL(f) == 1) { dm.wda &= ~(1 << i); wsetzen(); } if (AL(f) == 2) AX(f) = (u16)(dm.wtreffer >> i & 1); else dm.wtreffer &= ~(1 << i); return 0; }
    if (n != 1 && n != 2 && n != 4 || DH(f) > 2 || a & (n - 1)) return 0x8021; if (!da(a, n)) return 0x8025; if (dm.wda && dm.wcl != dm.ncl) return 0x8016;
    for (i = 0; i < 4 && dm.wda >> i & 1; i++) ; if (i == 4) return 0x8016;
    dm.wcl = (u8)dm.ncl; dm.wda |= 1 << i; dm.wtreffer &= ~(1 << i); dm.wadr[i] = a; dm.w7 &= ~(0xF0000UL << i * 4); dm.w7 |= 2UL << i * 2 | (DH(f) == 0 ? 0 : (n - 1) << 2 | (DH(f) == 1 ? 1 : 3)) << (16 + i * 4); wsetzen(); BX(f) = (u16)i; return 0;
}
static int gut(u16 s) { return dm.cl && (s & 4) && (s >> 3) < NLDT && dm.cl->bel[s >> 3]; }
static int segok(u16 s, int art)                  /* art 0 Daten, 1 Code, 2 Stapel */
{
    u32 a; if (s == SELS) return art == 1; if (!art && (s < 4 || (s & ~3) == 0x40)) return 1; if (!gut(s)) return 0;
    a = dm.cl->ldt[(s >> 3) * 2 + 1]; if (!(a & 0x8000)) return 0;
    if (art == 1) return (a & 0x800) != 0; if (art == 2) return (a & 0xA00) == 0x200; return (a & 0xA00) != 0x800;
}
static u16 vek(VEK *v) { if (v->sel && (!segok(v->sel, 1) || v->off > grenze(v->sel))) v->sel = 0; return v->sel; }   /* eingehaengt und noch gueltig? DOS/4GW gibt beim Beenden den Code seines INT-31h-Behandlers frei und ruft weiter INT 31h */
static void setbas(u16 s, u32 b) { u32 *d = dm.cl->ldt + (s >> 3) * 2; d[0] = (d[0] & 0xFFFF) | b << 16; d[1] = (d[1] & 0x00FFFF00UL) | (b >> 16 & 0xFF) | (b & 0xFF000000UL); }
static void setgr(u16 s, u32 g) { u32 *d = dm.cl->ldt + (s >> 3) * 2; d[1] &= 0xFF70FFFFUL; if (g > 0xFFFFF) { g >>= 12; d[1] |= 0x800000UL; } d[0] = (d[0] & 0xFFFF0000UL) | (g & 0xFFFF); d[1] |= g & 0xF0000UL; }
static u16 ldtneu(u32 n)                          /* n Selektoren hintereinander, 0 = keine */
{
    u32 i, k = 0; if (!n) return 0;
    for (i = 2; i < NLDT; i++) { k = dm.cl->bel[i] ? 0 : k + 1; if (k == n) { i -= n - 1; for (k = 0; k < n; k++) { dm.cl->bel[i + k] = 1; dm.cl->ldt[(i + k) * 2] = 0; dm.cl->ldt[(i + k) * 2 + 1] = 0xF200; } return (u16)(i << 3 | 7); } }
    return 0;
}
static u16 selneu(u32 b, u32 g, u32 recht) { u16 s = ldtneu(1); if (s) { setbas(s, b); setgr(s, g); dm.cl->ldt[(s >> 3) * 2 + 1] = (dm.cl->ldt[(s >> 3) * 2 + 1] & 0xFFBF00FFUL) | recht; } return s; }
void dpmi_ldt(void) { k_lldt((u16)(dm.cl ? 0x20 : 0)); }
static void waehle(void)                          /* LDT des laufenden Programms */
{
    u32 b; dm.cl = dm.ncl ? dm.kl[dm.ncl - 1] : 0; if (!dm.cl) { k_lldt(0); return; }
    b = (u32)dm.cl->ldt; gdt[8] = b << 16 | (NLDT * 8 - 1); gdt[9] = (b & 0xFF000000UL) | 0x8200 | (b >> 16 & 0xFF); k_lldt(0x20);
}

/* ---- Speicher ---- */
static u32 *pte(u32 lin, int neu)
{
    u32 *d = (u32 *)P2V(k_cr3() & ~4095UL) + (lin >> 22), p;
    if (!(*d & 1)) { if (!neu || !(p = pg_alloc())) return 0; *d = p | 7; }
    return (u32 *)P2V(*d & ~4095UL) + (lin >> 12 & 1023);
}
static int freilin(u32 n, u32 *lin)               /* erste Luecke im Bereich der Programme, zwischen zwei Bloecken bleibt eine Seite frei */
{
    u32 a = 0x10000000UL; int i;
    for (i = blk[0].nx; i && blk[i].lin < a + (n << 12) + 4096; i = blk[i].nx) a = blk[i].lin + (blk[i].n << 12) + 4096;
    *lin = a; return a + (n << 12) <= 0x80000000UL && a + (n << 12) >= a;
}
static void blkein(int id) { int v = 0; while (blk[v].nx && blk[blk[v].nx].lin < blk[id].lin) v = blk[v].nx; blk[id].nx = blk[v].nx; blk[v].nx = (u16)id; }
static void blkaus(int id) { int v = 0; while (blk[v].nx && blk[v].nx != id) v = blk[v].nx; if (blk[v].nx) blk[v].nx = blk[id].nx; }
static void blkfrei(int id)
{
    u32 i, *t; for (i = 0; i < blk[id].n; i++) if ((t = pte(blk[id].lin + (i << 12), 0)) != 0) *t = 0;
    kb_free(BID(id)); blk[id].da = 0; blkaus(id); k_flush();
}
static void kuerzen(int id, u32 lin, u32 von, u32 bis)   /* Seiten bis..von-1 ab lin zurueck, von hinten */
{
    u32 *t, k, p; while (von > bis) {
        t = pte(lin + ((von - 1) << 12), 0); p = *t & ~4095UL; for (k = 1; k < von - bis && (*pte(lin + ((von - 1 - k) << 12), 0) & ~4095UL) == p - (k << 12); k++) ;   /* nur, was auch physisch zusammenhaengt: ein Stueck kann spaeter gewachsen sein als das danach belegte */
        k = kb_kurz(BID(id), p, k); while (k--) { von--; t = pte(lin + (von << 12), 0); *t = 0; } }
    k_flush();
}
static int fuellen(int id, u32 lin, u32 von, u32 bis)   /* Seiten von..bis-1 ab lin belegen; 0 = kein Speicher, dann ist nichts belegt */
{
    u32 i, k, j, p, *t; for (i = von; i < bis; i += 1024 - (((lin >> 12) + i) & 1023)) if (!pte(lin + (i << 12), 1)) return 0;   /* erst die Seitentabellen */
    for (i = von; i < bis; i += k) {
        k = bis - i; if (!(p = kb_alloc(&k, BID(id)))) { kuerzen(id, lin, i, von); return 0; }
        for (j = 0; j < k; j++) { t = pte(lin + ((i + j) << 12), 0); *t = p + (j << 12) | 7; }
    }
    k_flush(); return 1;
}
static int blkneu(u32 bytes)                      /* 0 = kein Speicher */
{
    int id; u32 n = (bytes + 4095) >> 12, lin;
    if (!bytes || bytes > 0x70000000UL) return 0;
    for (id = 1; id <= nblk && blk[id].da; id++) ;
    if (id > nblk || !freilin(n, &lin)) return 0;
    if (kb_frei() / 4 < n || pg_frei < (n >> 10) + 3 || !fuellen(id, lin, 0, n)) return 0;
    blk[id].da = 1; blk[id].cl = (u8)dm.ncl; blk[id].lin = lin; blk[id].n = n; blkein(id); return id;
}
static int blkgr(int id, u32 bytes)               /* 0503h: am Ort, sonst die Seiten an eine andere Stelle haengen; kopiert wird nie. 0 = geht nicht, alles wie vorher */
{
    u32 n = (bytes + 4095) >> 12, alt = blk[id].n, lin = blk[id].lin, neu = lin, i, *t; int f = blk[id].nx;
    if (!bytes || bytes > 0x70000000UL) return 0;
    if (n <= alt) { kuerzen(id, lin, alt, n); blk[id].n = n; return 1; }
    if (kb_frei() / 4 < n - alt || pg_frei < (n >> 10) + 3) return 0;
    if (lin + (n << 12) > 0x80000000UL || f && blk[f].lin < lin + (n << 12) + 4096) { if (!freilin(n, &neu)) return 0; for (i = 0; i < alt; i += 1024 - (((neu >> 12) + i) & 1023)) if (!pte(neu + (i << 12), 1)) return 0; }
    if (!fuellen(id, neu, alt, n)) return 0; blk[id].n = n; if (neu == lin) return 1;
    for (i = 0; i < alt; i++) { t = pte(lin + (i << 12), 0); *pte(neu + (i << 12), 0) = *t; *t = 0; }
    k_flush(); blkaus(id); blk[id].lin = neu; blkein(id); return 1;
}
/* Geraetespeicher; gleiche Abbildung wird wieder benutzt; 0 = Fehler. tr: fuer einen Treiber, dann ohne Benutzerbit. Programme bekommen Karten,
 * aber weder Hauptspeicher (Kern, Treiber, fremde Bloecke) noch Seiten, die ein Treiber abgebildet hat */
static u32 abbild(u32 phys, u32 len, int tr)
{
    u32 a = phys & ~4095UL, s = phys >> 12, z = (phys + len - 1) >> 12, n = z - s + 1, i, q, *t; int k;   /* s bis z: Seitennummern, denn das Ende kann genau bei 4 GB liegen */
    if (phys + len <= 0x110000UL && phys + len >= phys) return phys;
    if (!len || phys + len - 1 < phys || !tr && a < ramende) return 0;
    for (k = 0; k < 32 && phb[k].n; k++) if (q = phb[k].phys >> 12, !tr && phb[k].tr) { if (s < q + phb[k].n && q <= z) return 0; }
        else if (phb[k].tr == tr && s >= q && z < q + phb[k].n) return phb[k].lin + (phys - phb[k].phys);
    if (k == 32 || !n || n > 0x20000 || phlin + (n << 12) > 0xB0000000UL) return 0;
    for (i = 0; i < n; i++) { if (!(t = pte(phlin + (i << 12), 1))) return 0; *t = a + (i << 12) | (tr ? 0x13 : 0x17); }
    k_flush(); phb[k].phys = a; phb[k].lin = phlin; phb[k].n = n; phb[k].tr = (u8)tr; phlin += (n + 1) << 12; return phb[k].lin + (phys - a);
}

u32 dpmi_abbild(u32 phys, u32 n) { return abbild(phys, n, 1); }
int dpmi_abbildweg(int k)                         /* gescheiterter Treiber: alles ab Nummer k; < 0: naechste freie Nummer */
{
    u32 i, *t; int m; for (m = 0; m < 32 && phb[m].n; m++) ; if (k < 0) return m;
    while (m > k) { m--; for (i = 0; i < phb[m].n; i++) if ((t = pte(phb[m].lin + (i << 12), 0)) != 0) *t = 0; phlin = phb[m].lin; phb[m].n = 0; } k_flush(); return m;
}
/* ---- Wechsel ---- */
static void nach_pm(FRAME *f, u16 cs, u32 ip, u16 ss, u32 sp, u16 ds, u16 es)
{
    f->fl = (f->fl & ~(F_VM | 0x14100UL)) | 0x3002; f->cs = cs; f->eip = ip; f->ss = ss; f->esp = sp; f->kds = ds; f->kes = es; f->kfs = f->kgs = 0;
}
static void nach_rm(FRAME *f, u16 cs, u16 ip, u16 ss, u16 sp, u16 ds, u16 es)
{
    f->fl = (f->fl & ~0x14100UL) | F_VM | 0x3002; f->cs = cs; f->eip = ip; f->ss = ss; f->esp = sp; f->ds = ds; f->es = es; f->fs = f->gs = 0; f->kds = f->kes = f->kfs = f->kgs = 0;
}
static void roh(FRAME *f)                         /* 0306h: AX DS, CX ES, DX SS, (E)BX (E)SP, SI CS, (E)DI (E)IP */
{
    if (f->fl & F_VM) { if (!dm.cl) dos_sturz(f, "Umschaltung ohne DPMI-Programm", 0); nach_pm(f, SI(f), dm.cl->b32 ? f->edi : DI(f), DX(f), dm.cl->b32 ? f->ebx : BX(f), AX(f), CX(f)); }
    else nach_rm(f, SI(f), DI(f), DX(f), BX(f), AX(f), CX(f));
}
static u8 *pstk(FRAME *f, u32 sp, u32 n) { u8 *p = da(basis((u16)f->ss) + sp, n); if (!p) dos_sturz(f, "falscher Stapel", dm.cl->psp); return p; }
static u32 gross_(FRAME *f) { return dm.cl->ldt[((u16)f->ss >> 3) * 2 + 1] & 0x400000UL; }   /* Stapel mit ESP */
static void ppush(FRAME *f, u32 v)
{
    u32 n = dm.cl->b32 ? 4 : 2, g = dm.cl->b32 && gross_(f), sp = g ? f->esp - n : (u16)(f->esp - n); u8 *p = pstk(f, sp, n);
    if (n == 4) D(p) = v; else W(p) = (u16)v; if (g) f->esp = sp; else *(u16 *)&f->esp = (u16)sp;
}
static u32 ppop(FRAME *f)
{
    u32 v, n = dm.cl->b32 ? 4 : 2, sp = gross_(f) ? f->esp : (u16)f->esp; u8 *p = pstk(f, sp, n);
    v = n == 4 ? D(p) : W(p); sp += n; if (gross_(f)) f->esp = sp; else *(u16 *)&f->esp = (u16)sp;
    return v;
}
static void saeubern(FRAME *f) { if (!segok((u16)f->kds, 0)) f->kds = 0; if (!segok((u16)f->kes, 0)) f->kes = 0; if (!segok((u16)f->kfs, 0)) f->kfs = 0; if (!segok((u16)f->kgs, 0)) f->kgs = 0; }   /* tote Selektoren wuerden den Kern treffen */
static void piret(FRAME *f) { f->eip = ppop(f); f->cs = (u16)ppop(f); f->fl = (f->fl & 0xFFFF0000UL & ~0x14000UL) | (ppop(f) & 0x8FD5) | 0x3002; }

/* Behandler im Programm geschachtelt laufen lassen. ex < 0: Interrupt (IRET), sonst Ausnahme mit Fehlercode (RETF) */
/* Ende des Belegten auf dem Behandlerstapel: beim unterbrochenen Behandler selbst, sonst dort, wo der letzte den Schutzmodus verlassen hat */
static u32 stapel(FRAME *f)
{
    u32 sp = !(f->fl & F_VM) && (u16)f->ss == dm.cl->stksel ? f->esp : dm.cl->pmsp;
    if (sp > PMSTK || sp < 1536) dos_sturz(f, "Behandlerstapel voll", dm.cl->psp); return sp & ~3UL;
}
void dpmi_stand(FRAME *f) { if (dm.cl && (u16)f->ss == dm.cl->stksel) dm.cl->pmsp = f->esp; }   /* bei jedem Eintritt, auch beim IRQ: was der Kern danach selbst ruft (Takt, Leeren), legt sich darunter */
int dpmi_tief(u32 *sp) { *sp = dm.cl ? dm.cl->pmsp : PMSTK; return dm.tief; }
void dpmi_setz(int t, u32 sp) { dm.tief = t; if (dm.cl) dm.cl->pmsp = sp ? sp : PMSTK; }
static void pmlauf(VEK *z, FRAME *f, int ex, u8 n)
{
    FRAME g; int vm = (f->fl & F_VM) != 0;
    if (dm.tief >= 8) dos_sturz(f, "Behandler zu tief geschachtelt", dm.cl->psp);
    g = *f; if (vm) g.kds = g.kes = g.kfs = g.kgs = 0;
    g.fl = (f->fl & ~(u32)(F_VM | F_IF | F_TF | 0x14000)) | 0x3002; g.cs = z->sel | 3; g.eip = z->off; g.ss = dm.cl->stksel; g.esp = stapel(f);
    if (ex >= 0) { ppush(&g, f->ss); ppush(&g, f->esp); }
    ppush(&g, f->fl & 0xFFFF); if (vm) { ppush(&g, SELS); ppush(&g, P_IRET); } else { ppush(&g, f->cs); ppush(&g, f->eip); }
    if (ex >= 0) { ppush(&g, (u32)ex); ppush(&g, SELS); ppush(&g, P_RETF); }
    else { ppush(&g, g.fl); ppush(&g, SELS); ppush(&g, P_IRET); }
    dm.lauf_[dm.tief].f = f; dm.lauf_[dm.tief].n = n; dm.lauf_[dm.tief].gemeldet = 0; dm.lauf_[dm.tief].alt = dm.cl->pmsp; dm.cl->pmsp = g.esp; dm.tief++;
    saeubern(&g); dpmi_em(&g); v86_go(&g); dm.cl->pmsp = dm.lauf_[dm.tief].alt;
}
static void pmende(FRAME *h, int ex)              /* Behandler ist zurueck: Register und geaenderter Rahmen */
{
    FRAME *f = dm.lauf_[--dm.tief].f; int vm = (f->fl & F_VM) != 0;
    f->eax = h->eax; f->ebx = h->ebx; f->ecx = h->ecx; f->edx = h->edx; f->esi = h->esi; f->edi = h->edi; f->ebp = h->ebp;
    if (!vm) {
        if (ex) ppop(h);
        f->eip = ppop(h); f->cs = (u16)ppop(h); f->fl = (f->fl & ~0xFD5UL) | (ppop(h) & 0xFD5) | 0x3002;
        if (ex) { u32 sp = ppop(h); f->ss = (u16)ppop(h); f->esp = sp; }
        f->kds = h->kds; f->kes = h->kes; f->kfs = h->kfs; f->kgs = h->kgs;
    }
    v86_exit();
}
/* Interrupt n (IRQ, 1Ch, aus dem Kern 23h und 24h) erst dem Programm anbieten. 0: niemand da oder Vorgabe verlangt -> weiter im V86-Modus */
int dpmi_irq(FRAME *f, u8 n)
{
    if (!dm.cl || !vek(&dm.cl->pmint[n]) || dm.tief >= 7) return 0;
    pmlauf(&dm.cl->pmint[n], f, -1, n);
    return !dm.lauf_[dm.tief].gemeldet;
}
/* INT 2Fh im Kern: n Bytes ab s:off ganz im Segment und im vorhandenen Speicher? Sonst 0. n = 0: nicht gebraucht, zeigt dann in den Plattenpuffer */
static u8 *zeig2f(u16 s, u32 off, u32 n)
{
    u32 a, g = 0xFFFF, r; if (!n) return (u8 *)BOUNCE; if (s < 4 || !segok(s, 0)) return 0;
    if (!dm.cl->b32) off &= 0xFFFF;
    if ((s & ~3) != 0x40) { g = grenze(s); r = dm.cl->ldt[(s >> 3) * 2 + 1]; if ((r & 0xC00) == 0x400) { if (off <= g) return 0; g = r & 0x400000UL ? 0xFFFFFFFFUL : 0xFFFF; } }   /* nach unten wachsend */
    if (off > g || n - 1 > g - off) return 0; a = basis(s) + off; return da(a, n);
}
static u8 *text2f(u16 s, u32 off) { u8 *p; u32 i; for (i = 0; i < 4096 && (p = zeig2f(s, off + i, 1)) != 0; i++) if (!*p) return zeig2f(s, off, i + 1); return 0; }   /* mit Endezeichen */
static int dienst2f(FRAME *f)                     /* Kern-API (D7h) und Kerntreiber: die Zeiger sind Selektoren; neues CF, ungueltiger Puffer: AX = 9 */
{
    u16 ds = (u16)f->kds, es = (u16)f->kes; u8 al = AL(f), *dx = (u8 *)BOUNCE, *si = dx, *di;
    if (AH(f) == 0xD7) {
        di = zeig2f(es, f->edi, al == 1 ? 32 : al == 2 ? 20 : al == 0x10 ? 6 : al == 5 || al == 0x12 ? CX(f) : al >= 0x20 && al <= 0x22 ? 32 : al == 0x23 ? 64 : 0);
        si = al == 3 || al == 4 || al == 7 || al == 8 ? text2f(ds, f->esi) : zeig2f(ds, f->esi, al == 0x11 ? CX(f) : 0);
        if (!di || !si) { AX(f) = 9; return 1; } return kdrv_api(f, si, di);
    }
    if (AH(f) == 0xD5) { if (!(di = zeig2f(es, f->edi, al == 2 || al == 4 ? 32 : al == 6 ? CX(f) : 0))) { AX(f) = 9; return 1; } }   /* USB.K32 */
    else {                                        /* Laengen unbekannt: nur das erste Byte ist geprueft */
        if (!(dx = zeig2f(ds, f->edx, 1))) dx = (u8 *)BOUNCE; if (!(si = zeig2f(ds, f->esi, 1))) si = (u8 *)BOUNCE; if (!(di = zeig2f(es, f->edi, 1))) di = (u8 *)BOUNCE;
    }
    return kdrv_2f(f, dx, si, di, (int)(f->fl & F_CF));
}
static void spiegeln(FRAME *f, u8 n)              /* INT n aus dem Schutzmodus an DOS oder BIOS */
{
    FRAME r;
    if (n == 0x2F && (AH(f) == 0xD7 || kdrv_2fda(AH(f)))) { int c = dienst2f(f); f->fl = (f->fl & ~(u32)F_CF) | c; return; }
    fclr(&r); r.eax = f->eax; r.ebx = f->ebx; r.ecx = f->ecx; r.edx = f->edx; r.esi = f->esi; r.edi = f->edi; r.ebp = f->ebp; r.fl = f->fl;
    v86_int(n, &r);
    f->eax = r.eax; f->ebx = r.ebx; f->ecx = r.ecx; f->edx = r.edx; f->esi = r.esi; f->edi = r.edi; f->ebp = r.ebp; f->fl = (f->fl & ~0x8D5UL) | (r.fl & 0x8D5);
}

/* ---- Anfang und Ende ---- */
void dpmi_melden(FRAME *f) { AX(f) = 0; BX(f) = 1; CL(f) = (u8)k_cpu(); DX(f) = 0x5A; SI(f) = 0; f->es = STUBS >> 4; DI(f) = S_DPMI * 4; }
void dpmi_start(FRAME *f)                         /* CALL FAR im V86-Modus: AX Bit 0 = 32 Bit */
{
    u8 *sp = LIN(f->ss, f->esp); u16 ip = W(sp), cs = W(sp + 2), scs, sds, sss, ses; CLIENT *c;
    if (dm.ncl >= NCL) { f->fl |= F_CF; AX(f) = 0x8015; f->eip++; return; }
    k_a20(1); c = dm.kl[dm.ncl]; { u32 *l = c->ldt, s = c->stk; kset(c, 0, sizeof *c); c->ldt = l; c->stk = s; kset(l, 0, NLDT * 8); }
    c->da = 1; c->b32 = AX(f) & 1; c->psp = dos_psp(); c->pmsp = PMSTK; c->em = (u8)!k_fpu; dm.ncl++; waehle();
    dm.cl->stksel = selneu(dm.cl->stk, PMSTK - 1, 0x40F200UL);
    scs = selneu((u32)cs << 4, 0xFFFF, 0xFA00); sds = selneu((f->ds & 0xFFFF) << 4, 0xFFFF, 0xF200);
    sss = (u16)f->ss == (u16)f->ds ? sds : selneu((f->ss & 0xFFFF) << 4, 0xFFFF, 0xF200); ses = selneu((u32)c->psp << 4, 0xFF, 0xF200);
    { u8 *p = (u8 *)((u32)c->psp << 4); c->env = W(p + 0x2C); if (c->env && kcmp(p - 8, "RD2\0", 4)) { W(p + 0x2C) = selneu((u32)c->env << 4, 0xFFFF, 0xF200); c->envum = 1; } }   /* RD2 selbst liest seine Umgebung im V86-Modus */
    kprintf("K32: DPMI-Programm %u Bit, PSP %x\n", c->b32 ? 32 : 16, c->psp);
    nach_pm(f, scs, ip, sss, (u16)(f->esp + 4), sds, ses); f->fl &= ~(u32)F_CF;
}
static void raeumen(void)                         /* oberstes Programm abraeumen */
{
    int i; CLIENT *c = dm.kl[dm.ncl - 1];
    for (i = 1; i <= nblk; i++) if (blk[i].da && blk[i].cl == dm.ncl) blkfrei(i);
    for (i = 0; i < 16; i++) if (dm.cb[i].cl == dm.ncl) kset(&dm.cb[i], 0, sizeof dm.cb[i]);   /* Rueckrufe samt Selektor gehoeren zu dieser LDT */
    if (dm.wda && dm.wcl == dm.ncl) { dm.wda = 0; wsetzen(); }
    if (c->envum) W(((u32)c->psp << 4) + 0x2C) = c->env;
    c->da = 0; dm.ncl--; waehle(); kprintf("K32: DPMI-Programm zu Ende\n");
}
void dpmi_weg(u16 psp) { while (dm.ncl && dm.kl[dm.ncl - 1]->psp == psp) raeumen(); }
void dpmi_ende(FRAME *f, u16 ax)                  /* 4Ch im Schutzmodus: erst aufraeumen, dann 4Ch im V86-Modus */
{
    u16 p = dm.cl->psp; if (kdrv_wartet(dos_ebene(p))) dos_spaeter(p, (u8)ax, 0, 0); raeumen();
    nach_rm(f, STUBS >> 4, ENDCODE - STUBS, ENDSTK >> 4, 0x100, p, p); AX(f) = ax; f->fl |= F_IF;
    { const EBENE *e = dos_ebene(p); if (e ? k_tiefer(e) : dm.tief || v86_stufe()) k_basis(f, e); }
}

/* ---- INT 31h ---- */
static void rmholen(FRAME *r, u8 *p) { fclr(r); r->edi = D(p); r->esi = D(p + 4); r->ebp = D(p + 8); r->ebx = D(p + 16); r->edx = D(p + 20); r->ecx = D(p + 24); r->eax = D(p + 28); r->fl = W(p + 32); r->es = W(p + 34); r->ds = W(p + 36); r->fs = W(p + 38); r->gs = W(p + 40); r->eip = W(p + 42); r->cs = W(p + 44); r->esp = W(p + 46); r->ss = W(p + 48); }
static void rmgeben(FRAME *r, u8 *p) { D(p) = r->edi; D(p + 4) = r->esi; D(p + 8) = r->ebp; D(p + 16) = r->ebx; D(p + 20) = r->edx; D(p + 24) = r->ecx; D(p + 28) = r->eax; W(p + 32) = (u16)r->fl; W(p + 34) = (u16)r->es; W(p + 36) = (u16)r->ds; W(p + 38) = (u16)r->fs; W(p + 40) = (u16)r->gs; }
static void doswahl(u16 s, u32 seg, u32 par)      /* Selektor(en) fuer einen DOS-Block */
{
    u32 b = seg << 4, n = par ? par << 4 : 1, i; setbas(s, b); setgr(s, dm.cl->b32 || n <= 0x10000 ? n - 1 : 0xFFFF);
    for (i = 1; i < (n + 0xFFFF) >> 16; i++) { setbas((u16)(s + i * 8), b + (i << 16)); setgr((u16)(s + i * 8), n - (i << 16) > 0x10000 ? 0xFFFF : n - (i << 16) - 1); }
}
void dpmi_cbende(FRAME *h);
static u16 int31(FRAME *f)                        /* 0 = ok, sonst Fehlercode */
{
    u16 s = BX(f), n, w, g; u32 a, i; u8 *p; int e; FRAME r;
    switch (AX(f)) {
    case 0x0000: if (!CX(f)) return 0x8021; if (!(s = ldtneu(CX(f)))) return 0x8011; AX(f) = s; return 0;
    case 0x0001: if (!gut(s)) return 0x8022; dm.cl->bel[s >> 3] = 0; dm.cl->ldt[(s >> 3) * 2] = dm.cl->ldt[(s >> 3) * 2 + 1] = 0; return 0;
    case 0x0002:
        for (i = 2; i < NLDT; i++) if (dm.cl->bel[i] == 2 && basis((u16)(i << 3 | 7)) == (u32)s << 4) { AX(f) = (u16)(i << 3 | 7); return 0; }
        if (!(n = selneu((u32)s << 4, 0xFFFF, 0xF200))) return 0x8011; dm.cl->bel[n >> 3] = 2; AX(f) = n; return 0;
    case 0x0003: AX(f) = 8; return 0;
    case 0x0006: if (!gut(s) && (s & ~3) != 0x40 && s != SELS) return 0x8022; a = basis(s); CX(f) = (u16)(a >> 16); DX(f) = (u16)a; return 0;
    case 0x0007: if (!gut(s)) return 0x8022; setbas(s, (u32)CX(f) << 16 | DX(f)); return 0;
    case 0x0008: if (!gut(s)) return 0x8022; a = (u32)CX(f) << 16 | DX(f); if (a > 0xFFFFF && (a & 0xFFF) != 0xFFF) return 0x8021; setgr(s, a); return 0;
    case 0x0009: if (!gut(s)) return 0x8022; if ((CL(f) & 0x70) != 0x70) return 0x8021; dm.cl->ldt[(s >> 3) * 2 + 1] = (dm.cl->ldt[(s >> 3) * 2 + 1] & 0xFF2F00FFUL) | (u32)CL(f) << 8 | (u32)(CH(f) & 0xD0) << 16; return 0;
    case 0x000A: if (!gut(s)) return 0x8022; if (!(n = ldtneu(1))) return 0x8011; dm.cl->ldt[(n >> 3) * 2] = dm.cl->ldt[(s >> 3) * 2]; dm.cl->ldt[(n >> 3) * 2 + 1] = (dm.cl->ldt[(s >> 3) * 2 + 1] & 0xFFFF00FFUL) | 0xF200; AX(f) = n; return 0;
    case 0x000B: if (!gut(s)) return 0x8022; ESD(f, 8); kcpy(p, dm.cl->ldt + (s >> 3) * 2, 8); return 0;
    case 0x000C: if (!gut(s)) return 0x8022; ESD(f, 8); if ((p[5] & 0x70) != 0x70) return 0x8021; kcpy(dm.cl->ldt + (s >> 3) * 2, p, 8); return 0;
    case 0x000D: if (!(s & 4) || s >> 3 >= 16 || dm.cl->bel[s >> 3]) return 0x8011; dm.cl->bel[s >> 3] = 1; dm.cl->ldt[(s >> 3) * 2] = 0; dm.cl->ldt[(s >> 3) * 2 + 1] = 0xF200; return 0;
    case 0x0100:
        if ((e = dos_hol(s, &w, &g)) != 0) { BX(f) = g; return (u16)e; }
        if (!(n = ldtneu(s ? (((u32)s << 4) + 0xFFFF) >> 16 : 1))) { dos_frei(w); return 0x8011; } doswahl(n, w, s); AX(f) = w; DX(f) = n; return 0;
    case 0x0101: if (!gut(DX(f))) return 0x8022; a = basis(DX(f)); i = (dos_par((u16)(a >> 4)) * 16 + 0xFFFF) >> 16; if ((e = dos_frei((u16)(a >> 4))) != 0) return (u16)e;
        n = DX(f); if (!i) i = 1; for (; i--; a += 0x10000) { if (gut(n) && basis(n) == a) { dm.cl->bel[n >> 3] = 0; dm.cl->ldt[(n >> 3) * 2 + 1] = 0; } n += 8; } return 0;
    case 0x0102: if (!gut(DX(f))) return 0x8022; w = (u16)(basis(DX(f)) >> 4); a = (dos_par(w) * 16 + 0xFFFF) >> 16; if (!a) a = 1;   /* je 64 KB ein Selektor, hintereinander */
        for (i = a, n = DX(f) >> 3; i < ((u32)s * 16 + 0xFFFF) >> 16; i++) if (n + i >= NLDT || dm.cl->bel[n + i]) return 0x8011;
        if ((e = dos_gr(w, s, &g)) != 0) { BX(f) = g; return (u16)e; }
        while (a < i) { dm.cl->bel[n + a] = 1; dm.cl->ldt[(n + a) * 2] = 0; dm.cl->ldt[(n + a) * 2 + 1] = 0xF200; a++; } i = ((u32)s * 16 + 0xFFFF) >> 16; if (!i) i = 1;
        while (a > i) if (a--, n + a < NLDT && dm.cl->bel[n + a] && basis((u16)((n + a) << 3 | 7)) == ((u32)w << 4) + (a << 16)) { dm.cl->bel[n + a] = 0; dm.cl->ldt[(n + a) * 2 + 1] = 0; } doswahl(DX(f), w, s); return 0;
    case 0x0200: CX(f) = W(BL(f) * 4UL + 2); DX(f) = W(BL(f) * 4UL); return 0;
    case 0x0201: W(BL(f) * 4UL + 2) = CX(f); W(BL(f) * 4UL) = DX(f); return 0;
    case 0x0202: if (BL(f) > 31) return 0x8021; if (dm.cl->ex[BL(f)].sel) { CX(f) = dm.cl->ex[BL(f)].sel; a = dm.cl->ex[BL(f)].off; } else { CX(f) = SELS; a = P_EX + BL(f); } if (dm.cl->b32) f->edx = a; else DX(f) = (u16)a; return 0;
    case 0x0203: if (BL(f) > 31) return 0x8021; if (CX(f) != SELS && !segok(CX(f), 1)) return 0x8022; dm.cl->ex[BL(f)].sel = CX(f) == SELS ? 0 : CX(f); dm.cl->ex[BL(f)].off = dm.cl->b32 ? f->edx : DX(f); return 0;
    case 0x0204: if (dm.cl->pmint[BL(f)].sel) { CX(f) = dm.cl->pmint[BL(f)].sel; a = dm.cl->pmint[BL(f)].off; } else { CX(f) = SELS; a = P_INT + BL(f); } if (dm.cl->b32) f->edx = a; else DX(f) = (u16)a; return 0;
    case 0x0205: if (CX(f) != SELS && !segok(CX(f), 1)) return 0x8022; dm.cl->pmint[BL(f)].sel = CX(f) == SELS ? 0 : CX(f); dm.cl->pmint[BL(f)].off = dm.cl->b32 ? f->edx : DX(f); return 0;
    case 0x0300: case 0x0301: case 0x0302:
        ESD(f, 50); rmholen(&r, p); w = CX(f);
        { u8 kop[128]; u32 q = basis((u16)f->ss) + (dm.cl->b32 && dm.cl->ldt[((u16)f->ss >> 3) * 2 + 1] & 0x400000UL ? f->esp : (u16)f->esp); if (w > 64 || !da(q, w * 2UL)) return 0x8021; kcpy(kop, (u8 *)q, w * 2UL);
          e = AL(f); if (!e) v86_ruf(W(BL(f) * 4UL + 2), W(BL(f) * 4UL), &r, 1, kop, w); else v86_ruf((u16)r.cs, (u16)r.eip, &r, e == 2, kop, w); }
        ESD(f, 50); rmgeben(&r, p); return 0;    /* der Aufruf kann den Block freigegeben haben */
    case 0x0303:
        for (i = 0; i < 16 && dm.cb[i].da; i++) ; if (i == 16) return 0x8015;
        dm.cb[i].psel = (u16)f->kds; dm.cb[i].poff = dm.cl->b32 ? f->esi : SI(f); dm.cb[i].ssel = (u16)f->kes; dm.cb[i].soff = dm.cl->b32 ? f->edi : DI(f);
        if (dm.cb[i].cl != dm.ncl) { dm.cb[i].stk = 0; dm.cb[i].cl = (u8)dm.ncl; }
        if (!dm.cb[i].stk && !(dm.cb[i].stk = selneu(0, 0xFFFF, 0xF200))) return 0x8011; dm.cb[i].da = 1; CX(f) = CBSTUB >> 4; DX(f) = (u16)i; return 0;
    case 0x0304: if (CX(f) != CBSTUB >> 4 || DX(f) > 15 || !dm.cb[DX(f)].da || dm.cb[DX(f)].cl != dm.ncl) return 0x8024; dm.cb[DX(f)].da = 0; return 0;
    case 0x0305: AX(f) = 0; BX(f) = STUBS >> 4; CX(f) = S_RMSAVE * 4; SI(f) = SELS; if (dm.cl->b32) f->edi = P_SAVE; else DI(f) = P_SAVE; return 0;
    case 0x0306: BX(f) = STUBS >> 4; CX(f) = S_R2P * 4; SI(f) = SELS; if (dm.cl->b32) f->edi = P_P2R; else DI(f) = P_P2R; return 0;
    case 0x0400: AX(f) = 0x5A; BX(f) = 1; CL(f) = (u8)k_cpu(); DX(f) = 0x0870; return 0;
    case 0x0500: ESD(f, 0x30); kset(p, 0xFF, 0x30); a = kb_frei() >> 2; i = pg_frei > 8 ? (pg_frei - 8) << 10 : 0; if (a > i) a = i; D(p) = a << 12; D(p + 4) = D(p + 8) = a; D(p + 12) = 0x70000; D(p + 16) = xmsn >> 12; D(p + 20) = a; D(p + 24) = xmsn >> 12; D(p + 28) = 0x70000; D(p + 32) = 0; return 0;
    case 0x0501: if (!(e = blkneu((u32)s << 16 | CX(f)))) return 0x8013; BX(f) = (u16)(blk[e].lin >> 16); CX(f) = (u16)blk[e].lin; SI(f) = 0; DI(f) = (u16)e; return 0;
    case 0x0502: e = DI(f); if (SI(f) || !e || e > nblk || !blk[e].da || blk[e].cl != dm.ncl) return 0x8023; blkfrei(e); return 0;
    case 0x0503: e = DI(f); if (SI(f) || !e || e > nblk || !blk[e].da || blk[e].cl != dm.ncl) return 0x8023; if (!blkgr(e, (u32)s << 16 | CX(f))) return 0x8013;
        BX(f) = (u16)(blk[e].lin >> 16); CX(f) = (u16)blk[e].lin; return 0;
    case 0x0600: case 0x0601: case 0x0602: case 0x0603: case 0x0702: case 0x0703: case 0x0801: return 0;
    case 0x0604: BX(f) = 0; CX(f) = 4096; return 0;
    case 0x0800: a = abbild((u32)s << 16 | CX(f), (u32)SI(f) << 16 | DI(f), 0); if (!a) return 0x8021; BX(f) = (u16)(a >> 16); CX(f) = (u16)a; return 0;
    case 0x0900: case 0x0901: case 0x0902: n = (f->fl & F_IF) != 0; if (AL(f) == 0) f->fl &= ~(u32)F_IF; if (AL(f) == 1) f->fl |= F_IF; AL(f) = (u8)n; return 0;
    case 0x0B00: case 0x0B01: case 0x0B02: case 0x0B03: return (u16)wacht(f);
    case 0x0E00: AX(f) = (u16)((!k_fpu ? 0 : k_cpu() < 4 ? 0x3D : 0x4D) ^ (dm.cl->em & 2 ? k_fpu ? 3 : 2 : 0)); return 0;
    case 0x0E01: if (s & 1 && !(s & 2) && !k_fpu) return 0x8026; dm.cl->em = (u8)(s & 2 | !k_fpu); return 0;
    }
    return 0x8001;
}

/* ---- Fehler aus dem Schutzmodus ---- */
static void pmabbruch(FRAME *f, const char *g)
{
    if (!dm.cl) panik(g, f); dos_sturz(f, g, dm.cl->psp);
}
static void softint(FRAME *f, u8 n)               /* INT n im Programm; eip steht schon dahinter */
{
    if (vek(&dm.cl->pmint[n])) { u32 fl = f->fl; ppush(f, fl & (n == 1 ? 0xFFFF | F_RF : 0xFFFF)); ppush(f, f->cs); ppush(f, f->eip); f->fl &= ~(u32)(F_IF | F_TF); f->cs = dm.cl->pmint[n].sel; f->eip = dm.cl->pmint[n].off; return; }
    if (n == 0x31) { u16 e = int31(f); if (e) { AX(f) = e; f->fl |= F_CF; } else f->fl &= ~(u32)F_CF; return; }
    if (n == 0x21 && AH(f) == 0x4C) { dpmi_ende(f, AX(f)); return; }
    if (n == 0x2F && AX(f) == 0x1686) { AX(f) = 0; return; }
    spiegeln(f, n);
}
static void stueck(FRAME *f, u32 o)               /* HLT in PSTUBS */
{
    if (o < P_EX) {                               /* Vorgabe fuer INT n: spiegeln, IRET */
        if (dm.tief && dm.lauf_[dm.tief - 1].n == o && dm.lauf_[dm.tief - 1].f->fl & F_VM && !dm.lauf_[dm.tief - 1].gemeldet) dm.lauf_[dm.tief - 1].gemeldet = 1;   /* kam aus dem V86-Modus: dort danach zustellen, mit dem echten Rahmen */
        else if (o == 0x31 || o == 0x21) { u32 cs, ip, fl; ip = ppop(f); cs = ppop(f); fl = ppop(f); f->eip = ip; f->cs = (u16)cs; f->fl = (f->fl & ~0x8D5UL) | (fl & 0x200); { CLIENT *c = dm.cl; int m = dm.ncl; VEK v = c->pmint[o]; c->pmint[o].sel = 0; softint(f, (u8)o); if (dm.cl == c && dm.ncl == m) c->pmint[o] = v; } return; }
        else { FRAME m = *f; spiegeln(&m, (u8)o); f->eax = m.eax; f->ebx = m.ebx; f->ecx = m.ecx; f->edx = m.edx; f->esi = m.esi; f->edi = m.edi; f->ebp = m.ebp;
            piret(f); f->fl = (f->fl & ~0x8D5UL) | (m.fl & 0x8D5); return; }
        piret(f); return;
    }
    if (o < P_IRET) { f->vec = o - P_EX; pmabbruch(f, "Ausnahme ohne Behandler"); return; }
    switch (o) {
    case P_IRET: if (dm.tief) pmende(f, 0); break;
    case P_RETF: if (dm.tief) pmende(f, 1); break;
    case P_CBRET: if (dm.tief) dpmi_cbende(f); break;
    case P_P2R: roh(f); return;
    case P_SAVE: { u32 ip = ppop(f); f->cs = (u16)ppop(f); f->eip = ip; return; }
    }
    pmabbruch(f, "falscher Rueckweg");
}
static u8 *code(FRAME *f, int *k, int *a32)       /* bis zu 16 Bytes ab CS:EIP; *k: so viele Vorsaetze */
{
    static u8 b[20]; u32 a = basis((u16)f->cs) + f->eip, i; u8 *p = da(a, 16), *q; *a32 = (dm.cl->ldt[((u16)f->cs >> 3) * 2 + 1] & 0x400000UL) != 0;
    if (!p) { for (kset(b, 0, 20), i = 0; i < 16 && (q = da(a + i, 1)) != 0; i++) b[i] = *q; p = b; }
    for (*k = 0; *k < 12; ++*k) { u8 c = p[*k]; if (c == 0x67) *a32 ^= 1; else if (c != 0x66 && c != 0x2E && c != 0x36 && c != 0x3E && c != 0x26 && c != 0x64 && c != 0x65 && c != 0xF0 && c != 0xF2 && c != 0xF3) break; }
    return p;
}
int dpmi_istint(FRAME *f)                         /* #GP mit Vektornummer: steht dort wirklich ein INT? */
{
    int k, g; u8 *p; if (!dm.cl || (u16)f->cs == SELS || !gut((u16)f->cs)) return 1; p = code(f, &k, &g) + k; return *p == 0xCD && p[1] == f->err >> 3 || *p == 0xCC || *p == 0xCE;
}
/* Ausnahme v dem Programm geben. 1, 3 und 4 zuerst an den Interrupt aus 0205h, die anderen an den Behandler aus 0203h; ohne ihn gehen 0 bis 5 und 7 nach DPMI 0.9 an den Interrupt */
static int zustellen(FRAME *f, u32 v)
{
    int i, zuerst = v == 1 || v == 3 || v == 4;
    for (i = 0; i < 2; i++) if (i == zuerst) { if (vek(&dm.cl->ex[v & 31]) && dm.tief < 7) { pmlauf(&dm.cl->ex[v & 31], f, (int)f->err, (u8)v); return 1; } }
        else if (v < 8 && v != 6 && vek(&dm.cl->pmint[v])) { softint(f, (u8)v); return 1; }
    return 0;
}
void dpmi_trap(FRAME *f)                          /* Ausnahme aus Ring 3 ohne V86 */
{
    u32 v = f->vec, a, tf = f->fl & F_TF; u8 *p; int k, n, gross;
    if (!dm.cl) panik("Schutzmodus ohne Programm", f);
    if (v == 13) {
        if ((u16)f->cs == SELS && f->eip < 0x130) { stueck(f, f->eip); goto raus; }
        p = code(f, &k, &gross); a = p[k]; if ((f->err & 7) == 2) {
            if (a == 0xCD && p[k + 1] == f->err >> 3) { f->eip += k + 2; softint(f, p[k + 1]); goto raus; }
            if (a == 0xCC || a == 0xCE) { v = a == 0xCC ? 3 : 4; f->eip += k + 1; f->err = 0; if (!zustellen(f, v)) softint(f, (u8)v); goto raus; }
        }
        if (!f->err && a == 0xF4) { f->eip += k + 1; if (f->fl & F_IF) k_idle(); goto schritt; }
        if (!f->err && a == 0x0F && (n = v86_0f(f, p + k, gross)) != 0) { f->eip += k + n; goto schritt; }
    }
    if (zustellen(f, v)) goto raus;
    if (v == 7 && k_fpu && !(k_cr0() & 4)) { k_clts(); goto raus; }
    pmabbruch(f, v == 7 ? "kein Koprozessor" : "Ausnahme im Programm");
schritt:
    if (tf) { f->err = 0; zustellen(f, 1); }      /* Einzelschritt ueber einen nachgebildeten Befehl */
raus:
    ;
}
void dpmi_pruef(FRAME *f)                         /* vor jeder Rueckkehr in den Schutzmodus: tote Selektoren wuerden den Kern treffen */
{
    if (!dm.cl) panik("Schutzmodus ohne Programm", f);
    saeubern(f); if (!segok((u16)f->cs, 1) || !segok((u16)f->ss, 2) || f->eip > grenze((u16)f->cs)) pmabbruch(f, "falscher Selektor");
    f->cs |= 3; f->ss |= 3;
}
void dpmi_roh(FRAME *f) { roh(f); }
void dpmi_cb(FRAME *f, u32 i)                     /* V86-Modus ruft Rueckruf i: Register in die Struktur, Programm laeuft, Register zurueck */
{
    u8 *p; FRAME g;
    if (!dm.cl || i > 15 || !dm.cb[i].da || dm.cb[i].cl != dm.ncl) { p = LIN(f->ss, f->esp); f->eip = W(p); f->cs = W(p + 2); *(u16 *)&f->esp += 4; return; }   /* Programm zu Ende oder nicht an der Reihe: RETF */
    if (dm.tief >= 8) dos_sturz(f, "Behandler zu tief geschachtelt", dm.cl->psp);
    if (!(p = zeig2f(dm.cb[i].ssel, dm.cb[i].soff, 50)) || !segok(dm.cb[i].psel, 1) || dm.cb[i].poff > grenze(dm.cb[i].psel)) dos_sturz(f, "falscher Rueckruf", dm.cl->psp); f->eip = i; rmgeben(f, p); W(p + 42) = (u16)f->eip; W(p + 44) = (u16)f->cs; W(p + 46) = (u16)f->esp; W(p + 48) = (u16)f->ss;
    setbas(dm.cb[i].stk, (f->ss & 0xFFFF) << 4);
    g = *f; g.fl = (f->fl & ~(u32)(F_VM | F_IF | F_TF)) | 0x3002; g.kds = dm.cb[i].stk; g.esi = (u16)f->esp; g.kes = dm.cb[i].ssel; g.edi = dm.cb[i].soff; g.kfs = g.kgs = 0;
    g.cs = dm.cb[i].psel | 3; g.eip = dm.cb[i].poff; g.ss = dm.cl->stksel; g.esp = stapel(f);
    ppush(&g, g.fl); ppush(&g, SELS); ppush(&g, P_CBRET);
    dm.lauf_[dm.tief].f = &g; dm.lauf_[dm.tief].n = 0; dm.lauf_[dm.tief].alt = dm.cl->pmsp; dm.cl->pmsp = g.esp; dm.tief++; saeubern(&g); dpmi_em(&g); v86_go(&g); dm.tief--; dm.cl->pmsp = dm.lauf_[dm.tief].alt;
    { FRAME r; if (!(p = zeig2f((u16)g.kes, g.edi, 50))) dos_sturz(f, "falscher Rueckruf", dm.cl->psp); rmholen(&r, p); r.fl = (r.fl & 0xFD5) | F_VM | 0x3002; r.kds = r.kes = r.kfs = r.kgs = 0; r.vec = f->vec; *f = r; }
}
void dpmi_cbende(FRAME *h) { FRAME *g = dm.lauf_[dm.tief - 1].f; g->kes = h->kes; g->edi = dm.cl->b32 ? h->edi : DI(h); v86_exit(); }
void dpmi_vor(u32 stueck) { int i; nblk = (int)stueck; for (i = 0; i < NCL; i++) { dm.kl[i] = (CLIENT *)kalloc(sizeof(CLIENT)); dm.kl[i]->ldt = (u32 *)kalloc(NLDT * 8); } blk = (struct BLK *)kalloc((stueck + 1) * sizeof *blk); }
void dpmi_init(void)
{
    int i; u32 *t; kset((u8 *)PSTUBS, 0xF4, 0x130); kset((u8 *)CBSTUB, 0xF4, 16);
    { u8 *c = (u8 *)ENDCODE; c[0] = 0xCD; c[1] = 0x21; c[2] = 0xEB; c[3] = 0xFC; }
    for (i = 0; i < NCL; i++) { u32 k; dm.kl[i]->stk = 0xB0000000UL + i * 0x10000UL;
        for (k = 0; k < PMSTK / 4096; k++) { t = pte(dm.kl[i]->stk + (k << 12), 1); *t = pg_alloc() | 7; } }
    k_flush();
}
