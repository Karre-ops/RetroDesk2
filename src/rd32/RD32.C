/* RD32.MOD - RD2/32-Programme (PLAN_32BIT Schritt 4a, ab 386): DPMI-Anmeldung, 32-Bit-Bild laden, starten.
 * Der 16-Bit-Vorspann eines RD2/32-Programms (sdk/RD32STUB.C) ruft Run32 (Export 2). RD2 bleibt im Realmodus;
 * der 32-Bit-Code laeuft im geschuetzten Modus mit eigenem Code-/Datenselektor (Basis = Bild, Grenze 4 GB)
 * und ruft die RD2-API ueber die Bruecke in RD32A.ASM. Speicher fuer das Bild kommt vom DPMI-Host (XMS),
 * die 640 KB bleiben frei bis auf den Taskblock (3,4 KB je Programm). */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include <i86.h>

#define RT_CODE32 11
#define TB_P2R 20
#define TB_R2P 28
#define TB_API 16
#define TB_PMESP 4
#define TB_CS32 32
#define TB_DS32 34
#define TB_RMCS 36
#define TB_RMDS 38
#define TB_RMAPI 40
#define TB_RMCB 42
#define TB_PMCB 44
#define TB_CBRES 52
#define TB_BASE 68
#define TB_LIN 72
#define TB_PMSTART 76
#define TB_THUNK 80
#define TB_THUNK2 104
#define TB_INST 96
#define TB_SHOW 98
#define TB_HTASK 100
#define TB_CMD 192
#define TB_XBUF 320
#define XBUF 3072
#define TB_RUECK (TB_XBUF + XBUF)               /* wie RD32INT.H */
#define TB_BLK (TB_RUECK + 44)                  /* wie RD32INT.H: Speicherliste des Programms */
#define NBLK 32
#define TB_BSTAPEL 102                          /* SP (SS = Taskblock) fuer BIOS-Aufrufe ueber DPMI 0300h: der Host gibt sonst nur 256 Bytes */
#define TBSIZE (TB_RUECK + 48 + 1024)

typedef struct { DWORD entry, r2p, p2r; WORD p2rsel, pcs, pds, flat, rmss, rmsp, rmds, rmcs, svcnr, err, stsize, svcsp;
                 DWORD a, b, c, d, api; WORD tab[16]; } GLOB;
extern GLOB g; extern BYTE g_stktop;
extern DWORD _rd2api;
extern void __far dpmi_enter(WORD seg);
extern void __far dpmi_leave(void);
extern WORD g_low; extern DWORD g_lim;
#pragma aux g_low "_*";
#pragma aux g_lim "_*";
extern WORD g_preon, g_cs32[8], g_extb, g_exnr; extern DWORD g_tblin[8], g_pmin[8], g_pstub[8], g_exeip;
#pragma aux g_preon "_*"; 
#pragma aux g_cs32 "_*"; 
#pragma aux g_extb "_*"; 
#pragma aux g_exnr "_*"; 
#pragma aux g_tblin "_*"; 
#pragma aux g_pmin "_*"; 
#pragma aux g_pstub "_*"; 
#pragma aux g_exeip "_*";
static struct { DWORD hdl, sels; HMEM htb; DWORD lin, len; } tk[8];
extern void __far svc_call(WORD nr);
extern void __far rm_start(WORD tb);
extern void __far rm_api(void); extern void __far rm_cbret(void);
extern void __far wp0(void); extern void __far wp1(void); extern void __far wp2(void); extern void __far wp3(void);
extern void __far wp4(void); extern void __far wp5(void); extern void __far wp6(void); extern void __far wp7(void);
#pragma aux dpmi_enter "*_" parm [ax];
#pragma aux svc_call "*_" parm [ax];
#pragma aux rm_start "*_" parm [ax];

typedef struct { WORD typ, nr, lang, flags; DWORD off, len; } RESDIR;
static BYTE bereit;                               /* 0 = noch nicht versucht, 1 = angemeldet, 2 = kein Host */

/* Der Host legt beim ersten Client Seitentabellen im DOS-Speicher an. DOS ordnet sie dem laufenden Programm (RD2) zu und
 * gaebe sie beim Ende von RD2 frei, obwohl der Host (CWSDPMI -p) sie noch benutzt: neue Bloecke gehoeren deshalb dem System.
 * Nach dem Abmelden vergisst der Host sie (valloc_uninit in CWSDPMI: "DOS does this"), RD2 gibt sie dann frei. Sonst blieb je Start
 * ein Block liegen, und der sechste RD2-Start hintereinander fand keinen Platz mehr fuer Seitentabellen (23.12.2026). */
static WORD alt[24], nalt, host[4], nhost;
static void mcbs(WORD nachher)
{
    WORD m = 0, psp = 0, i, n = 0;
    _asm {
        push es
        mov  ah, 52h
        int  21h
        mov  ax, es:[bx-2]
        mov  m, ax
        mov  ah, 62h
        int  21h
        mov  psp, bx
        pop  es
    }
    for (; n < 400; n++) {
        BYTE FAR *k = (BYTE FAR *)MK_FP(m, 0); WORD own = *(WORD FAR *)(k + 1);
        if (k[0] != 'M' && k[0] != 'Z') break;
        if (own == psp) {
            if (!nachher) { if (nalt < 24) alt[nalt++] = m; }
            else { for (i = 0; i < nalt && alt[i] != m; i++) ;
                   if (i == nalt) { *(WORD FAR *)(k + 1) = 8; if (nhost < 4) host[nhost++] = m + 1; DbgHex("RD32: DOS-Block des Hosts", m); } }
        }
        if (k[0] == 'Z') break;
        m += *(WORD FAR *)(k + 3) + 1;
    }
}
static void __far __pascal __loadds taskende(WORD t);
/* Joystick: JoyRead/JoyCalibrate/JoyReadEx stehen in RD2.LIB (sdk/JOY.C), nicht im Kern. Hier eingebunden und in die
 * API-Tabelle eingetragen, damit 32-Bit-Programme sie ueber die Bruecke erreichen (16.12.2026). */
static WORD RDEXPORT j_read(WORD nr, JOYSTATE FAR *js) { return JoyRead(nr, js); }
static WORD RDEXPORT j_kal(WORD nr) { return JoyCalibrate(nr); }
static WORD RDEXPORT j_ex(WORD nr, JOYEX FAR *je) { return JoyReadEx(nr, je); }
/* CD-Musik (sdk/CD.C) genauso, 22.12.2026 */
static WORD RDEXPORT c_dr(WORD FAR *e) { return CdDrives(e); }
static WORD RDEXPORT c_st(WORD lw, CDSTAND FAR *s) { return CdState(lw, s); }
static WORD RDEXPORT c_ti(WORD lw, WORD nr, DWORD FAR *a) { return CdTrack(lw, nr, a); }
static WORD RDEXPORT c_sp(WORD lw, DWORD a, DWORD b) { return CdPlay(lw, a, b); }
static WORD RDEXPORT c_pa(WORD lw, BOOL an) { return CdPause(lw, an); }
static WORD RDEXPORT c_so(WORD lw) { return CdStop(lw); }
static WORD RDEXPORT c_au(WORD lw, BOOL auf) { return CdEject(lw, auf); }
static WORD dpmi(void)
{
    WORD paras = 0, eo = 0, es_ = 0, ok = 0, seg; BYTE fl = 0; HMEM h; BYTE FAR *p;
    if (bereit) return bereit == 1;
    bereit = 2;
    _asm {
        push es
        mov  ax, 1687h
        int  2Fh
        or   ax, ax
        jnz  kein
        mov  fl, bl
        mov  paras, si
        mov  eo, di
        mov  es_, es
        mov  ok, 1
    kein:
        pop  es
    }
    if (!ok) { DbgPrint("RD32: kein DPMI-Host"); return 0; }
    if (!(fl & 1)) { DbgPrint("RD32: DPMI-Host ohne 32 Bit"); return 0; }
    g.entry = ((DWORD)es_ << 16) | eo;
    seg = 0;
    if (paras) {                                  /* Host-Daten: bleibt fest, solange RD2 laeuft */
        if (!(h = MemAlloc((DWORD)paras * 16 + 16, MEM_FIXED)) || !(p = (BYTE FAR *)MemLock(h))) return 0;
        seg = FP_SEG(p) + ((FP_OFF(p) + 15) >> 4);
    }
    *(void (__far __pascal * __far *)(WORD))(void __far *)((FARPROC __far *)_rd2api)[0x036] = taskende;   /* RDO_TASKENDE: Kern meldet jedes Taskende */
    { FARPROC __far *t = (FARPROC __far *)_rd2api; t[0x12F] = (FARPROC)j_read; t[0x130] = (FARPROC)j_kal; t[0x131] = (FARPROC)j_ex;
      t[0x132] = (FARPROC)c_dr; t[0x133] = (FARPROC)c_st; t[0x134] = (FARPROC)c_ti; t[0x135] = (FARPROC)c_sp; t[0x136] = (FARPROC)c_pa; t[0x137] = (FARPROC)c_so; t[0x138] = (FARPROC)c_au; }
    g.api = _rd2api; g.svcsp = (WORD)&g_stktop;
    mcbs(0);
    dpmi_enter(seg);
    mcbs(1);
    if (g.err) { DbgHex("RD32: DPMI-Anmeldung Fehler", g.err); return 0; }
    DbgHex("RD32: DPMI angemeldet, Zustand", g.stsize);
    bereit = 1;
    { SYSINFO si; KernInfo(&si); g_preon = (si.modus & RD_MODE_KOOP) ? 0 : 1; }   /* RD2 /KOOP: auch 32 Bit kooperativ */
    ModLoad("RD32.MOD");                          /* bleibt geladen, bis RD2 endet (dann Export 1: abmelden) */
    return 1;
}
#define W(o) (*(WORD FAR *)(tb + (o)))
#define D(o) (*(DWORD FAR *)(tb + (o)))
static DWORD fp(void (__far *f)(void)) { return ((DWORD)FP_SEG(f) << 16) | FP_OFF(f); }

static char pfad[80];                             /* laufendes 32-Bit-Programm (auch fuer RD2FEHL.LOG) */
static short RDEXPORT run32(HINST inst, LPCSTR cmd, WORD show)
{
    static struct { char sig[4]; WORD api, flags, stack, kb; char name[16]; WORD ver, nexp, nres, oexp, ores; } rb;
    static struct { char sig[4]; DWORD start, cb, isize, msize, ssize, tlin, base, pre, brende; } h;
    static RESDIR d;
    DWORD blk, off = 0, len = 0, gesamt, lin, hdl, sels, pos; WORD k, n, tseg; short f, r = -1; HMEM htb; BYTE FAR *tb;
    if (!dpmi()) { MsgBox(0, "Kein DPMI-Host (32 Bit) gefunden.\nCWSDPMI -p vor RD2 laden.", "RD2/32", MB_OK | MB_ERROR); return -1; }
    if (!(blk = InstRes(inst, pfad, sizeof pfad))) return -1;
    if ((f = FileOpen(pfad, FO_READ | FO_DENYNONE)) < 0) return -1;
    if (FileSeek(f, (long)blk, 0) >= 0 && FileRead(f, &rb, sizeof rb) == sizeof rb && FileSeek(f, (long)(blk + rb.ores), 0) >= 0)
        for (k = 0; k < rb.nres && FileRead(f, &d, sizeof d) == sizeof d; k++)
            if (d.typ == RT_CODE32 && d.nr == 1) { off = blk + d.off; len = d.len; break; }
    if (!len || FileSeek(f, (long)off, 0) < 0 || FileRead(f, &h, sizeof h) != sizeof h || h.sig[0] != 'R' || h.sig[3] != '!') {
        DbgPrint("RD32: kein 32-Bit-Bild"); FileClose(f); return -1;
    }
    if (h.msize < len) h.msize = len;
    if (h.ssize < 1024) h.ssize = 16384;          /* Kopf ohne Stapel: nicht ins BSS legen */
    gesamt = (h.msize + h.ssize + 4095) & ~4095UL;
    if (h.msize > (64UL << 20) || h.ssize > (16UL << 20) || h.start >= h.msize || h.cb >= h.msize || h.brende > h.msize || h.pre >= h.msize) {
        DbgPrint("RD32: Bildkopf ungueltig"); FileClose(f); return -1;   /* Audit 24.11.: Groessen/Adressen aus der Datei pruefen */
    }
    if (!(htb = MemAlloc(TBSIZE + 16, MEM_FIXED | MEM_ZEROINIT)) || !(tb = (BYTE FAR *)MemLock(htb))) { FileClose(f); return -1; }
    tseg = FP_SEG(tb) + ((FP_OFF(tb) + 15) >> 4); tb = (BYTE FAR *)MK_FP(tseg, 0);
    for (n = 0; n < TBSIZE; n++) tb[n] = 0;
    g_lim = (h.isize & 3) == 1 ? gesamt - 1 : 0xFFFFFFFFUL;   /* Speicherschutz (PLAN_API 3b): Kopf +12 = 1, Datengrenze = Bildende */
    g.a = gesamt; svc_call(1); g_lim = 0xFFFFFFFFUL;
    if (g.err) { DbgHex("RD32: kein Speicher (DPMI)", g.err); FileClose(f); MemFree(htb);
        MsgBox(0, "Zu wenig Speicher f\x81r dieses 32-Bit-Programm.", "RD2/32", MB_OK | MB_ERROR); return -1; }
    lin = g.b; hdl = g.c; sels = g.d;
    DbgHex("RD32: Bild bei", lin); DbgHex("RD32: Bytes", gesamt);
    for (pos = 0; pos < len; pos += n) {          /* Bild in Stuecken ueber den Taskblock nach oben kopieren */
        n = (WORD)(len - pos > XBUF ? XBUF : len - pos);
        FileSeek(f, (long)(off + pos), 0);
        if (FileRead(f, tb + TB_XBUF, n) != n) break;
        g.a = ((DWORD)tseg << 4) + TB_XBUF; g.b = lin + pos; g.c = n; svc_call(2);
    }
    FileClose(f);
    if (pos < len) { DbgPrint("RD32: Lesefehler"); goto weg; }
    if (h.msize > len) { g.b = lin + len; g.c = h.msize - len; svc_call(4); }   /* BSS loeschen */
    D(TB_XBUF) = ((DWORD)tseg << 4); D(TB_XBUF + 4) = lin;   /* Kopf +24: Taskblock linear, Bildbasis */
    g.a = ((DWORD)tseg << 4) + TB_XBUF; g.b = lin + 24; g.c = 8; svc_call(2);
    if (h.isize & 1) { W(TB_XBUF) = g_low; g.a = ((DWORD)tseg << 4) + TB_XBUF; g.b = lin + 14; g.c = 2; svc_call(2); }   /* Kopf +14: LOW */
    W(TB_RMDS) = tseg; W(TB_RMCS) = FP_SEG(rm_api); W(TB_RMAPI) = FP_OFF(rm_api); W(TB_RMCB) = FP_OFF(rm_cbret);
    D(TB_API) = g.api; D(TB_P2R) = g.p2r; W(TB_P2R + 4) = g.p2rsel; D(TB_R2P) = g.r2p;
    W(TB_CS32) = (WORD)sels; W(TB_DS32) = (WORD)(sels >> 16);
    D(TB_PMCB) = h.cb; D(TB_PMSTART) = h.start; D(TB_PMESP) = gesamt - 16; D(TB_BASE) = lin; D(TB_LIN) = (DWORD)tseg << 4;
    D(TB_THUNK) = fp(wp0); D(TB_THUNK + 4) = fp(wp1); D(TB_THUNK + 8) = fp(wp2); D(TB_THUNK + 12) = fp(wp3);
    D(TB_THUNK2) = fp(wp4); D(TB_THUNK2 + 4) = fp(wp5); D(TB_THUNK2 + 8) = fp(wp6); D(TB_THUNK2 + 12) = fp(wp7);
    W(TB_INST) = inst; W(TB_SHOW) = show; W(TB_HTASK) = TaskSelf(); W(TB_BSTAPEL) = TBSIZE;
    { SYSINFO si; KernInfo(&si); tb[124] = (BYTE)(si.fpu != 0); }   /* TB_FPU: Laufzeit rechnet Gleitkomma in Hardware (ab 386 ist jede FPU ein 387) */
    for (n = 0; cmd && cmd[n] && n < 127; n++) tb[TB_CMD + n] = cmd[n];
    for (k = 0; k < 8 && g.tab[2 * k]; k++) ;
    if (k == 8) goto weg;
    g.tab[2 * k] = W(TB_HTASK); g.tab[2 * k + 1] = tseg;
    tk[k].hdl = hdl; tk[k].sels = sels; tk[k].htb = htb; tk[k].lin = lin; tk[k].len = gesamt;
    *(DWORD __far *)MK_FP(tseg, 68) = 0; *(DWORD __far *)MK_FP(tseg, 72) = 0;          /* Systemtakt: kein Rueckruf, bevor das Programm TaktSet ruft (TB+68) */
    g_tblin[k] = (DWORD)tseg << 4; g_pmin[k] = h.brende; g_pstub[k] = h.pre; g_cs32[k] = (WORD)sels;
    DbgPrint("RD32: Start");
    rm_start(tseg);
    r = (short)D(TB_CBRES);
    DbgHex("RD32: Ende", (WORD)r);
    frei(k);
    return r;
weg:
    g.c = hdl; g.d = sels; svc_call(3);
    MemFree(htb);
    return r;
}
static void pciw(WORD geraet, WORD reg, WORD lo, WORD hi);   /* PCI-BIOS B10Dh: Doppelwort in den Konfigurationsraum */
#pragma aux pciw = "push ax" "db 66h" "shl cx,16" "pop cx" "mov ax,0B10Dh" "int 1Ah" parm [bx] [di] [ax] [cx] modify [ax bx cx dx si di];
static void rueck(WORD tseg)                      /* Liste TB_RUECK: ein 3D-Treiber hat eine Karte verstellt und kam nicht mehr zum Aufraeumen */
{
    WORD FAR *p = (WORD FAR *)MK_FP(tseg, TB_RUECK); WORD n = *p; if (!n || n > 4) return; *p = 0; p += 2;
    for (; n; n--, p += 5) if (p[0] == 1) pciw(p[2], p[1], p[3], p[4]); else if (p[0] == 2) { g.b = *(DWORD FAR *)(p + 1); g.c = *(DWORD FAR *)(p + 3); svc_call(5); }
    DbgPrint("RD32: Karte zurueckgeschaltet");
}
static void bloecke(WORD k)                       /* Speicher, den ein abgebrochenes Programm mit rd32_alloc geholt hat (nach normalem Ende ist die Liste leer) */
{
    WORD tseg = g.tab[2 * k + 1], i, n = 0; DWORD FAR *p = (DWORD FAR *)MK_FP(tseg, TB_XBUF); DWORD a = *(DWORD FAR *)MK_FP(tseg, TB_BLK);
    if (a < tk[k].lin || a - tk[k].lin > tk[k].len - NBLK * 8) return;   /* 0 = aelteres Programm; sonst nur im eigenen Bild lesen */
    g.a = a; g.b = ((DWORD)tseg << 4) + TB_XBUF; g.c = NBLK * 8; svc_call(2);
    for (i = 0; i < NBLK; i++, p += 2) if (p[0] && p[1] && p[1] != tk[k].hdl) { g.c = p[1]; svc_call(7); n++; }
    if (n) DbgHex("RD32: Speicher des abgebrochenen Programms frei, Bloecke", n);
}
static void frei(WORD k)                          /* Platz k aufgeben: kein Takt, Taskblock und DPMI-Speicher frei */
{
    rueck(g.tab[2 * k + 1]); bloecke(k);
    g_cs32[k] = 0; *(DWORD __far *)MK_FP(g.tab[2 * k + 1], 68) = 0;
    g.tab[2 * k] = 0; g.c = tk[k].hdl; g.d = tk[k].sels; svc_call(3); MemFree(tk[k].htb);
}
static void __far __pascal __loadds taskende(WORD t)   /* Kern (reap): Task ist weg, auch per TaskKill (Audit 24.11.) */
{
    WORD k;
    for (k = 0; k < 8; k++) if (g.tab[2 * k] == t) frei(k);
}
/* Ausnahme im 32-Bit-Code (RD32A ex_kill/rm_kill): Realmodus auf dem Stapel des Tasks. Speicher frei, Meldung, Task beenden. */
static char *hx(char *d, DWORD v, WORD n) { while (n--) *d++ = "0123456789ABCDEF"[(WORD)(v >> (n * 4)) & 15]; return d; }
static char *dz(char *d, WORD v) { *d++ = (char)('0' + v / 10 % 10); *d++ = (char)('0' + v % 10); return d; }
static void fehllog(WORD nr)                      /* Absturz in RD2FEHL.LOG im RD2-Ordner anhaengen (Karsten, 30.11.2026) */
{
    static char z[200], n[80]; static const char *art[5] = { "Division durch 0", "Ungueltiger Befehl", "Stapelfehler", "Schutzverletzung", "Seitenfehler" };
    SYSINFO si; char *d = z; const char FAR *q; WORD jj = 0, mm = 0, tt = 0, hh = 0, mi = 0, sk = 0, len; short f;
    _asm {
        mov  ah, 2Ah
        int  21h
        mov  jj, cx
        mov  mm, dx
        mov  ah, 2Ch
        int  21h
        mov  hh, cx
        mov  sk, dx
    }
    tt = mm & 0xFF; mm >>= 8; mi = hh & 0xFF; hh >>= 8; sk >>= 8;
    d = dz(d, tt); *d++ = '.'; d = dz(d, mm); *d++ = '.'; d = dz(d, jj / 100); d = dz(d, jj); *d++ = ' ';
    d = dz(d, hh); *d++ = ':'; d = dz(d, mi); *d++ = ':'; d = dz(d, sk); *d++ = ' ';
    for (q = pfad; *q && d < z + 110; ) *d++ = *q++;
    for (q = ": Ausnahme "; *q; ) *d++ = *q++;
    d = hx(d, nr, 2); *d++ = ' '; *d++ = '(';
    for (q = art[g_exnr < 5 ? g_exnr : 0]; *q; ) *d++ = *q++;
    for (q = ") bei EIP "; *q; ) *d++ = *q++;
    d = hx(d, g_exeip, 8); *d++ = '\r'; *d++ = '\n'; len = (WORD)(d - z);
    KernInfo(&si);
    for (d = n, q = si.home; *q && d < n + 64; ) *d++ = *q++;
    if (d > n && d[-1] != '\\') *d++ = '\\';
    for (q = "RD2FEHL.LOG"; (*d++ = *q++) != 0; ) ;
    if ((f = FileOpen(n, FO_WRITE | FO_DENYNONE)) < 0) f = FileCreate(n, 0);
    if (f < 0) return;
    FileSeek(f, 0L, 2);
    FileWrite(f, z, len);
    FileClose(f);
}
void __far rd32_ausnahme(void)
{
    static const BYTE nr[5] = { 0, 6, 12, 13, 14 }; WORD k;
    DbgHex("RD32: Ausnahme", nr[g_exnr < 5 ? g_exnr : 0]); DbgHex("RD32: bei", g_exeip);
    fehllog(nr[g_exnr < 5 ? g_exnr : 0]);
    for (k = 0; k < 8 && !(g.tab[2 * k] && g.tab[2 * k + 1] == g_extb); k++) ;
    if (k < 8) frei(k);
    ScreenRelease(0);                             /* Vollbild: sonst sieht niemand die Meldung */
    MsgBox(0, "Das 32-Bit-Programm hat einen Fehler verursacht\nund wurde beendet.", "RD2/32", MB_OK | MB_ERROR);
    DbgPrint("RD32: Programm nach Ausnahme beendet");
    TaskKill(TaskSelf(), 0xDEAD);
}
static void dosfrei(WORD seg);
#pragma aux dosfrei = "push es" "mov es,ax" "mov ah,49h" "int 21h" "pop es" parm [ax] modify [ax]
static void RDEXPORT ende(void)                   /* Ende von RD2 (k_modrest): beim DPMI-Host abmelden */
{
    if (bereit == 1) { dpmi_leave(); bereit = 0; while (nhost) dosfrei(host[--nhost]); DbgPrint("RD32: beim DPMI-Host abgemeldet"); }
}
static WORD RDEXPORT frei32(void)                 /* Export 3 fuer BedarfCheck: KB frei beim DPMI-Host, 0 = keiner (28.12.2026) */
{
    if (!dpmi()) return 0;
    svc_call(6);
    return g.err ? 0 : g.b > 0xFFFF ? 0xFFFF : (WORD)g.b;
}
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)ende, (FARPROC)run32, (FARPROC)frei32 } };
void FAR * RDAPI RdModInit(void) { return &ext; }
