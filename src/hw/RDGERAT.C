/* RDGERAT.C - Geraete finden und Treibern zuordnen (RDGERAT.MOD, verwerfbar; docs/HARDWARE.md, Treiberschnittstelle, 24.12.2026).
 * Zaehlt PCI-Geraete und eingerichtete ISA-PnP-Karten auf und sucht zu jedem den besten Treiber in TREIBER.LST (Anhang RDTX), ohne einen Treiber zu laden.
 * Prueft Treiberdateien gegen Laenge und Pruefsumme der Liste und schreibt den Geraetebericht. Ausfuhren in sdk/RD2DRV.H.
 * Liest nur: weder Geraete noch RD2.INI werden veraendert. Module laufen mit SS != DS: Zeiger nur auf static.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <i86.h>
#include <conio.h>
#pragma intrinsic(inp, outp)
#include "RD2.H"
#include "RD2DRV.H"
#include "PCI.H"

static SYSINFO si; static char pf[80]; static BYTE puf[1024];
static HMEM lm; static BYTE FAR *lz; static WORD ln;      /* TREIBER.LST im Speicher */
static LSTKOPF FAR *lk; static BYTE FAR *ld, FAR *li;     /* Anhang, Dateien, Kennungen; lk 0 = keiner */

static char *kopie(char *p, const char FAR *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static BYTE gleich(const char FAR *a, const char FAR *b) { while (*a && (*a | 32) == (*b | 32)) a++, b++; return (BYTE)(!*a && !*b); }
static char *imordner(LPCSTR q, const char FAR *datei)
{
    char *p = kopie(pf, q); if (p > pf && p[-1] != '\\') p = kopie(p, "\\"); kopie(p, datei); return pf;
}
static WORD crc(WORD c, const BYTE FAR *p, WORD n)        /* CRC-16/CCITT ohne Tabelle, byteweise */
{
    WORD x;
    while (n--) { x = ((c >> 8) ^ *p++) & 0xFF; x ^= x >> 4; c = (c << 8) ^ (x << 12) ^ (x << 5) ^ x; }
    return c;
}

/* ---- Liste ---------------------------------------------------------------------------------------------------- */
static void liste_zu(void) { if (lm) { MemUnlock(lm); MemFree(lm); } lm = 0; lk = 0; }
static WORD liste(LPCSTR q)                       /* 0 = mit Anhang geladen; Fehler wie GerSuche */
{
    short d; long n; WORD v, c, e = RD_ERR_FORMAT;
    lm = 0; lk = 0;
    if ((d = FileOpen(imordner(q, "TREIBER.LST"), FO_READ | FO_DENYNONE)) < 0) return RD_ERR_NOTFOUND;
    n = FileSeek(d, 0, 2);
    if (n >= 10 && n < 0xF000L && FileSeek(d, 0, 0) == 0) {
        ln = (WORD)n; lm = MemAlloc(n, MEM_MOVABLE); lz = lm ? (BYTE FAR *)MemLock(lm) : 0;
        if (!lz) { if (lm) MemFree(lm); lm = 0; e = RD_ERR_NOMEM; }
        else if (FileRead(d, lz, ln) == ln && lz[0] == 'R' && lz[1] == 'D' && lz[2] == 'T' && lz[3] == 'L') {
            DWORD a = 10 + (DWORD)*(WORD FAR *)(lz + 6) * *(WORD FAR *)(lz + 8);
            if (a == ln) e = RD_ERR_NOTSUP;       /* Liste von vor dem 24.12.2026 */
            else if (a + sizeof(LSTKOPF) <= ln) {
                v = (WORD)a; lk = (LSTKOPF FAR *)(lz + v);
                c = lk->crc; lk->crc = 0;
                if (lk->sig[0] == 'R' && lk->sig[1] == 'D' && lk->sig[2] == 'T' && lk->sig[3] == 'X' && crc(0xFFFF, lz, ln) == c) {
                    ld = lz + v + sizeof(LSTKOPF); li = ld + lk->ndat * lk->ldat;
                    if (lk->fassung >> 8 != 1) e = RD_ERR_NOTSUP;
                    else if (lk->ldat >= sizeof(LSTDAT) && lk->lid >= sizeof(LSTID)
                             && a + sizeof(LSTKOPF) + (DWORD)lk->ndat * lk->ldat + (DWORD)lk->nid * lk->lid <= ln) e = 0;
                }
                if (e) lk = 0;
            }
        }
    }
    FileClose(d);
    if (e) liste_zu();
    return e;
}
static LSTDAT FAR *datei_nr(WORD i) { return (LSTDAT FAR *)(ld + i * lk->ldat); }

/* ---- Zuordnung ------------------------------------------------------------------------------------------------ */
static BYTE stufe(const HWID FAR *k, const HWGERAET FAR *g)       /* 0 = passt nicht, sonst Rang des Treffers */
{
    if (k->bus != g->bus) return 0;
    if (k->bus == HK_PNP) return (BYTE)(k->hst == g->hst && k->ger == g->ger ? 4 : k->hst == g->subhst && k->ger == g->subger ? 3 : 0);
    if ((k->hst != HK_ALLE && k->hst != g->hst) || (k->ger != HK_ALLE && k->ger != g->ger)
        || (k->subhst != HK_ALLE && k->subhst != g->subhst) || (k->subger != HK_ALLE && k->subger != g->subger)
        || (k->klasse != HK_ALLE && k->klasse != g->klasse)) return 0;
    if (k->hst == HK_ALLE) return (BYTE)(k->klasse != HK_ALLE);   /* 1: nur die Klasse */
    if (k->ger == HK_ALLE) return (BYTE)(k->klasse != HK_ALLE ? 2 : 0);   /* 2: Hersteller und Klasse; 3: PnP, kompatible Kennung */
    return (BYTE)(k->subhst != HK_ALLE && k->subger != HK_ALLE ? 5 : 4);  /* 4: genauer Chip, 5: genaue Karte */
}
static BYTE ist3d(const char FAR *d) { while (*d && *d != '.') d++; return (BYTE)(*d && d[1] == '3'); }
static BYTE besser(BYTE s, const LSTID FAR *k, const LSTDAT FAR *t, const HWGERAET FAR *g)   /* schlaegt der Treiber den bisherigen? */
{
    BYTE a, b; short i;
    a = ist3d(t->datei); b = ist3d(g->treiber);
    if (a != b) return b;                         /* 2D-Treiber vor 3D-Treiber: der ViRGE hat beide */
    if (s != g->stufe) return (BYTE)(s > g->stufe);
    if (k->id.stand != g->stand) return (BYTE)(k->id.stand > g->stand);
    if (t->ver != g->ver) return (BYTE)(t->ver > g->ver);
    for (i = 0; i < 12 && t->datei[i] && t->datei[i] == g->treiber[i]; i++) ;
    return (BYTE)(t->datei[i] < g->treiber[i]);   /* eindeutig, egal in welcher Reihenfolge die Liste steht */
}
static BYTE ohne(const HWGERAET FAR *g)            /* Zustand ohne Treiber in der Liste */
{
    BYTE k = (BYTE)(g->klasse >> 8);
    if (k == 0x03 || g->klasse == 0x0001) return HG_GRUND;        /* 0001: VGA vor PCI 2.0 */
    if (k == 0x01 || k == 0x05 || k == 0x06 || k == 0x08 || k == 0x0B || g->klasse == 0x0C03 || g->klasse == 0x0C05) return HG_SYSTEM;
    if (g->bus == HK_PNP && (k == 0x07 || k == 0x09)) return HG_SYSTEM;   /* Anschluesse, Gameport */
    return HG_KEIN;                               /* 01 laeuft ueber das BIOS, 0C03 (USB) ueber RDUSB.SYS */
}
static void zuordnen(HWGERAET FAR *g)
{
    WORD i, j; BYTE s, neu; LSTID FAR *k; LSTDAT FAR *t;
    g->status = ohne(g);
    if (!lk) return;
    for (i = 0; i < lk->nid; i++) {
        k = (LSTID FAR *)(li + i * lk->lid);
        if (k->dat >= lk->ndat || !(s = stufe(&k->id, g))) continue;
        t = datei_nr(k->dat); neu = (BYTE)(t->api > si.api || (t->api && t->api >> 8 != si.api >> 8));
        if (g->status == HG_TREIBER && (neu || !besser(s, k, t, g))) continue;
        if (g->status == HG_ZUNEU && neu && !besser(s, k, t, g)) continue;
        g->status = neu ? HG_ZUNEU : HG_TREIBER; g->stufe = s; g->stand = k->id.stand; g->ver = t->ver; g->api = t->api;
        for (j = 0; j < 12; j++) g->treiber[j] = t->datei[j];
        g->treiber[12] = 0;
    }
}

/* ---- PCI ------------------------------------------------------------------------------------------------------- */
static HWGERAET g;
static BYTE FAR *ablegen(BYTE FAR *f, WORD satz)
{
    WORD i;
    for (i = 0; i < satz && i < sizeof g; i++) f[i] = ((BYTE *)&g)[i];
    return f + satz;
}
static WORD pci_alle(BYTE FAR *f, WORD max, WORD satz)
{
    WORD ort = 0xFFFF, n = 0, i, r;
    if (si.cpu < CPU_386 || !(pci_nb = pci_da())) return 0;
    while (n < max && (ort = pci_weiter(ort)) != 0xFFFF) {
        for (i = 0; i < sizeof g; i++) ((BYTE *)&g)[i] = 0;
        g.bus = HK_PCI; g.ort = ort; g.hst = pciw(ort, 0); g.ger = pciw(ort, 2); g.klasse = pciw(ort, 0x0A);
        if (!(pciw(ort, 0x0E) & 0x7F)) {
            g.subhst = pciw(ort, 0x2C); g.subger = pciw(ort, 0x2E);
            for (r = 0x10; r < 0x28 && !g.io; r += 4) if ((pciw(ort, r) & 1) && !pciw(ort, r + 2)) g.io = pciw(ort, r) & 0xFFFC;
            i = pciw(ort, 0x3C) & 0xFF; if (i && i < 16) g.irq = i;
        }
        f = ablegen(f, satz); n++;
    }
    return n;
}

/* ---- ISA Plug and Play -------------------------------------------------------------------------------------------
 * Nur Karten, denen das PnP-BIOS beim Start eine Nummer gegeben hat. Schluessel, Karte wecken, lesen, wieder schlafen legen: Nummern
 * und Belegung bleiben. Kein Ruecksetzen und keine eigene Suche: die muesste einen Leseport raten und kann alte Karten stoeren. */
static BYTE pnpst, pnpk;                          /* 0 kein PnP-BIOS, 1 gefragt, 2 V86-Monitor: nicht gefragt; Karten */
static struct { BYTE fassung, karten; WORD port, frei; } pk;
static WORD rp; static BYTE pe;                   /* Leseport; Karte antwortet nicht */
static void pschr(BYTE r, BYTE v) { outp(0x279, r); outp(0xA79, v); }
static BYTE plies(BYTE r) { outp(0x279, r); return (BYTE)inp(rp); }
static BYTE pbyte(void)                           /* naechstes Byte der Beschreibung */
{
    WORD k;
    for (k = 0; !pe && k < 2000; k++) if (plies(5) & 1) return plies(4);
    pe = 1; return 0;
}
static WORD pwort(void) { BYTE a = pbyte(); return (WORD)(a << 8 | pbyte()); }   /* Kennungen: hohes Byte zuerst */
WORD msw(void);
#pragma aux msw = ".286p" "smsw ax" value [ax]
WORD rd2kern(void);
#pragma aux rd2kern = "mov ax,0D700h" "int 2Fh" value [ax] modify [bx cx dx]
static BYTE pnpbios(void)                         /* Funktion 40h: Zahl der Karten und Leseport */
{
    static WORD ss_, sp_, ds_; static DWORD ein; BYTE FAR *p = 0; WORD s, i, r = 1; BYTE c;
    if (msw() & 1 && rd2kern() != 0x5244) return 2;   /* V86-Monitor; der eigene Kern (docs/KERN32.md) reicht Anschluesse und BIOS durch */
    for (s = 0xF000; s; s++) {
        p = (BYTE FAR *)MK_FP(s, 0);
        if (p[0] != '$' || p[1] != 'P' || p[2] != 'n' || p[3] != 'P' || p[5] < 0x21) continue;
        for (c = 0, i = 0; i < p[5]; i++) c += p[i];
        if (!c) break;
    }
    if (!s) return 0;
    ein = *(DWORD FAR *)(p + 0x0D); ds_ = *(WORD FAR *)(p + 0x1B); pk.karten = 0;
    _asm {                                        /* eigener Stapel (puf): das BIOS will 1 KB */
        pushf
        cli
        push si
        push di
        push bp
        mov  ss_, ss
        mov  sp_, sp
        mov  cx, ds
        mov  ax, offset puf
        add  ax, 1024
        mov  ss, cx
        mov  sp, ax
        push ds
        push word ptr ds_
        push ds
        mov  ax, offset pk
        push ax
        mov  ax, 40h
        push ax
        call dword ptr ein
        add  sp, 8
        pop  ds
        mov  ss, ss_
        mov  sp, sp_
        pop  bp
        pop  di
        pop  si
        popf
        mov  r, ax
    }
    return (BYTE)(r || (pk.karten && (pk.port < 0x203 || pk.port > 0x3FF)) || pk.karten > 16 ? 0 : 1);   /* ohne Karten kein Leseport */
}
static WORD pklasse(WORD nr)                      /* PNPxxxx -> Klasse wie bei PCI */
{
    BYTE a = (BYTE)(nr >> 8);
    if (nr == 0xB02F) return 0x0904;
    return a == 0x05 ? 0x0700 : a == 0x04 ? 0x0701 : a == 0x06 ? 0x0101 : a == 0x07 ? 0x0102 : a == 0x09 ? 0x0300 : a == 0xB0 ? 0x0401
         : a >= 0x80 && a <= 0x83 ? 0x0200 : a == 0xC0 || a == 0xC1 ? 0x0703 : 0xFFFF;
}
static WORD pnp_alle(BYTE FAR *f, WORD max, WORD satz)
{
    WORD n = 0, i, l, v; BYTE c, t, da, erst; HWGERAET FAR *z;
    pnpst = pnpk = 0; if (si.cpu < CPU_386) return 0;
    if ((pnpst = pnpbios()) != 1) return 0;
    rp = pk.port; pnpk = pk.karten;
    if (!pnpk) return 0;
    outp(0x279, 0); outp(0x279, 0);
    for (i = 0, t = 0x6A; i < 32; i++) { outp(0x279, t); t = (BYTE)(t >> 1 | ((t ^ t >> 1) & 1) << 7); }
    for (c = 1; c <= pnpk; c++) {
        pschr(3, c); pe = 0; erst = (BYTE)n; da = 0;
        for (i = 0; i < 9; i++) if ((t = pbyte()) == 0xFF && !i) pe = 1;   /* Kennung der Karte; die der Teilgeraete folgen */
        for (i = 0; !pe && i < 4096; i++) {
            t = pbyte(); if (pe || (t & 0xF8) == 0x78) break;             /* Ende */
            if (t & 0x80) { l = pbyte(); l |= pbyte() << 8; } else l = t & 7;
            if (l > 4096) break;
            if ((t & 0xF8) == 0x10 && l >= 4) {                           /* Teilgeraet */
                if (da && g.ger != 0xFFFF && n < max) { f = ablegen(f, satz); n++; }   /* PNPFFFF: unbenutztes Teilgeraet (SB16) */
                for (v = 0; v < sizeof g; v++) ((BYTE *)&g)[v] = 0;
                g.bus = HK_PNP; g.ort = (WORD)(c << 8 | da); da++;
                g.hst = pwort(); g.ger = pwort(); g.subhst = g.subger = HK_ALLE; l -= 4;
                g.klasse = g.hst == HK_EISA('P', 'N', 'P') ? pklasse(g.ger) : 0xFFFF;
            } else if ((t & 0xF8) == 0x18 && l >= 4 && da && g.subhst == HK_ALLE) {   /* kompatibel zu */
                g.subhst = pwort(); g.subger = pwort(); l -= 4;
                if (g.klasse == 0xFFFF && g.subhst == HK_EISA('P', 'N', 'P')) g.klasse = pklasse(g.subger);
            }
            i += l; while (l-- && !pe) pbyte();
        }
        if (da && g.ger != 0xFFFF && n < max) { f = ablegen(f, satz); n++; }
        for (i = erst, z = (HWGERAET FAR *)(f - (n - erst) * satz); i < n; i++, z = (HWGERAET FAR *)((BYTE FAR *)z + satz)) {
            pschr(7, (BYTE)z->ort);
            if (!(plies(0x30) & 1)) { z->aus = 1; continue; }
            l = plies(0x60) << 8; l |= plies(0x61); z->io = l; z->irq = plies(0x70) & 15;
        }
    }
    pschr(2, 2);                                  /* alle Karten warten wieder auf den Schluessel */
    return n;
}

/* ---- Ausfuhren ------------------------------------------------------------------------------------------------- */
static WORD npci;
static WORD RDEXPORT g_Suche(LPCSTR q, HWGERAET FAR *f, WORD max, WORD satz, WORD art)
{
    WORD n, i, e; (void)art;
    if (satz < sizeof(HWGERAET)) { SetLastError(RD_ERR_VERSION); return 0; }
    KernInfo(&si);
    n = pci_alle((BYTE FAR *)f, max, satz); npci = n; n += pnp_alle((BYTE FAR *)f + n * satz, max - n, satz);
    e = liste(q);
    for (i = 0; i < n; i++) zuordnen((HWGERAET FAR *)((BYTE FAR *)f + i * satz));
    liste_zu(); SetLastError(e);
    return n;
}
static WORD RDEXPORT g_Pruefen(LPCSTR q, LPCSTR datei, LPCSTR kop)
{
    WORD i, e, n, c = 0xFFFF; DWORD l = 0, soll; WORD sc; short d;
    if ((e = liste(q)) != 0) { liste_zu(); return e == RD_ERR_NOTFOUND ? RD_ERR_NOTSUP : e; }
    for (i = 0; i < lk->ndat && !gleich(datei_nr(i)->datei, datei); i++) ;
    if (i == lk->ndat) { liste_zu(); return RD_ERR_NOTSUP; }
    soll = datei_nr(i)->laenge; sc = datei_nr(i)->crc; liste_zu();
    if (kop && *kop) kopie(pf, kop); else imordner(q, datei);
    if ((d = FileOpen(pf, FO_READ | FO_DENYNONE)) < 0) return RD_ERR_NOTFOUND;
    do { SetLastError(0); n = FileRead(d, puf, sizeof puf); e = LastError(); if (n > sizeof puf) break; c = crc(c, puf, n); l += n; } while (n && !e);
    FileClose(d);
    return e ? e : l == soll && c == sc ? 0 : RD_ERR_FORMAT;
}

/* ---- Bericht ---------------------------------------------------------------------------------------------------- */
static char zl[128], *zp; static short bd; static WORD be;
static void t_(const char *s) { zp = kopie(zp, s); }
static void hex(WORD v, BYTE n) { while (n--) *zp++ = "0123456789ABCDEF"[(v >> (n * 4)) & 15]; *zp = 0; }
static void dez(WORD v) { static char t[6]; short i = 0; do t[i++] = (char)('0' + v % 10); while (v /= 10); while (i) *zp++ = t[--i]; *zp = 0; }
static void fas(WORD v) { dez(v >> 8); t_("."); dez(v & 0xFF); }
static void eisa(WORD h, WORD g) { *zp++ = (char)(64 + (h >> 10 & 31)); *zp++ = (char)(64 + (h >> 5 & 31)); *zp++ = (char)(64 + (h & 31)); hex(g, 4); }
static void ende_z(void) { WORD n; t_("\r\n"); n = zp - zl; if (!be && FileWrite(bd, zl, n) != n) be = RD_ERR_FULL; zp = zl; }
static const char *klname(WORD k)
{
    static const char *const n[] = { "Alt", "Laufwerke", "Netz", "Grafik", "Klang und Video", "Speicher", "Bruecke", "Anschluesse", "System", "Eingabe", "Dock", "Prozessor", "Serieller Bus", "Funk" };
    if (k == 0x0C03) return "USB";
    return (k >> 8) < sizeof n / sizeof n[0] ? n[k >> 8] : "unbekannt";
}
static WORD RDEXPORT g_Bericht(LPCSTR datei, LPCSTR q, WORD art)
{
    static const char *const st[] = { "KEINER", "", "KEINER (laeuft mit VGA oder VESA)", "nicht noetig", "" };
    static const char *const cp[] = { "8088", "8086", "V20", "186", "286", "386", "486", "586" };
    static const char *const sd[] = { "unbekannt", "ungeprueft", "Emulator", "Hardware" };
    HMEM m; HWGERAET FAR *g; WORD n, i, e;
    if (!(m = MemAlloc(64L * sizeof *g, MEM_MOVABLE))) return RD_ERR_NOMEM;
    if (!(g = (HWGERAET FAR *)MemLock(m))) { MemFree(m); return RD_ERR_NOMEM; }
    n = g_Suche(q, g, 64, sizeof *g, art); e = LastError();
    kopie(pf, datei); be = 0; zp = zl;
    if ((bd = FileCreate(pf, 0)) < 0) be = LastError() ? LastError() : RD_ERR_DISK;
    else {
        t_("RetroDesk 2 Geraetebericht 1"); ende_z();
        t_("RD2="); fas(si.api); t_(" CPU="); t_(si.cpu < 8 ? cp[si.cpu] : "?"); t_(" DOS="); fas(si.dos);
        t_(" PCI="); t_(npci ? "ja" : "nein"); t_(" PNP="); if (pnpst == 1) dez(pnpk); else t_(pnpst ? "V86" : "nein"); t_(" Liste="); t_(!e ? "ok" : e == RD_ERR_NOTFOUND ? "fehlt" : e == RD_ERR_NOTSUP ? "alt" : "beschaedigt"); ende_z();
        for (i = 0; i < n; i++, g++) {
            t_("["); dez(i + 1); t_("]"); ende_z();
            if (g->bus == HK_PNP) {
                t_("Bus=PNP Ort="); dez(g->ort >> 8); t_("."); dez(g->ort & 0xFF); t_(" Kennung="); eisa(g->hst, g->ger);
                if (g->subhst != HK_ALLE) { t_(" Wie="); eisa(g->subhst, g->subger); }
            } else {
                t_("Bus=PCI Ort="); hex(g->ort >> 8, 2); t_(":"); hex((g->ort >> 3) & 31, 2); t_("."); hex(g->ort & 7, 1);
                t_(" Kennung="); hex(g->hst, 4); t_(":"); hex(g->ger, 4); t_(" Unter="); hex(g->subhst, 4); t_(":"); hex(g->subger, 4);
            }
            t_(" Klasse="); hex(g->klasse, 4); t_(" ("); t_(klname(g->klasse)); t_(")"); ende_z();
            if (g->io || g->irq) { if (g->io) { t_("EA="); hex(g->io, 4); } if (g->irq) { if (g->io) t_(" "); t_("IRQ="); dez(g->irq); } ende_z(); }
            if (g->aus) { t_("nicht eingeschaltet"); ende_z(); }
            t_("Treiber=");
            if (g->status == HG_TREIBER || g->status == HG_ZUNEU) {
                zp = kopie(zp, g->treiber); t_(" Stufe="); dez(g->stufe); t_(" Version="); fas(g->ver); t_(" Stand="); t_(sd[g->stand & 3]);
                if (g->status == HG_ZUNEU) { t_(" BRAUCHT_RD2="); fas(g->api); }
            } else t_(st[g->status]);
            ende_z();
        }
        t_("[Hinweise]"); ende_z(); t_("Alte ISA-Karten stehen hier nicht: sie haben keine Kennung, die sich gefahrlos lesen laesst."); if (pnpst != 1) { ende_z(); t_("ISA-Plug-and-Play-Karten: nicht abgefragt, weil "); t_(pnpst ? "ein V86-Monitor (EMM386) laeuft." : "der Rechner kein PnP-BIOS hat."); } ende_z();
        FileClose(bd);
        if (be) FileDelete(pf);
    }
    MemUnlock(m); MemFree(m);
    return be;
}
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)g_Suche, (FARPROC)g_Bericht, (FARPROC)g_Pruefen } };
void FAR * RDAPI RdModInit(void) { return &ext; }
