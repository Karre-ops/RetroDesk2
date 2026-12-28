/* RDTCP.C - TCP/IP fuer RD2 (Checkliste Punkt 8), aus RetroDesk 1.x mod/tcp.c, ohne mTCP.
 * Laeuft auf dem Paketreiber oder, wenn keiner geladen ist, auf einem Netztreiber von RD2 ([Netz] Adapter=NE2000.DRV, NETDRV, 24.12.2026): ARP, IPv4 (ohne Fragmente), ICMP-Echo, TCP (Client und Lauschen),
 * UDP, DHCP, DNS. Alle API-Funktionen kehren sofort zurueck, Ergebnisse kommen als Nachricht
 * (M_NETSTATE, M_NETRESOLVED, M_NETCONNECT, M_NETDATA, M_NETSEND, M_NETCLOSED, M_NETACCEPT).
 * Geladen von RDKX beim ersten NetStart; RdModInit traegt die Exporte in die API-Tabelle ein und
 * haengt sich ueber rd_api[RDO_NETHAKEN] in den Kern: 2 = Pakete bearbeiten (input_poll), 0 = Paketreiber
 * frei (RunDos, Ende von RD), 1 = wieder an. Je Verbindung 4 KB Empfang, 2 KB Senden (MemAlloc, fest).
 * IP-Adressen als DWORD: erstes Byte der Adresse im niedrigsten Byte (wie im Paket).
 * Einstellungen in RD2.INI [Netz]: DHCP=1, IP=, Maske=, Gateway=, DNS=, Paket=0x60 (0 = suchen),
 * MSS=1024, Name=RD2. Die letzte DHCP-Adresse steht in Lease= (gilt weiter, wenn der Server schweigt),
 * ein Zeitserver aus DHCP (Option 42) in NTPDHCP=. */
#include <i86.h>
#include <dos.h>
#include <conio.h>
#include <string.h>
#include "RD2.H"
#include "RD2ORD.H"
#include "RD2DRV.H"

#define NPAK  32                                  /* wie PKT.ASM: hoechstens so viele Pakete ... */
#define RING  9216                                /* ... in so viel Platz (volles 8-KB-Fenster: 8 x 1078 oder 16 x 590 Bytes) */
#define SLOT  1518
#define NS    8
#define RXB   4096
#define TXB   2048
#define NDNS  4
#define F_FIN 1
#define F_SYN 2
#define F_RST 4
#define F_PSH 8
#define F_ACK 16
enum { S_FREE, S_ARP, S_SYN, S_OPEN, S_FIN, S_DONE, S_ERR, S_LISTEN, S_SYNR, S_UDP };

unsigned char __cdecl rx_buf[RING];              /* von PKT.ASM gefuellt, Pakete liegen dicht hintereinander */
volatile unsigned __cdecl rx_len[NPAK], __cdecl rx_tail;
unsigned __cdecl rx_off[NPAK], __cdecl rx_pos, __cdecl rx_plen, __cdecl rx_drop;
unsigned char __cdecl rx_head;
extern void __cdecl __far pk_recv(void);
extern FARPROC FAR *_rd2api;

typedef struct {
    BYTE st, udp, wfin, rfin, tries, dups, gem, zu, lis, mfin, mcon, ackn, swill;   /* mcon: M_NETCONNECT steht noch aus, ackn: unbestaetigte Pakete, swill: M_NETSEND gewuenscht */
    HWND w;
    WORD lport, rport, rmss, rwin, rto, tsent, rh, rt;
    BYTE rip[4], rmac[6];
    DWORD una, nxt, end, rcv, iss, adv, max;      /* adv: bis hierher ist das Fenster gemeldet; max: bis hierher schon einmal gesendet */
    WORD probe, tzu; BYTE still;                  /* Fenster 0: Abstand der Nachfragen, wie viele ohne Antwort; tzu: letzter Fortschritt nach NetClose */
    HMEM hm; BYTE FAR *rx; BYTE FAR *tb; WORD rxb, txb;   /* Empfang 4 oder 8 KB (NO_GROSS), Senden 2 oder 4 KB (NO_SENDEN) */
} SOCK;
static SOCK so[NS];
static struct { BYTE ip[4], mac[6]; WORD t; } arpc[8];
static WORD arpn, arpw;
static struct { HWND w; WORD id, tries, t0, port; BYTE st; char name[64]; } dq[NDNS];
static BYTE my_ip[4], mask[4], gw[4], dns[4], my_mac[6], dh_srv[4], dh_ntp[4], lease[20];
static BYTE up, startet, pausiert, busy, dh_st, dh_tries, use_dhcp, dh_type;
static BYTE dh_neu, frage, belegt; static DWORD dh_miete, dh_seit, dh_frist;   /* dh_neu: Verlaengern laeuft; dh_miete: Mietzeit in ms (0 = unbegrenzt) ab dh_seit; frage: Pruefung, ob die gemerkte Adresse schon jemand hat */
static WORD nrx, ntx, nwied, pvec, h_ip = 0xFFFF, h_arp = 0xFFFF, nport, mss = 1024, fehler = RD_ERR_NOTSUP, dh_t0, ipid;
static DWORD dh_xid;
static HWND warte[4];
static BYTE tx[SLOT], dhb[16];
static NETDRV FAR *nd; static HMOD tm; static WORD ea; static char adapter[13];   /* Netztreiber statt Paketreiber */
static char ini[80], hname[16], sb[96]; static DWORD fp;   /* fp: Pruefzahl der Einstellungen beim Start, 0 = keine (RDNET aendert sie) */
static BYTE ipb[4], dmac[6];
static const BYTE bcast[6] = { 255, 255, 255, 255, 255, 255 };
static const BYTE ip_bc[4] = { 255, 255, 255, 255 };
static void (__far __pascal * FAR *haken)(WORD);
static FARPROC alt[10];

/* ---------------- Hilfen ---------------- */
static WORD ticks(void) { return (WORD)(TaktCount() >> 3); }   /* 18,2 Hz wie die BIOS-Uhr, aber ohne ihren Sprung um Mitternacht */
static DWORD mac32(void);
static DWORD zufall(void)                         /* Folgenummern, Ports, DNS-Kennungen: nicht aus der Uhrzeit zu erraten */
{
    static DWORD z; WORD v;
    _disable(); outp(0x43, 0); v = inp(0x40); v |= (WORD)inp(0x40) << 8; _enable();
    z = (z ^ v ^ mac32()) * 1664525UL + 1013904223UL + TaktCount(); z ^= z >> 13;
    return z;
}
static void put16(BYTE *p, WORD v) { p[0] = (BYTE)(v >> 8); p[1] = (BYTE)v; }
static WORD get16(const BYTE *p) { return (p[0] << 8) | p[1]; }
static void put32(BYTE *p, DWORD v) { put16(p, (WORD)(v >> 16)); put16(p + 2, (WORD)v); }
static DWORD get32(const BYTE *p) { return ((DWORD)get16(p) << 16) | get16(p + 2); }
static DWORD ipd(const BYTE *ip) { return (DWORD)ip[0] | ((DWORD)ip[1] << 8) | ((DWORD)ip[2] << 16) | ((DWORD)ip[3] << 24); }
static void dip(BYTE *ip, DWORD v) { ip[0] = (BYTE)v; ip[1] = (BYTE)(v >> 8); ip[2] = (BYTE)(v >> 16); ip[3] = (BYTE)(v >> 24); }
static DWORD mac32(void) { return get32(my_mac + 2); }
static BYTE null4(const BYTE *ip) { return !(ip[0] | ip[1] | ip[2] | ip[3]); }

unsigned csum16(const void *b, unsigned n);
#pragma aux csum16 = \
    "xor bx, bx" "shr cx, 1" "pushf" "jcxz L2" "clc" \
    "L1: lodsw" "adc bx, ax" "loop L1" "adc bx, 0" "adc bx, 0" \
    "L2: popf" "jnc L3" "lodsb" "xor ah, ah" "add bx, ax" "adc bx, 0" "adc bx, 0" \
    "L3:" parm [si] [cx] value [bx] modify [ax cx si];
static DWORD cadd(DWORD s, const BYTE *b, WORD n) { WORD v = csum16(b, n); return s + (WORD)((v << 8) | (v >> 8)); }
static WORD cfin(DWORD s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return (WORD)~s; }

static BYTE ip_parse(LPCSTR s, BYTE *ip)          /* "1.2.3.4" -> 1 */
{
    WORD i, v;
    for (i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9') return 0;
        for (v = 0; *s >= '0' && *s <= '9'; s++) v = v * 10 + *s - '0';
        if (v > 255) return 0;
        ip[i] = (BYTE)v;
        if (i < 3 && *s++ != '.') return 0;
    }
    return *s == 0 || *s == ' ' || *s == '/';
}
static char *ipstr(char *o, const BYTE *ip)
{
    WORD i, v;
    for (i = 0; i < 4; i++) {
        v = ip[i];
        if (v >= 100) *o++ = (char)('0' + v / 100);
        if (v >= 10) *o++ = (char)('0' + v / 10 % 10);
        *o++ = (char)('0' + v % 10);
        *o++ = (char)(i < 3 ? '.' : 0);
    }
    return o - 1;
}
static BYTE post(HWND w, WORD m, WORD p1, DWORD p2) { return (BYTE)(w && PostMessage(w, m, p1, p2)); }   /* 0: Warteschlange voll */

/* ---------------- Paketreiber ---------------- */
/* Aufruf des Paketreibers ohne int86x (das geht im Modul mit SS != DS nicht): pushf + call far auf den Vektor */
static WORD ra, rb, rc, rd, rsi, rdi, res; static BYTE rcf; static DWORD pvp;
static BYTE pk(void)
{
    _asm {
        push bp
        push si
        push di
        push es
        push ds
        mov  ax, res
        mov  es, ax
        mov  bx, rb
        mov  cx, rc
        mov  dx, rd
        mov  si, rsi
        mov  di, rdi
        mov  ax, ra
        pushf
        call dword ptr pvp
        pushf
        push ax
        mov  bp, sp
        mov  ds, [bp+4]
        pop  ax
        mov  ra, ax
        pop  ax
        and  al, 1
        mov  rcf, al
        mov  rb, bx
        mov  rc, cx
        mov  rd, dx
        pop  ds
        pop  es
        pop  di
        pop  si
        pop  bp
    }
    return !rcf;
}
static WORD dseg(void) { return FP_SEG((void __far *)tx); }
static WORD pk_access(WORD typ)
{
    static BYTE t[2][2]; static WORD k;
    BYTE *tp = t[k++ & 1];
    put16(tp, typ);
    ra = 0x0201; rb = 0xFFFF; rd = 0; rsi = (unsigned)tp; rc = 2;
    res = FP_SEG(pk_recv); rdi = FP_OFF(pk_recv);
    return pk() ? ra : 0xFFFF;
}
static void pk_release(WORD h) { if (h == 0xFFFF) return; ra = 0x0300; rb = h; pk(); }
static void pk_send(WORD n)
{
    if (n < 60) { memset(tx + n, 0, 60 - n); n = 60; }
    ntx++; if (nd) { nd->send(tx, n); return; }
    ra = 0x0400; rsi = (unsigned)tx; rc = n; pk();
}
static WORD find_pkt(WORD want)
{
    WORD i; char __far *p;
    for (i = want ? want : 0x60; i <= (want ? want : 0x80); i++) {
        p = *(char __far * __far *)MK_FP(0, i * 4);
        if (p && _fmemcmp(p + 3, "PKT DRVR", 8) == 0) { pvp = (DWORD)p; return i; }
    }
    return 0;
}
static BYTE pk_an(void)                           /* Typen IP und ARP anmelden, MAC holen */
{
    if (nd) return (BYTE)(!nd->h.init(ea) && !nd->mac(my_mac));
    if ((h_ip = pk_access(0x0800)) == 0xFFFF || (h_arp = pk_access(0x0806)) == 0xFFFF) { pk_release(h_ip); h_ip = h_arp = 0xFFFF; return 0; }
    ra = 0x0600; rb = h_ip; res = dseg(); rdi = (unsigned)my_mac; rc = 6;
    return pk();
}
static void pk_aus(void) { if (nd) { nd->h.done(); return; } pk_release(h_ip); pk_release(h_arp); h_ip = h_arp = 0xFFFF; }

/* ---------------- Ethernet, ARP, IP ---------------- */
static void eth(const BYTE *dm, WORD typ) { memcpy(tx, dm, 6); memcpy(tx + 6, my_mac, 6); put16(tx + 12, typ); }
static void arp_send(WORD op, const BYTE *tm, const BYTE *tip)
{
    BYTE *a = tx + 14;
    eth(op == 1 ? bcast : tm, 0x0806);
    put16(a, 1); put16(a + 2, 0x0800); a[4] = 6; a[5] = 4; put16(a + 6, op);
    memcpy(a + 8, my_mac, 6); memcpy(a + 14, my_ip, 4);
    if (op == 1) memset(a + 18, 0, 6); else memcpy(a + 18, tm, 6);
    memcpy(a + 24, tip, 4);
    pk_send(42);
}
static void arp_put(const BYTE *ip, const BYTE *mac, BYTE neu)
{
    WORD i;
    for (i = 0; i < arpn; i++) if (!memcmp(arpc[i].ip, ip, 4)) { memcpy(arpc[i].mac, mac, 6); arpc[i].t = ticks(); return; }
    if (!neu) return;
    if (arpn < 8) i = arpn++; else { i = arpw; arpw = (arpw + 1) & 7; }
    memcpy(arpc[i].ip, ip, 4); memcpy(arpc[i].mac, mac, 6); arpc[i].t = ticks();
}
static void arp_in(const BYTE *a)
{
    if (get16(a) != 1 || get16(a + 2) != 0x0800 || a[4] != 6 || a[5] != 4) return;   /* nur Ethernet/IPv4 */
    if (frage && !memcmp(a + 14, lease, 4) && memcmp(a + 8, my_mac, 6)) belegt = 1;
    if (!null4(my_ip) && !memcmp(a + 24, my_ip, 4)) { arp_put(a + 14, a + 8, 1); if (get16(a + 6) == 1) arp_send(2, a + 8, a + 14); }
    else arp_put(a + 14, a + 8, 0);
}
static const BYTE *hop(const BYTE *ip)            /* naechster Sprung: eigenes Netz direkt, sonst Gateway */
{
    WORD i;
    for (i = 0; i < 4; i++) if ((ip[i] ^ my_ip[i]) & mask[i]) return gw;
    return ip;
}
static BYTE mac_von(const BYTE *ip, BYTE *mac, BYTE fragen)   /* 1 = bekannt; sonst ARP-Anfrage */
{
    const BYTE *h; WORD i;
    if (!memcmp(ip, ip_bc, 4)) { memcpy(mac, bcast, 6); return 1; }
    h = hop(ip);
    if (null4(h)) return 0;
    for (i = 0; i < arpn; i++) if (!memcmp(arpc[i].ip, h, 4)) {
        memcpy(mac, arpc[i].mac, 6);
        if (ticks() - arpc[i].t > 10920) { arpc[i].t = ticks(); arp_send(1, 0, h); }   /* 10 min alt: gilt weiter, aber nachfragen */
        return 1;
    }
    if (fragen) arp_send(1, 0, h);
    return 0;
}
static void arp_weg(const BYTE *ip)               /* Eintrag des naechsten Sprungs vergessen */
{
    const BYTE *h = hop(ip); WORD i;
    for (i = 0; i < arpn; i++) if (!memcmp(arpc[i].ip, h, 4)) memset(arpc[i].ip, 0, 4);
}
static void ip_out(const BYTE *ip, const BYTE *mac, BYTE proto, WORD n)
{
    BYTE *h = tx + 14;
    eth(mac, 0x0800);
    h[0] = 0x45; h[1] = 0; put16(h + 2, 20 + n); put16(h + 4, ++ipid); put16(h + 6, 0x4000);
    h[8] = 64; h[9] = proto; h[10] = h[11] = 0;
    memcpy(h + 12, my_ip, 4); memcpy(h + 16, ip, 4);
    put16(h + 10, cfin(cadd(0, h, 20)));
    pk_send(34 + n);
}
static void udp_out(const BYTE *ip, const BYTE *mac, WORD sp, WORD dp, WORD n)   /* Daten ab tx + 42 */
{
    BYTE *u = tx + 34; DWORD s;
    put16(u, sp); put16(u + 2, dp); put16(u + 4, 8 + n); u[6] = u[7] = 0;
    s = cadd(cadd(0, my_ip, 4), ip, 4) + 17 + 8 + n;
    s = cfin(cadd(s, u, 8 + n)); put16(u + 6, (WORD)s ? (WORD)s : 0xFFFF);
    ip_out(ip, mac, 17, 8 + n);
}

/* ---------------- Einstellungen, DHCP ---------------- */
static WORD hexzahl(LPCSTR s)
{
    WORD v = 0;
    if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    for (;; s++) {
        if (*s >= '0' && *s <= '9') v = v * 16 + *s - '0';
        else if ((*s | 32) >= 'a' && (*s | 32) <= 'f') v = v * 16 + (*s | 32) - 'a' + 10;
        else return v;
    }
}
static void ini_ip(LPCSTR k, BYTE *ip) { ProfileGetStr(ini, "Netz", k, "", sb, sizeof sb); if (!ip_parse(sb, ip)) memset(ip, 0, 4); }
static void lease_lesen(void)                     /* Lease=IP Maske Gateway DNS Server */
{
    char *p = sb; WORD i;
    ProfileGetStr(ini, "Netz", "Lease", "", sb, sizeof sb);
    memset(lease, 0, sizeof lease);
    for (i = 0; i < 5 && *p; i++) {
        if (!ip_parse(p, lease + i * 4)) { memset(lease, 0, sizeof lease); return; }
        while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
    }
}
static void lease_schreiben(void)
{
    char *p = sb;
    p = ipstr(p, my_ip); *p++ = ' '; p = ipstr(p, mask); *p++ = ' '; p = ipstr(p, gw); *p++ = ' ';
    p = ipstr(p, dns); *p++ = ' '; ipstr(p, dh_srv);
    ProfileSetStr(ini, "Netz", "Lease", sb);
    if (!null4(dh_ntp)) { ipstr(sb, dh_ntp); ProfileSetStr(ini, "Netz", "NTPDHCP", sb); }
}
static void dhcp_send(BYTE typ, const BYTE *want, const BYTE *srv)   /* dh_neu: verlaengern, die Adresse gilt dabei weiter */
{
    BYTE *b = tx + 42, *o; WORD n;
    memset(b, 0, 300);
    b[0] = 1; b[1] = 1; b[2] = 6;
    put32(b + 4, dh_xid); if (dh_neu) memcpy(b + 12, my_ip, 4); else put16(b + 10, 0x8000);
    memcpy(b + 28, my_mac, 6);
    b[236] = 99; b[237] = 130; b[238] = 83; b[239] = 99;
    o = b + 240;
    *o++ = 53; *o++ = 1; *o++ = typ;
    *o++ = 61; *o++ = 7; *o++ = 1; memcpy(o, my_mac, 6); o += 6;
    if (want) { *o++ = 50; *o++ = 4; memcpy(o, want, 4); o += 4; }
    if (srv)  { *o++ = 54; *o++ = 4; memcpy(o, srv, 4); o += 4; }
    if (hname[0]) { n = strlen(hname); *o++ = 12; *o++ = (BYTE)n; memcpy(o, hname, n); o += n; }
    *o++ = 55; *o++ = 5; *o++ = 1; *o++ = 3; *o++ = 6; *o++ = 42; *o++ = 51;
    *o = 255;
    if (!dh_neu) memset(my_ip, 0, 4);
    udp_out(ip_bc, bcast, 68, 67, 300);
    dh_t0 = ticks();
}
static void dhcp_in(const BYTE *b, WORD n)
{
    const BYTE *o, *e = b + n; BYTE t = 0;
    if (n < 244 || b[0] != 2 || get32(b + 4) != dh_xid || memcmp(b + 28, my_mac, 6)) return;
    if (b[236] != 99 || b[237] != 130 || b[238] != 83 || b[239] != 99) return;
    memcpy(dhb, b + 16, 4); memset(dhb + 4, 0, 12); dh_frist = 0;
    for (o = b + 240; o < e && *o != 255; o += 2 + o[1]) {
        if (!*o) { o--; continue; }
        if (o + 2 > e || o + 2 + o[1] > e) break;
        if (o[1] >= 4) {
            if (*o == 1) memcpy(dhb + 4, o + 2, 4);
            else if (*o == 3) memcpy(dhb + 8, o + 2, 4);
            else if (*o == 6) memcpy(dhb + 12, o + 2, 4);
            else if (*o == 54 && dh_st == 1) memcpy(dh_srv, o + 2, 4);
            else if (*o == 42) memcpy(dh_ntp, o + 2, 4);
            else if (*o == 51) dh_frist = get32(o + 2);
        }
        if (*o == 53 && o[1]) t = o[2];
    }
    if (null4(dhb) && (t == 2 || t == 5)) return;   /* ohne Adresse kein Angebot */
    dh_type = t;
}
static void mieten(void)                          /* Mietzeit laeuft ab jetzt; mehr als 40 Tage zaehlt TickCount nicht */
{
    dh_seit = TickCount(); dh_miete = dh_frist > 3456000UL ? 0 : dh_frist * 1000; if (dh_miete && dh_miete < 60000UL) dh_miete = 60000UL;
}
static void fertig(WORD e)                        /* Start beendet: alle Wartenden benachrichtigen */
{
    WORD i;
    startet = 0; fehler = e; up = e == 0;
    if (!up) { pk_aus(); fp = 0; }
    for (i = 0; i < 4; i++) if (warte[i]) { post(warte[i], M_NETSTATE, up ? NS_OPEN : NS_ERROR, e); warte[i] = 0; }
    if (up) { nport = 1024 + ((WORD)(zufall() >> 8) & 0x3FFF); DbgPrint("RDTCP: Netz bereit"); ipstr(sb, my_ip); DbgPrint(sb); }
    else { DbgHex("RDTCP: Netz Fehler", e); DbgHex("RDTCP: Pakete", nrx); DbgHex("RDTCP: verworfen", rx_drop); DbgHex("RDTCP: Treiber", pvec); }
}
static void lease_nehmen(void) { memcpy(my_ip, lease, 4); memcpy(mask, lease + 4, 4); memcpy(gw, lease + 8, 4); memcpy(dns, lease + 12, 4); }
static void dhcp_takt(void)                       /* 1 DISCOVER gesendet, 2 REQUEST gesendet, 3 REQUEST alte Adresse, 4 Server schweigt: hat jemand die alte Adresse? */
{
    WORD t = ticks() - dh_t0;
    if (dh_st == 4) {
        if (!belegt && t < 9) return;
        if (!belegt && ++dh_tries < 3) { arp_send(1, 0, lease); dh_t0 = ticks(); return; }
        frage = 0; dh_st = 0;
        if (belegt) { DbgPrint("RDTCP: gemerkte Adresse ist vergeben"); fertig(RD_ERR_TIMEOUT); return; }
        lease_nehmen(); dh_frist = 120; mieten(); fertig(0); return;   /* jede Minute beim Server nachfragen */
    }
    if (dh_type == 2 && dh_st == 1) { memcpy(ipb, dhb, 4); dh_st = 2; dh_tries = 0; dh_type = 0; dhcp_send(3, ipb, dh_srv); return; }
    if (dh_type == 5 && (dh_st == 2 || dh_st == 3)) {
        memcpy(my_ip, dhb, 4); memcpy(mask, dhb + 4, 4); memcpy(gw, dhb + 8, 4); memcpy(dns, dhb + 12, 4);
        if (!mask[0]) mask[0] = mask[1] = mask[2] = 255;
        dh_st = 0; mieten(); lease_schreiben(); fertig(0); return;
    }
    if (dh_type == 6) { dh_st = 1; dh_tries = 0; dh_type = 0; dhcp_send(1, 0, 0); return; }   /* NAK: neu anfragen */
    dh_type = 0;
    if (t < (dh_tries < 2 ? 36 : 72)) return;
    if (++dh_tries < 4) { if (dh_st == 1) dhcp_send(1, 0, 0); else if (dh_st == 2) dhcp_send(3, ipb, dh_srv); else dhcp_send(3, lease, 0); return; }
    if (dh_st == 3) { dh_st = 1; dh_tries = 0; dhcp_send(1, 0, 0); return; }
    dh_st = 0;
    if (!null4(lease)) {                          /* Server schweigt: alte Adresse gilt weiter, wenn sie sonst niemand hat */
        dh_st = 4; dh_tries = 0; belegt = 0; frage = 1; arp_send(1, 0, lease); dh_t0 = ticks(); return;
    }
    fertig(RD_ERR_TIMEOUT);
}

/* ---------------- TCP ---------------- */
static WORD rfrei(SOCK *c) { return c->rxb - (c->rh - c->rt); }
static WORD offen(SOCK *c) { long r = (long)(c->adv - c->rcv); return r > 0 ? (WORD)r : 0; }   /* gemeldetes Fenster, noch nicht belegt */
static WORD stueck(SOCK *c) { return mss < (c->rxb >> 1) ? mss : c->rxb >> 1; }
static WORD rwin(SOCK *c)                         /* Fenster nur in ganzen Schritten groesser melden (RFC 1122, 17.12.2026), nie kleiner */
{
    WORD f = rfrei(c), o = offen(c);
    return f > o && f - o >= stueck(c) ? f : o;
}
static void tcp_out(SOCK *c, BYTE fl, WORD n, DWORD seq)   /* n Bytes ab seq aus dem Sendepuffer */
{
    BYTE *t = tx + 34; WORD hl = (fl & F_SYN) ? 24 : 20, i, w; DWORD s;
    put16(t, c->lport); put16(t + 2, c->rport); put32(t + 4, seq);
    put32(t + 8, (fl & F_ACK) ? c->rcv : 0);
    t[12] = (BYTE)((hl / 4) << 4); t[13] = fl;
    w = c->udp ? 0 : rwin(c); c->adv = c->rcv + w; c->ackn = 0;
    put16(t + 14, w); t[16] = t[17] = t[18] = t[19] = 0;
    if (fl & F_SYN) { t[20] = 2; t[21] = 4; put16(t + 22, mss); }
    if (n) {
        i = (WORD)seq & (c->txb - 1); w = c->txb - i;
        if (n > w) { _fmemcpy(t + hl, c->tb + i, w); _fmemcpy(t + hl + w, c->tb, n - w); }
        else _fmemcpy(t + hl, c->tb + i, n);
    }
    s = cadd(cadd(0, my_ip, 4), c->rip, 4) + 6 + hl + n;
    put16(t + 16, cfin(cadd(s, t, hl + n)));
    ip_out(c->rip, c->rmac, 6, hl + n);
}
static void bestaetigen(SOCK *c) { tcp_out(c, F_ACK, 0, c->st == S_FIN ? c->end + 1 : c->nxt); }
static void senden(SOCK *c)                       /* was das Fenster erlaubt; danach ggf. FIN */
{
    WORD n;
    if (c->st != S_OPEN) return;
    while (c->nxt != c->end) {
        DWORD fl = c->nxt - c->una;
        if (fl >= c->rwin) break;
        n = (WORD)(c->end - c->nxt);
        if (n > c->rmss) n = c->rmss;
        if (n > c->rwin - fl) n = (WORD)(c->rwin - fl);
        if (n < c->rmss && fl && !c->wfin) break; /* Rest erst mit der naechsten Bestaetigung: keine winzigen Pakete (Nagle) */
        if (c->una == c->nxt) c->tsent = ticks();
        tcp_out(c, F_ACK | F_PSH, n, c->nxt); c->nxt += n;
        if ((long)(c->nxt - c->max) > 0) c->max = c->nxt;
    }
    if (c->wfin && c->nxt == c->end) {
        c->st = S_FIN; c->tsent = ticks(); c->tries = 0;
        tcp_out(c, F_ACK | F_FIN, 0, c->end); c->nxt = c->max = c->end + 1;
    }
}
static void wiederholen(SOCK *c)
{
    c->tsent = ticks(); nwied++;
    if (c->st == S_SYN) tcp_out(c, F_SYN, 0, c->iss);
    else if (c->st == S_SYNR) tcp_out(c, F_SYN | F_ACK, 0, c->iss);
    else if (c->st == S_OPEN && c->una != c->nxt) { c->nxt = c->una; senden(c); }
    else if (c->st == S_FIN) {
        if ((long)(c->end - c->una) > 0) {        /* Daten vor dem FIN fehlen noch */
            WORD n = (WORD)(c->end - c->una); if (n > c->rmss) n = c->rmss;
            tcp_out(c, F_ACK | F_PSH, n, c->una);
        } else tcp_out(c, F_ACK | F_FIN, 0, c->end);
    }
}
static void frei(SOCK *c)
{
    if (c->hm) { MemUnlock(c->hm); MemFree(c->hm); }
    memset(c, 0, sizeof *c);
}
static SOCK *neu(HWND w, BYTE udp)                /* NO_GROSS: 8 KB Empfang, NO_SENDEN: 4 KB Senden, wenn der Speicher reicht */
{
    WORD i, b = udp & 2 ? 2 * RXB : RXB, s = udp & 4 ? 2 * TXB : TXB; SOCK *c; HMEM h = 0;
    for (i = 0; i < NS && so[i].st != S_FREE; i++) ;
    if (i == NS) { SetLastError(RD_ERR_BUSY); return 0; }
    if (udp & 6) h = MemAlloc(b + s, MEM_FIXED | MEM_SHARE);
    if (!h) { b = RXB; s = TXB; h = MemAlloc(RXB + TXB, MEM_FIXED | MEM_SHARE); }
    if (!h) { SetLastError(RD_ERR_NOMEM); return 0; }
    c = &so[i]; memset(c, 0, sizeof *c);
    c->hm = h; c->rx = (BYTE FAR *)MemLock(h); c->rxb = b; c->txb = s; c->tb = c->rx + b; c->w = w; c->udp = (BYTE)(udp & 1);
    do {                                          /* Port, den hier noch niemand hat */
        nport += 1 + ((WORD)zufall() & 7); if (nport < 1024 || nport > 60000U) nport = 1024 + ((WORD)zufall() & 0x3FF);
        for (i = 0; i < NS && !(so[i].st && so[i].lport == nport); i++) ;
    } while (i < NS);
    c->lport = nport; c->rmss = 536; c->rto = 18; c->rwin = 0;
    return c;
}
static WORD hnd(SOCK *c) { return (WORD)(c - so) + 1; }
static void offen_melden(SOCK *c) { c->mcon = (BYTE)!post(c->w, M_NETCONNECT, hnd(c), 0); }   /* Warteschlange voll: takt holt es nach */
static void schliessen_melden(SOCK *c, WORD e) { if (!c->mfin && post(c->w, M_NETCLOSED, hnd(c), e)) c->mfin = 1; }   /* nicht angekommen: Takt versucht es wieder */
static void fehl(SOCK *c, WORD e)
{
    BYTE war = c->st;
    if (war == S_SYNR) { frei(c); return; }       /* das Programm kennt die Verbindung noch nicht */
    c->st = S_ERR;
    if (war == S_ARP || war == S_SYN) { post(c->w, M_NETCONNECT, hnd(c), e); c->mfin = 1; } else schliessen_melden(c, e);
    if (c->zu) frei(c);
}
static void verbunden(SOCK *c)
{
    if (c->udp) { c->st = S_UDP; offen_melden(c); return; }
    c->iss = zufall(); c->una = c->iss; c->nxt = c->end = c->max = c->iss + 1;
    c->st = S_SYN; c->tries = 0; wiederholen(c);
}
static void rx_rein(SOCK *c, const BYTE *d, WORD k)
{
    WORD i = c->rh & (c->rxb - 1), b = c->rxb;
    if (k > b - i) { _fmemcpy(c->rx + i, d, b - i); _fmemcpy(c->rx, d + (b - i), k - (b - i)); }
    else _fmemcpy(c->rx + i, d, k);
    c->rh += k;
}
static void melde_daten(SOCK *c) { if (!c->gem && !c->mcon && c->rh != c->rt && post(c->w, M_NETDATA, hnd(c), (DWORD)(WORD)(c->rh - c->rt))) c->gem = 1; }
static void melde_platz(SOCK *c)                  /* NetSend nahm nicht alles: wieder mindestens halb leer */
{
    WORD a = c->txb - (WORD)(c->end - c->una);
    if (c->swill && c->st == S_OPEN && !c->wfin && a >= c->txb >> 1 && post(c->w, M_NETSEND, hnd(c), a)) c->swill = 0;
}
static void messen(SOCK *c) { WORD r = ticks() - c->tsent; c->rto = r > 62 ? 128 : r * 2 + 4; }   /* Wiederholzeit, hoechstens 7 s */
static void abweisen(const BYTE *f, const BYTE *ih, const BYTE *t, WORD n)   /* RST auf ein Paket ohne Verbindung: die Gegenstelle muss nicht warten */
{
    static SOCK r; BYTE fl = t[13];
    if ((fl & F_RST) || memcmp(ih + 16, my_ip, 4)) return;
    memcpy(r.rip, ih + 12, 4); memcpy(r.rmac, f + 6, 6); r.rport = get16(t); r.lport = get16(t + 2); r.udp = 1;   /* udp: Fenster 0 */
    if (fl & F_ACK) { tcp_out(&r, F_RST, 0, get32(t + 8)); return; }
    r.rcv = get32(t + 4) + n + (fl & F_SYN ? 1 : 0) + (fl & F_FIN ? 1 : 0); tcp_out(&r, F_RST | F_ACK, 0, 0);
}
static void tcp_in(const BYTE *f, const BYTE *ih, const BYTE *t, WORD n)
{
    DWORD s, seq, ack; WORD hl, dl, i, k; BYTE fl, sofort = 1; SOCK *c, *l = 0; const BYTE *d;
    if (n < 20) return;
    s = cadd(0, ih + 12, 8) + 6 + n;
    if (cfin(cadd(s, t, n))) return;
    for (i = 0; i < NS; i++) {
        c = &so[i];
        if (c->st == S_LISTEN && get16(t + 2) == c->lport) l = c;
        if ((c->st >= S_SYN && c->st <= S_DONE) || c->st == S_SYNR)
            if (!c->udp && get16(t) == c->rport && get16(t + 2) == c->lport && !memcmp(ih + 12, c->rip, 4)) break;
    }
    seq = get32(t + 4); ack = get32(t + 8); hl = (t[12] >> 4) * 4; fl = t[13];
    if (hl < 20 || hl > n) return;
    if (i == NS) {                                /* neue Verbindung an einen Lauscher */
        if (!l) { abweisen(f, ih, t, n - hl); return; }
        if ((fl & (F_SYN | F_ACK | F_RST)) != F_SYN) { abweisen(f, ih, t, n - hl); return; }
        for (i = k = 0; i < NS; i++) if (so[i].st == S_SYNR) k++;
        if (k > 2 || !(c = neu(l->w, 0))) return; /* hoechstens drei halbe Verbindungen: die uebrigen Plaetze bleiben fuer Programme */
        memcpy(c->rip, ih + 12, 4); memcpy(c->rmac, f + 6, 6); c->rport = get16(t); c->lport = l->lport;
        c->lis = (BYTE)hnd(l); c->rcv = c->adv = seq + 1; c->rwin = get16(t + 14);
        for (k = 20; k + 3 < hl; ) { if (!t[k]) break; if (t[k] == 1) { k++; continue; } if (t[k] == 2 && t[k + 1] == 4) c->rmss = get16(t + k + 2); if (t[k + 1] < 2) break; k += t[k + 1]; }
        if (c->rmss < 64) c->rmss = 536; if (c->rmss > mss) c->rmss = mss;   /* MSS 0 vom Gegenueber haengte den Versand */
        c->iss = zufall(); c->una = c->iss; c->nxt = c->end = c->max = c->iss + 1;
        c->st = S_SYNR; wiederholen(c); return;
    }
    d = t + hl; dl = n - hl;
    if (fl & F_RST) {                             /* nur mit passender Nummer: sonst koennte jeder im Netz trennen (RFC 5961) */
        if (c->st == S_DONE) return;
        if (c->st == S_SYN ? (fl & F_ACK) && ack == c->nxt : seq == c->rcv) fehl(c, RD_ERR_NET);
        else if (c->st != S_SYN && seq - c->rcv < (DWORD)offen(c)) bestaetigen(c);
        return;
    }
    if (c->st == S_SYN) {
        if ((fl & (F_SYN | F_ACK)) != (F_SYN | F_ACK) || ack != c->nxt) return;
        for (k = 20; k + 3 < hl; ) { if (!t[k]) break; if (t[k] == 1) { k++; continue; } if (t[k] == 2 && t[k + 1] == 4) c->rmss = get16(t + k + 2); if (t[k + 1] < 2) break; k += t[k + 1]; }
        if (c->rmss < 64) c->rmss = 536; if (c->rmss > mss) c->rmss = mss;   /* MSS 0 vom Gegenueber haengte den Versand */
        c->rcv = c->adv = seq + 1; c->una = ack; c->rwin = get16(t + 14);
        c->st = S_OPEN; c->tries = 0; messen(c);
        tcp_out(c, F_ACK, 0, c->nxt);
        offen_melden(c);
        senden(c); return;
    }
    if (c->st == S_SYNR) {
        if (!(fl & F_ACK) || ack != c->nxt) return;
        c->st = S_OPEN; c->una = ack; c->tries = 0; c->rwin = get16(t + 14);
        post(c->w, M_NETACCEPT, hnd(c), c->lis);
    }
    if (fl & F_ACK) {
        c->still = 0;
        if ((long)(ack - c->una) > 0 && (long)(ack - c->max) <= 0) {   /* max, nicht nxt: nach einer Wiederholung kann die Gegenstelle schon mehr haben */
            BYTE rec = c->tries; DWORD vor = ack - c->una;
            if (!rec) messen(c);
            c->una = ack; if ((long)(ack - c->nxt) > 0) c->nxt = ack;
            c->tries = 0; c->dups = 0; c->tsent = ticks(); if (vor > 1 || get16(t + 14)) c->tzu = c->tsent; melde_platz(c);   /* einzelne Pruefbytes bei Fenster 0 sind kein Fortschritt */
        } else if (ack == c->una && !dl && c->una != c->nxt && c->st == S_OPEN && ++c->dups == 3) wiederholen(c);
        c->rwin = get16(t + 14); if (c->rwin) c->probe = 0;
    }
    if (!dl && !(fl & F_FIN) && seq != c->rcv && seq - c->rcv >= (DWORD)offen(c)) { bestaetigen(c); return; }   /* Lebenszeichen, wiederholtes SYN/ACK */
    if (dl || (fl & F_FIN)) {
        s = c->rcv - seq;
        if ((long)s > 0 && s <= dl && !c->rfin) { d += (WORD)s; dl -= (WORD)s; seq = c->rcv; }   /* <=: Wiederholung Daten+FIN, Daten schon da: FIN gilt */
        if (seq == c->rcv && !c->rfin) {
            k = dl < rfrei(c) ? dl : rfrei(c);
            if (k) { rx_rein(c, d, k); c->rcv += k; melde_daten(c); }
            if (k && k == dl && !(fl & F_FIN)) sofort = (BYTE)(++c->ackn >= 4);   /* der Reihe nach: takt bestaetigt gesammelt */
            if ((fl & F_FIN) && k == dl) { c->rcv++; c->rfin = 1; schliessen_melden(c, 0); }
        }
        if (sofort) bestaetigen(c);
    }
    if (c->st == S_FIN && c->una == c->end + 1 && c->rfin) { c->st = S_DONE; if (c->zu) frei(c); }
    else senden(c);
}
static BYTE dns_frage(const BYTE *b, const BYTE *e, const char *s)   /* Antwort mit genau einer Frage, und zwar unserer */
{
    const BYTE *p = b + 12; WORD n;
    if (!(b[2] & 0x80) || get16(b + 4) != 1) return 0;
    while (*s) {
        if (p >= e || !(n = *p++) || n > 63 || n > (WORD)(e - p)) return 0;
        for (; n; n--, p++, s++) if (!*s || *s == '.' || ((*p ^ *s) & ((*p | 32) >= 'a' && (*p | 32) <= 'z' ? 0xDF : 0xFF))) return 0;
        if (*s == '.') s++; else if (*s) return 0;
    }
    return (BYTE)(p + 5 <= e && !*p && get16(p + 1) == 1 && get16(p + 3) == 1);
}
static BYTE rund_ip(const BYTE *ip)               /* Rundruf: allgemein oder an das eigene Netz */
{
    WORD i;
    for (i = 0; i < 4; i++) if ((ip[i] | mask[i]) != 255) return 0;
    return 1;
}
static void udp_in(const BYTE *ih, const BYTE *u, WORD n)
{
    WORD i, dp = get16(u + 2), m;
    if (n < 8) return;
    m = get16(u + 4); if (m < 8 || m > n) return;
    if ((u[6] | u[7]) && cfin(cadd(cadd(0, ih + 12, 8) + 17 + m, u, m))) return;   /* UDP-Pruefsumme, wenn gesetzt (Audit 24.11.) */
    m -= 8;
    if (dp == 68 && (dh_st || dh_neu)) { dhcp_in(u + 8, m); return; }
    for (i = 0; i < NDNS; i++)                    /* DNS-Antwort */
        if (dq[i].st && dp == dq[i].port && m >= 12 && get16(u + 8) == dq[i].id && get16(u) == 53 && !memcmp(ih + 12, dns, 4)) {   /* nur vom eingestellten DNS-Server */
            const BYTE *b = u + 8, *p = b + 12, *e = b + m; WORD an = get16(b + 6), k;
            if (!dns_frage(b, e, dq[i].name)) return;   /* keine Antwort oder auf eine andere Frage */
            if ((b[3] & 15) || !an) { post(dq[i].w, M_NETRESOLVED, RD_ERR_NOTFOUND, 0); dq[i].st = 0; return; }
            while (p < e && *p && *p < 0xC0) p += *p + 1;
            p += (p < e && *p >= 0xC0) ? 6 : 5;   /* Ende des Namens (0 oder Zeiger), Typ, Klasse */
            if (p > e) p = e;
            for (k = 0; k < an && p + 12 <= e; k++) {
                while (p < e && *p && *p < 0xC0) p += *p + 1;   /* Name: Labels, dann 0 oder Zeiger (auch gemischt) */
                p += (p < e && *p >= 0xC0) ? 2 : 1;
                if (p + 10 > e) break;
                if (get16(p) == 1 && get16(p + 8) == 4 && p + 14 <= e) { post(dq[i].w, M_NETRESOLVED, 0, ipd(p + 10)); dq[i].st = 0; return; }
                if (get16(p + 8) > (WORD)(e - p) - 10) break;   /* Laenge nie ueber das Paket (kein Zeigerueberlauf) */
                p += 10 + get16(p + 8);
            }
            post(dq[i].w, M_NETRESOLVED, RD_ERR_NOTFOUND, 0); dq[i].st = 0; return;
        }
    for (i = 0; i < NS; i++) {
        SOCK *c = &so[i];
        if (c->st == S_UDP && dp == c->lport && rfrei(c) >= m + 2 && (!memcmp(ih + 12, c->rip, 4) || rund_ip(c->rip))) {   /* nur von der Gegenstelle (Port darf ein anderer sein) */
            static BYTE l[2]; l[0] = (BYTE)m; l[1] = (BYTE)(m >> 8);
            rx_rein(c, l, 2); rx_rein(c, u + 8, m); melde_daten(c); return;
        }
    }
}
static void ip_in(const BYTE *f, WORD len)
{
    const BYTE *h = f + 14; WORD hl, tl;
    if (len < 34 || (h[0] >> 4) != 4 || dh_st == 4) return;
    hl = (h[0] & 15) * 4; tl = get16(h + 2);
    if (hl < 20 || tl < hl || tl > len - 14) return;
    if (dh_st) { if (h[9] == 17) udp_in(h, h + hl, tl - hl); return; }
    if (memcmp(h + 16, my_ip, 4) && memcmp(h + 16, ip_bc, 4)) return;
    if (get16(h + 6) & 0x3FFF) return;
    if (cfin(cadd(0, h, hl))) return;
    arp_put(h + 12, f + 6, 0);
    if (h[9] == 6) tcp_in(f, h, h + hl, tl - hl);
    else if (h[9] == 17) udp_in(h, h + hl, tl - hl);
    else if (h[9] == 1 && h[hl] == 8 && tl - hl <= SLOT - 34) {
        BYTE *o = tx + 34; WORD m = tl - hl;
        memcpy(o, h + hl, m); o[0] = 0; o[2] = o[3] = 0;
        put16(o + 2, cfin(cadd(0, o, m)));
        memcpy(ipb, h + 12, 4); memcpy(dmac, f + 6, 6);
        ip_out(ipb, dmac, 1, m);
    }
}

/* ---------------- DNS ---------------- */
static void dns_send(WORD i)
{
    BYTE *q = tx + 42, *p; const char *s = dq[i].name; WORD n;
    put16(q, dq[i].id); put16(q + 2, 0x0100); put16(q + 4, 1); put16(q + 6, 0); put16(q + 8, 0); put16(q + 10, 0);
    p = q + 12;
    while (*s) { BYTE *l = p++; n = 0; while (*s && *s != '.') { *p++ = *s++; n++; } *l = (BYTE)n; if (*s) s++; }
    *p++ = 0; put16(p, 1); put16(p + 2, 1); p += 4;
    udp_out(dns, dmac, dq[i].port, 53, (WORD)(p - q));
}
static void dns_takt(void)
{
    WORD i;
    for (i = 0; i < NDNS; i++) {
        if (!dq[i].st) continue;
        if (dq[i].st == 1) { if (mac_von(dns, dmac, 0)) { dq[i].st = 2; dq[i].tries = 0; dns_send(i); dq[i].t0 = ticks(); } else if (ticks() - dq[i].t0 > 9) { if (++dq[i].tries > 4) { post(dq[i].w, M_NETRESOLVED, RD_ERR_NET, 0); dq[i].st = 0; } else { mac_von(dns, dmac, 1); dq[i].t0 = ticks(); } } continue; }
        if (ticks() - dq[i].t0 < 36) continue;
        if (++dq[i].tries > 3) { post(dq[i].w, M_NETRESOLVED, RD_ERR_TIMEOUT, 0); dq[i].st = 0; continue; }
        mac_von(dns, dmac, 0); dns_send(i); dq[i].t0 = ticks();
    }
}

/* ---------------- Abfrage (aus input_poll des Kerns) ---------------- */
static void rein(BYTE *f, WORD n)
{
    WORD typ = get16(f + 12);
    if (typ == 0x0806 && n >= 42) arp_in(f + 14); else if (typ == 0x0800) ip_in(f, n);
}
static void alles_weg(WORD e)                     /* Netz faellt aus: Programme und Wartende erfahren es */
{
    WORD i;
    for (i = 0; i < NS; i++) if (so[i].st && so[i].st != S_ERR && so[i].st != S_DONE) { if (so[i].zu) frei(&so[i]); else fehl(&so[i], e); }
    for (i = 0; i < NDNS; i++) if (dq[i].st) { post(dq[i].w, M_NETRESOLVED, e, 0); dq[i].st = 0; }
}
static void miete_takt(void)                      /* nach der halben Mietzeit verlaengern, dann jede Minute; schweigt der Server, gilt die Adresse weiter */
{
    DWORD v = TickCount() - dh_seit;
    if (dh_neu && dh_type) {
        BYTE t = dh_type; dh_type = 0;
        if (t == 5 && !memcmp(dhb, my_ip, 4)) { dh_neu = 0; mieten(); DbgPrint("RDTCP: Adresse verlaengert"); return; }
        if (t == 6) {                             /* zurueckgenommen: Verbindungen enden, neue Adresse holen */
            DbgPrint("RDTCP: Adresse zurueckgenommen"); dh_neu = 0; dh_miete = 0;
            alles_weg(RD_ERR_NET); up = 0; startet = 1; arpn = 0; dh_st = 1; dh_tries = 0; dhcp_send(1, 0, 0); return;
        }
    }
    if (v < dh_miete >> 1 || (dh_neu && (WORD)(ticks() - dh_t0) < 1092)) return;
    dh_neu = 1; dh_type = 0; dh_xid = zufall(); dhcp_send(3, 0, 0);
}
static void takt(void)
{
    WORD n, i; SOCK *c;
    if (nd) for (i = 0; i < NPAK && (n = nd->recv(rx_buf, SLOT)) != 0; i++) { rein(rx_buf, n); nrx++; }
    while ((n = rx_len[rx_tail]) != 0) {
        rein(rx_buf + rx_off[rx_tail], n);
        i = rx_tail; rx_tail = (i + 1) & (NPAK - 1); rx_len[i] = 0; nrx++;   /* Reihenfolge: PKT.ASM liest rx_tail im Interrupt */
    }
    for (c = so; c < so + NS; c++) if (c->ackn) bestaetigen(c);   /* eine Bestaetigung fuer alles Abgeholte */
    if (dh_st) { dhcp_takt(); return; }
    if (!up) return;
    if (dh_miete) { miete_takt(); if (!up) return; }
    dns_takt();
    for (i = 0; i < NS; i++) {
        c = &so[i];
        if (c->st == S_FREE) continue;
        if (c->w && !IsWindow(c->w)) {            /* Programm ist weg: Verbindung abbauen */
            c->w = 0; c->zu = 1; c->tzu = ticks();
            if (c->st == S_OPEN) { c->wfin = 1; senden(c); } else if (c->st != S_FIN) { frei(c); continue; }
        }
        if (c->mcon) offen_melden(c);
        if (c->w) { melde_daten(c); melde_platz(c); if (!c->mfin && (c->rfin || c->st == S_ERR)) schliessen_melden(c, c->rfin ? 0 : RD_ERR_NET); }   /* verlorene Meldungen nachholen */
        if (c->st == S_FIN && c->una == c->end + 1) {   /* FIN bestaetigt: hoechstens 10 s auf das der Gegenseite warten */
            if (ticks() - c->tsent > 182) { c->st = S_DONE; if (c->zu) frei(c); }
            continue;
        }
        if (c->st == S_ARP) {
            if (mac_von(c->rip, c->rmac, 0)) { verbunden(c); continue; }
            if (ticks() - c->tsent < 9) continue;
            if (++c->tries > 4) { fehl(c, RD_ERR_NET); continue; }
            mac_von(c->rip, c->rmac, 1); c->tsent = ticks(); continue;
        }
        if (c->st != S_SYN && c->st != S_SYNR && c->st != S_OPEN && c->st != S_FIN) continue;
        if (c->st == S_OPEN && c->una == c->nxt) {
            if (c->nxt == c->end && !c->wfin) continue;
            senden(c);
            if (c->st != S_OPEN || c->una != c->nxt) continue;
            /* Fenster 0: mit einem Byte nachfragen, die Meldung "wieder offen" kann verloren gehen (RFC 1122) */
            if (c->zu && (WORD)(ticks() - c->tzu) > 1092) { tcp_out(c, F_RST | F_ACK, 0, c->nxt); frei(c); continue; }   /* geschlossen und 60 s kein Fortschritt */
            if ((WORD)(ticks() - c->tsent) < (c->probe ? c->probe : 91)) continue;
            if (c->still >= 8) { fehl(c, RD_ERR_TIMEOUT); continue; }
            c->still++; c->tries = 0; c->probe = c->probe ? (c->probe < 546 ? c->probe * 2 : 1092) : 182; c->tsent = ticks();
            tcp_out(c, F_ACK | F_PSH, 1, c->una); if ((long)(c->una + 1 - c->max) > 0) c->max = c->una + 1;
            continue;
        }
        if (ticks() - c->tsent < c->rto) continue;
        if (++c->tries > (c->st == S_SYNR ? 3 : 8)) { fehl(c, RD_ERR_TIMEOUT); continue; }
        if (c->tries > 2) {                       /* vielleicht hat der Nachbar eine andere Karte: neu fragen */
            if (c->tries == 3) arp_weg(c->rip);
            mac_von(c->rip, c->rmac, 1);
        }
        c->rto = c->rto < 64 ? c->rto * 2 : 128;
        wiederholen(c);
    }
}
static void RDEXPORT n_Haken(WORD art)
{
    if (art == 2) { if (!busy && !pausiert && (up || dh_st)) { busy = 1; takt(); busy = 0; } return; }
    if (art == 0) { if (!pausiert && (h_ip != 0xFFFF || (nd && (up || startet)))) { pk_aus(); pausiert = 1; } return; }
    if (art == 1 && pausiert) { pausiert = 0; if (!pk_an()) { alles_weg(RD_ERR_NET); up = 0; dh_st = dh_neu = 0; if (startet) fertig(RD_ERR_NET); fehler = RD_ERR_NET; fp = 0; } }
}
static void sperre(void) { while (busy) TaskYield(); busy = 1; }
static void frei_s(void) { busy = 0; }
static SOCK *sock(HSOCK s) { return s >= 1 && s <= NS && so[s - 1].st != S_FREE ? &so[s - 1] : 0; }

/* ---------------- API ---------------- */
static WORD RDEXPORT n_NetCaps(NETINFO FAR *ni)
{
    if (ni) {
        ni->ip = ipd(my_ip); ni->maske = ipd(mask); ni->gateway = ipd(gw); ni->dns = ipd(dns);
        _fmemcpy(ni->mac, my_mac, 6); ni->flags = (use_dhcp ? NI_DHCP : 0) | (up ? NI_UP : 0);
    }
    if (startet) return RD_ERR_BUSY;
    return up ? 0 : fehler;
}
static WORD konfig(void)                          /* RD2.INI [Netz] lesen; 0 = gleich wie beim letzten Start */
{
    static SYSINFO s; char *p; WORD i, gl; DWORD h = 1;
    KernInfo(&s);
    _fstrcpy(ini, s.home); if (ini[0] && ini[strlen(ini) - 1] != '\\') strcat(ini, "\\"); strcat(ini, "RD2.INI");
    for (i = 0; i < 9; i++) {
        static const char *k[9] = { "EA", "Adapter", "DHCP", "IP", "Maske", "Gateway", "DNS", "Paket", "MSS" };
        ProfileGetStr(ini, "Netz", k[i], "", sb, sizeof sb); p = sb; do h = h * 33 + (BYTE)*p; while (*p++);
    }
    gl = h == fp; fp = h;
    use_dhcp = ProfileGetInt(ini, "Netz", "DHCP", 1) != 0;
    mss = (WORD)ProfileGetInt(ini, "Netz", "MSS", 1024); if (mss < 256) mss = 256; if (mss > 1460) mss = 1460;
    ProfileGetStr(ini, "Netz", "Name", "RD2", hname, sizeof hname);
    ProfileGetStr(ini, "Netz", "Paket", "0", sb, sizeof sb); pvec = hexzahl(sb);
    ProfileGetStr(ini, "Netz", "EA", "0", sb, sizeof sb); ea = hexzahl(sb); ProfileGetStr(ini, "Netz", "Adapter", "", adapter, sizeof adapter);
    return !gl;
}
static WORD scheitert(WORD e) { fehler = e; fp = 0; SetLastError(e); return e; }
static WORD treiber(void)                         /* Netztreiber laden; NOTFOUND nur, wenn keiner eingestellt ist (darauf laedt RDNET den Paketreiber) */
{
    WORD e;
    if (!adapter[0]) return RD_ERR_NOTFOUND;
    if (!tm && !(tm = ModLoad("RDTREIB.MOD"))) return RD_ERR_NOTSUP;
    if ((nd = (NETDRV FAR *)((TRLADEN)ModProc(tm, 2))(adapter, DRV_NET)) != 0) return 0;
    e = LastError(); return e && e != RD_ERR_NOTFOUND ? e : RD_ERR_NOTSUP;
}
static WORD RDEXPORT n_NetStart(HWND w)
{
    WORD i;
    if (startet) { for (i = 0; i < 4; i++) if (!warte[i] || warte[i] == w) { warte[i] = w; break; } return 0; }
    if (up) {                                     /* Einstellungen geaendert (RDNET) und nichts offen: neu starten */
        for (i = 0; i < NS && !so[i].st; i++) ;
        if (!konfig() || i < NS) { post(w, M_NETSTATE, NS_OPEN, 0); return 0; }
        pk_aus(); up = 0;
    } else konfig();
    if (!use_dhcp) {
        ini_ip("IP", my_ip); ini_ip("Maske", mask); ini_ip("Gateway", gw); ini_ip("DNS", dns);
        if (null4(my_ip) || null4(mask)) return scheitert(RD_ERR_FORMAT);
    }
    if (nd) { ((TRFREI)ModProc(tm, 3))(&nd->h); nd = 0; }
    if (!(pvec = find_pkt(pvec)) && (i = treiber()) != 0) return scheitert(i);
    if (!pk_an()) return scheitert(nd ? RD_ERR_NOTSUP : RD_ERR_BUSY);
    memset(warte, 0, sizeof warte); warte[0] = w; startet = 1; arpn = 0;
    dh_miete = 0; dh_neu = 0;
    if (!use_dhcp) { fertig(0); return 0; }
    lease_lesen(); memset(dh_ntp, 0, 4);
    dh_xid = zufall(); dh_tries = 0; dh_neu = 0; dh_miete = 0; frage = 0; dh_type = 0;
    if (!null4(lease)) { dh_st = 3; dhcp_send(3, lease, 0); } else { dh_st = 1; dhcp_send(1, 0, 0); }
    return 0;
}
static WORD RDEXPORT n_NetResolve(HWND w, LPCSTR host)
{
    WORD i, n;
    if (!up) { SetLastError(RD_ERR_NET); return RD_ERR_NET; }
    if (ip_parse(host, ipb)) { post(w, M_NETRESOLVED, 0, ipd(ipb)); return 0; }
    for (i = 0; i < NDNS && dq[i].st; i++) ;
    n = _fstrlen(host);
    if (i == NDNS || n > 63 || null4(dns)) { SetLastError(RD_ERR_BUSY); return RD_ERR_BUSY; }
    sperre();
    dq[i].w = w; _fstrcpy(dq[i].name, host); dq[i].id = (WORD)(zufall() >> 8); dq[i].port = 0xF000 + i + ((WORD)(zufall() >> 8) & 0xFFC); dq[i].tries = 0; dq[i].t0 = ticks();
    if (mac_von(dns, dmac, 1)) { dq[i].st = 2; dns_send(i); } else dq[i].st = 1;
    frei_s(); return 0;
}
static HSOCK RDEXPORT n_NetOpen(HWND w, DWORD ip, WORD port, WORD flags)
{
    SOCK *c;
    if (!up) { SetLastError(RD_ERR_NET); return 0; }
    sperre();
    if (!(c = neu(w, (BYTE)flags))) { frei_s(); return 0; }
    dip(c->rip, ip); c->rport = port;
    c->st = S_ARP; c->tsent = ticks();
    if (mac_von(c->rip, c->rmac, 1)) verbunden(c);
    frei_s(); return hnd(c);
}
static HSOCK RDEXPORT n_NetListen(HWND w, WORD port, WORD flags)
{
    SOCK *c;
    (void)flags;
    if (!up) { SetLastError(RD_ERR_NET); return 0; }
    sperre();
    if ((c = neu(w, 0)) != 0) { if (port) c->lport = port; c->st = S_LISTEN; }
    frei_s(); return c ? hnd(c) : 0;
}
static WORD RDEXPORT n_NetSend(HSOCK s, const void FAR *buf, WORD n)
{
    SOCK *c = sock(s); WORD k, i, a;
    if (!c) { SetLastError(RD_ERR_HANDLE); return 0; }
    sperre();
    if (c->st == S_UDP) {                         /* ein Datagramm */
        if (n > 1472) n = 1472;                   /* mehr fasst ein Ethernet-Rahmen nicht */
        _fmemcpy(tx + 42, buf, n); udp_out(c->rip, c->rmac, c->lport, c->rport, n);
        frei_s(); return n;
    }
    if (c->st != S_OPEN || c->wfin) { frei_s(); return 0; }
    a = c->txb - (WORD)(c->end - c->una);         /* frei im Sendepuffer */
    k = n; if (a < n) { k = a; c->swill = 1; }    /* Rest: M_NETSEND meldet, wenn wieder Platz ist */
    i = (WORD)c->end & (c->txb - 1); a = c->txb - i;
    if (k > a) { _fmemcpy(c->tb + i, buf, a); _fmemcpy(c->tb, (const BYTE FAR *)buf + a, k - a); }
    else _fmemcpy(c->tb + i, buf, k);
    c->end += k;
    senden(c);
    frei_s(); return k;
}
static WORD RDEXPORT n_NetRecv(HSOCK s, void FAR *buf, WORD n)
{
    SOCK *c = sock(s); WORD k, i, j;
    if (!c) { SetLastError(RD_ERR_HANDLE); return 0; }
    sperre();
    c->gem = 0;
    if (c->udp) {
        if (c->rh == c->rt) { frei_s(); return 0; }
        i = c->rxb - 1; k = c->rx[c->rt & i] | (c->rx[(c->rt + 1) & i] << 8); c->rt += 2;
        for (j = 0; j < k; j++) { if (j < n) ((BYTE FAR *)buf)[j] = c->rx[(c->rt + j) & i]; }
        c->rt += k; if (k > n) k = n;
        frei_s(); return k;
    }
    k = c->rh - c->rt; if (k > n) k = n;
    i = c->rt & (c->rxb - 1);
    if (k > c->rxb - i) { _fmemcpy(buf, c->rx + i, c->rxb - i); _fmemcpy((BYTE FAR *)buf + (c->rxb - i), c->rx, k - (c->rxb - i)); }
    else _fmemcpy(buf, c->rx + i, k);
    c->rt += k;
    if ((c->st == S_OPEN || c->st == S_FIN) && !c->rfin) {   /* Platz melden, bevor dem Sender das Fenster ausgeht (sonst wartet er bis 5 s) */
        i = offen(c); j = rfrei(c) - i;
        if (j >= c->rxb >> 1 || (i < 2 * mss && j >= stueck(c))) bestaetigen(c);
    }
    frei_s(); return k;                           /* liegt noch etwas da, meldet es takt: sonst fuellt eine Leseschleife die Warteschlange */
}
static WORD RDEXPORT n_NetClose(HSOCK s)
{
    SOCK *c = sock(s);
    if (!c) return RD_ERR_HANDLE;
    sperre();
    c->zu = 1; c->w = 0; c->tzu = ticks();
    if (c->st == S_OPEN) { c->wfin = 1; senden(c); }
    else if (c->st == S_SYN || c->st == S_SYNR) { tcp_out(c, F_RST | F_ACK, 0, c->nxt); frei(c); }
    else if (c->st != S_FIN) frei(c);
    frei_s(); return 0;
}
static WORD RDEXPORT n_NetState(HSOCK s)
{
    SOCK *c = sock(s);
    if (!c) return NS_CLOSED;
    switch (c->st) {
    case S_ARP: case S_SYN: case S_SYNR: return NS_CONNECTING;
    case S_OPEN: return c->rfin && c->rh == c->rt ? NS_CLOSING : NS_OPEN;
    case S_FIN: return NS_CLOSING;
    case S_ERR: return NS_ERROR;
    case S_DONE: return NS_CLOSED;
    }
    return NS_OPEN;
}
static DWORD RDEXPORT n_NetLocalIP(void) { return up ? ipd(my_ip) : 0; }
static DWORD RDEXPORT n_NetPeer(HSOCK s) { SOCK *c = sock(s); return c && c->st != S_LISTEN ? ipd(c->rip) : 0; }   /* API 2.8: Gegenstelle, fuer Lauscher */
static void RDEXPORT n_Ende(void)
{
    WORD i; for (i = 0; i < NS; i++) if (so[i].st) frei(&so[i]);
    if (!pausiert) pk_aus();                      /* sonst ist die Karte schon still und der Netztreiber vielleicht entladen */
    DbgHex("RDTCP: empfangen", nrx); DbgHex("RDTCP: gesendet", ntx); DbgHex("RDTCP: verworfen", rx_drop); DbgHex("RDTCP: wiederholt", nwied);   /* test/ftpbench.sh */
}

static struct { WORD n; FARPROC f[12]; } ext = { 12, {
    (FARPROC)n_Ende, (FARPROC)n_NetCaps, (FARPROC)n_NetStart, (FARPROC)n_NetResolve, (FARPROC)n_NetOpen,
    (FARPROC)n_NetListen, (FARPROC)n_NetSend, (FARPROC)n_NetRecv, (FARPROC)n_NetClose, (FARPROC)n_NetState,
    (FARPROC)n_NetLocalIP, (FARPROC)n_Haken } };
void FAR * RDAPI RdModInit(void)
{
    WORD i;
    for (i = 0; i < 10; i++) { alt[i] = _rd2api[RDO_NetCaps + i]; _rd2api[RDO_NetCaps + i] = ext.f[1 + i]; }   /* API NetCaps.. (10 Stueck) */
    _rd2api[RDO_NetPeer] = (FARPROC)n_NetPeer;
    haken = (void (__far __pascal * FAR *)(WORD))_rd2api[RDO_NETHAKEN];
    if (haken) *haken = n_Haken;
    return &ext;
}
