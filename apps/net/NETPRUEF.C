/* NETPRUEF.EXE - Netzkarte pruefen, 28.12.2026 (docs/HARDWARE.md, Netztreiber). Spricht ohne RDTCP unmittelbar mit dem Netztreiber ([Netz] Adapter) und
 * zeigt, wie weit es kommt: Karte, Adresse, Verbindung, eigene IP, ARP und Ping zur Gegenstelle, Zaehler, Fehlerregister. So laesst sich eine neue
 * Karte am echten Rechner vom Bildschirm ablesen. Laeuft das Netz schon, haelt es RDTCP wie bei einem DOS-Programm an und danach wieder weiter.
 * Eigene IP: vom laufenden Netz, sonst [Netz] IP bzw. Lease, sonst fragt es per DHCP nach einem Angebot (nimmt es nur fuer die Pruefung).
 * Treiber ohne Auskunft (NETDRVS in RD2DRV.H) zeigen nur den allgemeinen Teil. Fuer Tests: NETPRUEF T [Treiber [Ziel]] (TN: erst das Netz starten), Zeilen auch ueber DbgPrint.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include <string.h>
#include <stdlib.h>
#include "RD2.H"
#include "RD2ORD.H"
#include "RD2DRV.H"
extern FARPROC FAR *_rd2api;
#define ID_LISTE 40
#define ID_DRV   41
#define ID_ZIEL  42

static HWND dlg; static HINST hi; static BYTE test, laeuft, stop, treu; static char zl[100], adapter[13], zieltxt[20], sb[80], ini[80];
static BYTE tx[1514], rx[1518], mac[6], ip[4], gw[4], ziel[4], zmac[6], srv[4], bekannt, angebot; static WORD pingid, pingnr, pingda, nrx, nrund;
static NETDRV FAR *nd; static NETSTAND ns; static const BYTE rund[6] = { 255, 255, 255, 255, 255, 255 }, null[6];

static void an(LPCSTR s) { WORD n = strlen(zl); while (*s && n < sizeof zl - 1) zl[n++] = *s++; zl[n] = 0; }
static void zahl(DWORD v) { char t[12], *p = t + 11; *p = 0; do *--p = (char)('0' + v % 10); while (v /= 10); an(p); }
static void hex(WORD v, WORD st) { char t[5]; t[st] = 0; while (st) { t[--st] = "0123456789ABCDEF"[v & 15]; v >>= 4; } an(t); }
static void ips(const BYTE *p) { WORD k; for (k = 0; k < 4; k++) { if (k) an("."); zahl(p[k]); } }
static void macs(const BYTE *p) { WORD k; for (k = 0; k < 6; k++) { if (k) an(":"); hex(p[k], 2); } }
static void txt(WORD nr) { an(StrGet(hi, nr)); }
static char alles[2000]; static WORD na;          /* Text der Anzeige */
static void raus(void)
{
    WORD n = strlen(zl);
    if (na + n + 3 < sizeof alles) { memcpy(alles + na, zl, n); na += n; alles[na++] = '\r'; alles[na++] = '\n'; alles[na] = 0; DlgSetText(dlg, ID_LISTE, alles); }
    DbgPrint("NETPRUEF:"); DbgPrint(zl); zl[0] = 0; TaskYield();
}
static WORD ipein(LPCSTR s, BYTE *z)              /* 1 = gueltig; was dahinter steht, zaehlt nicht */
{
    WORD k, v, da;
    for (k = 0; k < 4; k++) {
        for (v = da = 0; *s >= '0' && *s <= '9' && v < 256; da = 1) v = v * 10 + (*s++ - '0');
        if (!da || v > 255 || (k < 3 && *s++ != '.')) return 0; z[k] = (BYTE)v;
    }
    return 1;
}
static WORD hexein(LPCSTR s) { WORD v = 0, c; for (; (c = *s) != 0; s++) { c |= 32; if (c >= '0' && c <= '9') v = v << 4 | c - '0'; else if (c >= 'a' && c <= 'f') v = v << 4 | c - 87; else break; } return v; }

/* ---- Rahmen ---- */
static WORD summe(const BYTE *p, WORD n) { DWORD s = 0; WORD k; for (k = 0; k + 1 < n; k += 2) s += (WORD)(p[k] << 8 | p[k + 1]); if (n & 1) s += (WORD)(p[n - 1] << 8); while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return (WORD)~s; }
static void w16(BYTE *p, WORD v) { p[0] = (BYTE)(v >> 8); p[1] = (BYTE)v; }
static WORD l16(const BYTE *p) { return (WORD)(p[0] << 8 | p[1]); }
static WORD senden(WORD n) { WORD k, e = 0; if (n < 60) { memset(tx + n, 0, 60 - n); n = 60; } for (k = 0; k < 50 && (e = nd->send(tx, n)) == RD_ERR_BUSY; k++) ; return e; }
static void eth(const BYTE *z, WORD typ) { memcpy(tx, z, 6); memcpy(tx + 6, mac, 6); w16(tx + 12, typ); }
static void arp(WORD op, const BYTE *zm, const BYTE *zi) { static const BYTE k[6] = { 0, 1, 8, 0, 6, 4 }; eth(op == 1 ? rund : zm, 0x0806); memcpy(tx + 14, k, 6); w16(tx + 20, op); memcpy(tx + 22, mac, 6); memcpy(tx + 28, ip, 4); memcpy(tx + 32, op == 1 ? null : zm, 6); memcpy(tx + 38, zi, 4); senden(42); }
static void ipkopf(const BYTE *zi, BYTE pr, WORD n) { BYTE *i = tx + 14; memset(i, 0, 20); i[0] = 0x45; w16(i + 2, n + 20); w16(i + 4, ++pingid); i[8] = 64; i[9] = pr; memcpy(i + 12, ip, 4); memcpy(i + 16, zi, 4); w16(i + 10, summe(i, 20)); }
static void ping(void)
{
    WORD k; BYTE *p = tx + 34; eth(zmac, 0x0800); ipkopf(ziel, 1, 40); memset(p, 0, 8); p[0] = 8; w16(p + 4, 0x5244); w16(p + 6, pingnr);
    for (k = 8; k < 40; k++) p[k] = (BYTE)('a' + k); w16(p + 2, summe(p, 40)); senden(74);
}
static void dhcpfrage(void)                       /* DHCPDISCOVER mit Rundrufantwort */
{
    static const BYTE o[] = { 0x63, 0x82, 0x53, 0x63, 53, 1, 1, 55, 2, 1, 3, 255 }; BYTE *u = tx + 34;
    eth(rund, 0x0800); memset(tx + 34, 0, 308); w16(u, 68); w16(u + 2, 67); w16(u + 4, 308); u[8] = 1; u[9] = 1; u[10] = 6; memcpy(u + 12, mac + 2, 4); u[18] = 0x80; memcpy(u + 36, mac, 6); memcpy(u + 244, o, sizeof o);
    ipkopf(rund, 17, 308); senden(342);
}
static void angebotlesen(const BYTE *b, WORD n)
{
    WORD i = 240, typ = 0; if (n < 244 || b[0] != 2 || memcmp(b + 4, mac + 2, 4) || memcmp(b + 28, mac, 6) || l16(b + 236) != 0x6382) return;
    while (i + 1 < n && b[i] != 255) { WORD l; if (!b[i]) { i++; continue; } l = b[i + 1]; if (i + 2 + l > n) break; if (b[i] == 53 && l) typ = b[i + 2]; if (b[i] == 3 && l >= 4) memcpy(gw, b + i + 2, 4); if (b[i] == 54 && l >= 4) memcpy(srv, b + i + 2, 4); i += 2 + l; }
    if (typ == 2) { memcpy(ip, b + 16, 4); angebot = 1; }
}
static void holen(void)                           /* alles abholen, was da ist */
{
    WORD n, w, kl, tl; BYTE *i;
    for (w = 0; w < 32 && (n = nd->recv(rx, sizeof rx)) != 0; w++) {
        nrx++; if (rx[0] & 1) nrund++; if (n < 42) continue;
        if (l16(rx + 12) == 0x0806 && l16(rx + 16) == 0x0800) {
            if (l16(rx + 20) == 2 && !memcmp(rx + 28, ziel, 4)) { memcpy(zmac, rx + 22, 6); bekannt = 1; }
            else if (l16(rx + 20) == 1 && memcmp(ip, null, 4) && !memcmp(rx + 38, ip, 4)) { static BYTE m[6], q[4]; memcpy(m, rx + 22, 6); memcpy(q, rx + 28, 4); arp(2, m, q); }   /* die Gegenstelle fragt nach uns, bevor sie antworten kann */
        } else if (l16(rx + 12) == 0x0800 && (rx[14] >> 4) == 4) {
            i = rx + 14; kl = (WORD)((i[0] & 15) * 4); tl = l16(i + 2); if (kl < 20 || tl > n - 14 || tl < kl + 8) continue;
            if (i[9] == 1 && !memcmp(i + 12, ziel, 4) && i[kl] == 0 && l16(i + kl + 4) == 0x5244 && l16(i + kl + 6) == pingnr && !summe(i + kl, tl - kl)) pingda = 1;
            if (i[9] == 17 && l16(i + kl) == 67 && l16(i + kl + 2) == 68) angebotlesen(i + kl + 8, tl - kl - 8);
        }
    }
}
static WORD warte(const BYTE *z, WORD ms) { DWORD a = TickCount(); do { holen(); if (z && *z) return 1; TaskYield(); } while (!stop && TickCount() - a < ms); return 0; }

/* ---- Ablauf ---- */
static WORD stand(void)                           /* 1 = Auskunft da */
{
    if (nd->h.groesse < sizeof(NETDRVS)) return 0;
    memset(&ns, 0, sizeof ns); ns.groesse = sizeof ns; return ((NETDRVS FAR *)nd)->stand && !((NETDRVS FAR *)nd)->stand(&ns);
}
static void karte(void)
{
    WORD k; an("  "); for (k = 0; ns.karte[k] && k < sizeof ns.karte - 1; k++) { char c[2]; c[0] = ns.karte[k]; c[1] = 0; an(c); }
    if (ns.ort != 0xFFFF) { an(", PCI "); zahl(ns.ort >> 8); an(":"); zahl(ns.ort >> 3 & 31); an("."); zahl(ns.ort & 7); } an(", Port "); hex(ns.ea, 4); an("h, IRQ "); zahl(ns.irq); raus();
}
static void leitung(void) { txt(10); txt(ns.verb == 2 ? 11 : ns.verb == 1 ? 12 : 13); if (ns.verb == 2) { if (ns.mbit) { zahl(ns.mbit); an(" Mbit, "); txt(ns.voll ? 14 : 15); } else txt(16); } raus(); }
static void register_(void)
{
    WORD k; txt(17); zahl(ns.gesendet); txt(18); zahl(ns.empfangen); txt(19); zahl(ns.sfehler); an(" / "); zahl(ns.efehler); txt(20); zahl(ns.neu); raus();
    for (k = 0; k < ns.nreg && k < 20; k++) { WORD i; char c[2]; c[1] = 0; an(k % 3 ? "   " : "  "); for (i = 0; i < 12 && (c[0] = ns.reg[k].name[i]) != 0; i++) an(c); an(" "); hex(ns.reg[k].wert, 4); if (k % 3 == 2) raus(); }
    if (zl[0]) raus();
}
static void eigeneip(void)
{
    NETINFO ni; WORD k; memset(ip, 0, 4); memset(gw, 0, 4);
    if (treu && NetCaps(&ni) != RD_ERR_NOTSUP && ni.flags & NI_UP) { for (k = 0; k < 4; k++) { ip[k] = (BYTE)(ni.ip >> 8 * k); gw[k] = (BYTE)(ni.gateway >> 8 * k); } txt(21); ips(ip); txt(22); raus(); return; }
    if (!ProfileGetInt(ini, "Netz", "DHCP", 1)) { ProfileGetStr(ini, "Netz", "Gateway", "", sb, sizeof sb); ipein(sb, gw); ProfileGetStr(ini, "Netz", "IP", "", sb, sizeof sb); if (ipein(sb, ip)) { txt(21); ips(ip); txt(23); raus(); return; } }
    for (k = 0, angebot = 0; k < 3 && !angebot && !stop; k++) { memset(ip, 0, 4); dhcpfrage(); warte(&angebot, 2500); }
    txt(21); if (angebot) { ips(ip); txt(24); ips(srv); an(")"); } else txt(25); raus();
}
static void gegenstelle(void)
{
    WORD k, da = 0; DWORD t, a, su = 0;
    if (!zieltxt[0]) memcpy(ziel, gw, 4); else if (!ipein(zieltxt, ziel)) memset(ziel, 0, 4);
    if (!memcmp(ziel, null, 4)) { txt(26); raus(); return; }
    bekannt = 0; a = TickCount(); for (k = 0; k < 4 && !bekannt && !stop; k++) { arp(1, 0, ziel); warte(&bekannt, 1000); } t = TickCount() - a;
    an("ARP "); ips(ziel); if (!bekannt) { txt(27); raus(); return; } an(": "); macs(zmac); an(", "); zahl(t); an(" ms"); raus();
    if (!memcmp(ip, null, 4)) { txt(28); raus(); return; }
    for (k = 0; k < 10 && !stop; k++) { pingnr = k + 1; pingda = 0; a = TickCount(); ping(); if (warte((BYTE *)&pingda, 1000)) { da++; su += TickCount() - a; } }
    an("Ping "); ips(ziel); an(": "); zahl(da); txt(29); zahl(k); if (da) { an(", "); zahl(su / da); an(" ms"); } raus();
}
static void pruefen(void)
{
    void (__far __pascal * FAR *h)(WORD) = (void (__far __pascal * FAR *)(WORD))_rd2api[RDO_NETHAKEN]; HMOD tm; WORD e, k; DWORD a; char ein[13];
    NETINFO ni;
    SendMessage(DlgItem(dlg, ID_LISTE), C_SETLIMIT, sizeof alles, MAKELONG(80, 60)); na = 0; zl[0] = 0; nrx = nrund = 0; stop = 0;
    DlgGetText(dlg, ID_DRV, adapter, sizeof adapter); DlgGetText(dlg, ID_ZIEL, zieltxt, sizeof zieltxt); strcpy(ein, adapter); strupr(ein); if (!ein[0]) { txt(2); raus(); return; }
    if (!(tm = ModLoad("RDTREIB.MOD"))) { txt(3); raus(); return; }
    treu = (BYTE)(*h != 0 && !NetCaps(&ni)); if (*h) (*h)(0);   /* RDTCP gibt die Karte her */
    nd = (NETDRV FAR *)((TRLADEN)ModProc(tm, 2))(ein, DRV_NET);
    if (!nd) { e = LastError(); an(ein); txt(4); zahl(e); an(")"); raus(); txt(5); raus(); }
    else {
        ProfileGetStr(ini, "Netz", "EA", "0", sb, sizeof sb);
        a = TickCount(); e = nd->h.init(hexein(sb)); a = TickCount() - a;
        txt(6); an(ein); an(", "); if (e) { txt(7); zahl(e); } else txt(8); an(", "); zahl(a); an(" ms"); raus();
        k = stand(); if (k && ns.karte[0]) karte();
        if (e) { if (k && ns.schritt && ns.schritt < 8) { txt(30 + ns.schritt); raus(); } }
        else {
            nd->mac(mac); txt(9); macs(mac); raus();
            if (k) { a = TickCount(); while (ns.verb == 1 && !stop && TickCount() - a < 6000) { warte(0, 200); stand(); } leitung(); }
            eigeneip(); if (!stop) gegenstelle();
            txt(38); zahl(nrx); txt(39); zahl(nrund); an(")"); raus();
            if (stand()) register_();
        }
        nd->h.done(); ((TRFREI)ModProc(tm, 3))(&nd->h); nd = 0;
    }
    if (*h) (*h)(1); ModFree(tm);
    txt(stop ? 41 : 40); raus();
}
static void vorlauf(void) { DWORD a = TickCount(); NETINFO ni; if (!NetStart(dlg)) while (NetCaps(&ni) && TickCount() - a < 15000) TaskYield(); DbgHex("NETPRUEF: Netz vorher", NetCaps(&ni)); }
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    (void)p2; dlg = d;
    if (msg == M_INITDIALOG) { DlgSetText(d, ID_DRV, adapter); DlgSetText(d, ID_ZIEL, zieltxt); if (test) PostMessage(d, M_COMMAND, ID_OK, 0); return FALSE; }
    if (msg != M_COMMAND) return FALSE;
    if (p1 == ID_OK) { if (laeuft) return TRUE; laeuft = 1; EnableWindow(DlgItem(d, ID_OK), FALSE); if (test == 2) vorlauf(); pruefen(); if (test == 2) { NETINFO ni; DbgHex("NETPRUEF: Netz danach", NetCaps(&ni)); } EnableWindow(DlgItem(d, ID_OK), TRUE); laeuft = 0; if (test) DialogEnd(d, ID_OK); return TRUE; }
    if (p1 == ID_CANCEL && laeuft) { stop = 1; return TRUE; }   /* erst aufhoeren, dann schliessen */
    return FALSE;
}
static LPCSTR wort(LPCSTR c, char *z, WORD n) { WORD k = 0; while (*c == ' ') c++; while (*c && *c != ' ') { if (k < n - 1) z[k++] = *c; c++; } z[k] = 0; return c; }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    static SYSINFO s; static char t[4]; (void)show; hi = inst;
    KernInfo(&s); _fstrcpy(ini, s.home); if (ini[0] && ini[strlen(ini) - 1] != '\\') strcat(ini, "\\"); strcat(ini, "RD2.INI");
    ProfileGetStr(ini, "Netz", "Adapter", "", adapter, sizeof adapter); if (!adapter[0]) strcpy(adapter, "EL90X.DRV");
    if (cmd) { cmd = wort(cmd, t, sizeof t); if (t[0] == 'T') { test = t[1] == 'N' ? 2 : 1; wort(wort(cmd, sb, 13), zieltxt, sizeof zieltxt); if (sb[0]) strcpy(adapter, sb); } }
    DialogRun(inst, 10, 0, dproc, 0);
    return 0;
}
