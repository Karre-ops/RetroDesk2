/* EL90MOD.H - Registermodell der 3Com 3C905B-TX fuer test/el90x.sh. Gebaut nach "3C90x and 3C90xB NICs Technical Reference" (89-0766-000, August 1998),
 * mit eigenen Namen und Zahlen, NICHT nach dem Treiber: Seitenangaben dahinter. Es rechnet mit eigener Zeit (0,1 us) und merkt sich, was ein Treiber
 * auf der echten Karte nicht duerfte (verst[]). Es ist kein Ersatz fuer die Karte: was das Handbuch verschweigt, weiss auch das Modell nicht.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
enum { V_FENSTER, V_BELEGT, V_EEPROM, V_AUSRICHT, V_DMA, V_DNLISTE, V_UPLISTE, V_MII, V_ERRATUM, V_PUFFER, V_DEINIT, V_BIT28, V_SCHLAF, V_NACHRESET, V_PMCSR, VMAX };
static const char *const vname[VMAX] = { "Fenster", "Befehl-waehrend-belegt", "EEPROM-zu-frueh", "Ausrichtung", "DMA-ausserhalb", "DnListPtr-belegt", "UpListPtr-ohne-Halt", "MII-Takt", "Erratum-0502", "Sendepuffer-zu-frueh-geaendert", "DMA-nach-Ende", "Bit28", "Zugriff-im-Schlaf", "Medium-ohne-Reset", "PMCSR-nicht-wortweise" };
static DWORD verst[VMAX];
static DWORD t_;                                  /* Zeit in 0,1 us */
static BYTE cfg[256];                             /* PCI-Konfigurationsraum, S. 69-78 */
static struct { BYTE da, tot; WORD klemmt; BYTE eeklemmt, dnklemmt, phyfehlt, asic0502, vergisst, lpaleer; } fa;   /* asic0502 = 0: 40-0483, TxReset trifft auch den PHY (S. 153); vergisst: danach
                                                   * ist das Aushandeln aus (S. 187); lpaleer: Gegenstelle handelt nicht aus und der PHY nennt keine Faehigkeit. Fehler: klemmt = Befehlswort (ohne Wert), das nie fertig wird */
static WORD ee_[33];
static struct {
    BYTE fenster; DWORD belegt; WORD letzter;     /* cmdInProgress bis zu dieser Zeit */
    BYTE sta[6]; WORD mask[3]; DWORD icfg; WORD maxpkt, mac; BYTE filter; WORD inten, inden; BYTE latch, intreq, upcompl, dncompl, hosterr;
    WORD eecmd, eedat; DWORD eebis; WORD rxthr, txthr; BYTE rxan, txan, stan;
    DWORD dma, dnl, upl, upst; BYTE dnst, upst_, geschaut, aufgefuellt;
    BYTE txs[32], ntxs; BYTE st[14]; WORD phm, netd; BYTE neureset; } m;
static struct { WORD r0, r4; BYTE lat, kabel, exp; WORD partner; DWORD neg; BYTE lief; } phy_;     /* PHY 24, S. 161-198 */
static struct { BYTE eins, st; DWORD sr; BYTE n, aus, takt; DWORD letzte; WORD dat; } sm;     /* MII-Schieberegister, S. 206, 216-218 */
#define FMAX 40
static struct { WORD n; BYTE f; BYTE muster[4]; } rf[FMAX]; static WORD rfn, rfb;          /* Empfangs-FIFO: Inhalt wird aus den ersten Bytes neu erzeugt */
static BYTE rfk[FMAX][16];
static struct { DWORD bis; WORD n; BYTE akt; } tb; static DWORD dlbis, dlsum; static BYTE dlakt;   /* Sender, laufender Download */
static BYTE txf[2][1536]; static WORD txn[2], txnf;                                        /* Sende-FIFO: hoechstens zwei grosse Rahmen */
static BYTE txfehler;                             /* naechster Rahmen endet so: 90h Unterlauf, 88h Kollisionen, A0h zu lang, 84h Ueberlauf */
static DWORD dma_von, dma_bis; static BYTE FERNM *dma_z; static BYTE dma_verboten;             /* erlaubter Speicher */
static BYTE kaputtbus;                            /* naechster Buszugriff scheitert: masterAbort */
static DWORD ngesendet, duplexfalsch, rxverworfen, rxueber; static WORD nphy;   /* nphy: wie oft das Aushandeln von vorn begann */
 static BYTE dra[1536]; static WORD dran;   /* zuletzt auf der Leitung */
static DWORD zugriffe, grenze = 60000000UL; static jmp_buf jb;

static void v_(int n) { verst[n]++; }
static void leitungaus(const BYTE *f, WORD n);    /* Pruefprogramm */
static WORD cw(WORD r) { return (WORD)(cfg[r] | cfg[r + 1] << 8); }
static void cwe(WORD r, WORD v) { cfg[r] = (BYTE)v; cfg[r + 1] = (BYTE)(v >> 8); }
static BYTE schlaeft(void) { return (BYTE)(cfg[0xE0] & 3); }
static BYTE busan_(void) { return (BYTE)(cfg[4] & 4 && !schlaeft()); }

/* ---- DMA ---- */
static BYTE FERNM *dz(DWORD a, WORD n)
{
    if (kaputtbus) { kaputtbus = 0; m.hosterr = 1; m.dma |= 0x80000000UL; return 0; }   /* S. 106 */
    if (dma_verboten) { v_(V_DEINIT); return 0; }
    if (a < dma_von || a + n > dma_bis) { v_(V_DMA); m.hosterr = 1; m.dma |= 0x80000000UL; return 0; }
    return dma_z + (WORD)(a - dma_von);
}
static DWORD d32(DWORD a) { BYTE FERNM *p = dz(a, 4); return p ? p[0] | (DWORD)p[1] << 8 | (DWORD)p[2] << 16 | (DWORD)p[3] << 24 : 0; }
static void d32w(DWORD a, DWORD v) { BYTE FERNM *p = dz(a, 4); WORD k; if (p) for (k = 0; k < 4; k++) p[k] = (BYTE)(v >> 8 * k); }

/* ---- PHY: Aushandeln dauert 2 s, danach Verbindung ---- */
static void phyneu(void) { nphy++; phy_.neg = t_ + 20000000UL; phy_.lief = 0; phy_.lat = 0; }
static BYTE link(void) { if (!phy_.kabel) { phy_.neg = t_ + 20000000UL; phy_.lat = 0; return 0; } if (!(phy_.r0 & 0x1000)) return 0; return (BYTE)((long)(t_ - phy_.neg) >= 0); }
static WORD gemein(void) { WORD a = (WORD)(phy_.r4 & phy_.partner & 0x1E0); return a & 0x100 ? 0x100 : a & 0x80 ? 0x80 : a & 0x40 ? 0x40 : a & 0x20; }
static BYTE wirkt(void) { return (BYTE)(link() && gemein() && (m.icfg >> 20 & 15) == 8); }
static WORD phylies(WORD r)
{
    WORD s;
    switch (r) {
    case 0: return phy_.r0; case 2: return 0x0014; case 3: return 0x4400 + 1; case 4: return phy_.r4; case 5: return link() && !fa.lpaleer ? phy_.partner : 0;
    case 1: s = 0x7809; if (link()) s |= 0x20; if (link() && phy_.lat) s |= 4; phy_.lat = link(); return s;   /* Bit 2 haelt einen Abriss bis zum Lesen fest */
    }
    return 0;
}
static void physchr(WORD r, WORD v) { if (r == 0) { phy_.r0 = (WORD)(v & ~0x8200); if (v & 0x8200) phyneu(); } if (r == 4) phy_.r4 = v; }
static void mii(WORD v)                           /* steigende Flanke uebernimmt; der PHY gibt danach das naechste Bit aus */
{
    BYTE dir = (BYTE)(v >> 2 & 1), b = (BYTE)(v >> 1 & 1);
    if ((v & 1) != sm.takt) { if (t_ - sm.letzte < 2) v_(V_MII); sm.letzte = t_; }        /* mindestens 200 ns, S. 217 */
    if (v & 1 && !sm.takt) {
        if (sm.st == 0) { if (dir && b) { if (sm.eins < 255) sm.eins++; } else if (dir && sm.eins >= 32) { sm.st = 1; sm.sr = 0; sm.n = 1; sm.eins = 0; } else sm.eins = 0; }
        else if (sm.st == 1) {
            if (!dir) { sm.st = 0; sm.eins = 0; }
            else { sm.sr = sm.sr << 1 | b; if (++sm.n == 14) { sm.st = (BYTE)((sm.sr >> 5 & 31) != 24 || fa.phyfehlt ? 9 : (sm.sr >> 10 & 15) == 6 ? 2 : (sm.sr >> 10 & 15) == 5 ? 3 : 9); sm.n = 0; if (sm.st == 2) sm.dat = 0; } }
        } else if (sm.st == 2) {                  /* lesen: nach dem 1. Takt 0, dann 16 Bits */
            if (dir) { v_(V_MII); sm.st = 0; } else if (sm.n == 0) { sm.dat = phylies((WORD)(sm.sr & 31)); sm.aus = 0; sm.n = 1; } else if (sm.n <= 16) { sm.aus = (BYTE)(sm.dat >> (16 - sm.n) & 1); sm.n++; } else { sm.st = 0; sm.eins = 0; }
        } else if (sm.st == 3) { sm.sr = sm.sr << 1 | b; if (++sm.n == 18) { physchr((WORD)(sm.sr >> 18 & 31), (WORD)sm.sr); sm.st = 0; sm.eins = 0; } }
        else if (++sm.n >= 18) { sm.st = 0; sm.eins = 0; }
    }
    sm.takt = (BYTE)(v & 1); m.phm = v;
}
static WORD miilies(void) { BYTE b = 1; if (m.phm & 4) b = (BYTE)(m.phm >> 1 & 1); else if (sm.st == 2 && sm.n) b = sm.aus; return (WORD)((m.phm & ~2) | b << 1); }

/* ---- Empfang ---- */
static void rinhalt(WORD i, WORD k, BYTE *b) { *b = k < 16 ? rfk[i][k] : (BYTE)(rfk[i][14] * 7 + rfk[i][15] + k * 13 + (k >> 8)); }
/* f: Bits wie UpPktStatus 23..16 (01 overrun, 02 runt, 04 align, 08 CRC) */
static BYTE kabelein(const BYTE *kopf, WORD n, BYTE f)
{
    WORD i, k; BYTE ok = 0, rund = 1;
    if (!wirkt() || !m.rxan || (n < 60 && !f)) return 0;
    for (k = 0; k < 6; k++) if (kopf[k] != 0xFF) rund = 0;
    if (m.filter & 8) ok = 1;
    if (rund && m.filter & 4) ok = 1;
    if (kopf[0] & 1 && m.filter & 2) ok = 1;
    if (m.filter & 1) { for (k = 0; k < 6 && !((kopf[k] ^ m.sta[k]) & ~(m.mask[k >> 1] >> (k & 1) * 8) & 0xFF); k++) ; if (k == 6) ok = 1; }   /* S. 125 */
    if (!ok) return 0;
    if (rfn >= FMAX || rfb >= 4096) { rxverworfen++; return 0; }                         /* FIFO schon zu Beginn voll: faellt weg, kein Zaehler merkt es (S. 140, 144) */
    if (rfb + n > 4096) { n = (WORD)(4096 - rfb); f |= 1; m.st[5]++; rxueber++; }          /* voll waehrend des Rahmens: RxOverruns, der Rest kommt mit upOverrun an (S. 130, 144) */
    i = rfn++; rf[i].n = n; rf[i].f = f; rfb += n; for (k = 0; k < 16; k++) rfk[i][k] = kopf[k];
    m.st[7]++; return 1;
}
static void hochladen(void)                       /* S. 121 */
{
    DWORD s, a, l, e; WORD k, n, i; BYTE FERNM *p;
    for (;;) {
        if (!m.upl || m.upst_ || !busan_() || m.hosterr) return;
        if (!m.geschaut) { s = d32(m.upl + 4); if (m.hosterr) return; if (s & 0x8000) { m.upst_ = 1; return; } if (s & 0x10000000UL) v_(V_BIT28); m.geschaut = 1; }
        if (!rfn) return;
        if (fa.asic0502 && (!(m.dma & 0x20) || m.rxthr < 1514 || m.rxthr >= 8188)) v_(V_ERRATUM);     /* S. 224 */
        a = d32(m.upl + 8); l = d32(m.upl + 12); n = rf[0].n; e = 0; if (m.hosterr) return;
        if (n > (l & 0x1FFF)) { e |= 0x01000000UL; n = (WORD)(l & 0x1FFF); }                /* upOverflow */
        if (!(l & 0x80000000UL)) v_(V_DMA);
        if ((p = dz(a, n)) != 0) for (k = 0; k < n; k++) { static BYTE b; rinhalt(0, k, &b); p[k] = b; }
        if (m.hosterr) return;
        e |= (DWORD)rf[0].f << 16; if (rf[0].n >= m.maxpkt) e |= 0x00100000UL;   /* gleich oder groesser, S. 122, 130: mit der Vorgabe 1514 faellt schon ein voller Rahmen heraus */
        if (e & 0x001F0000UL) e |= 0x4000;
        a = d32(m.upl); d32w(m.upl + 4, e | 0x8000 | n); if (m.hosterr) return;
        m.upl = a; m.geschaut = 0; m.upcompl = 1; if (a & 7) v_(V_AUSRICHT);
        rfb -= rf[0].n; rfn--; for (i = 0; i < rfn; i++) { rf[i] = rf[i + 1]; for (k = 0; k < 16; k++) rfk[i][k] = rfk[i + 1][k]; }
    }
}
/* ---- Senden ---- */
static void txstat(BYTE s) { if (m.ntxs < 31) m.txs[m.ntxs++] = s; }
static DWORD psumme(DWORD a, WORD n) { BYTE FERNM *p = dz(a, n); DWORD s = n; WORD k; if (p) for (k = 0; k < n; k++) s = s * 33 + p[k]; return s; }
static void senden_(void)
{
    WORD i, k, n; DWORD a, l;
    if (tb.akt && (long)(t_ - tb.bis) >= 0) {     /* Rahmen fertig */
        tb.akt = 0;
        if (txfehler) {
            BYTE f = txfehler; txfehler = 0; txstat(f); m.txan = 0; if (f == 0x88) { txnf--; if (txnf) { txn[0] = txn[1]; memcpy(txf[0], txf[1], txn[1]); } m.st[2]++; }
        } else {
            n = txn[0]; if (n < 60) { memset(txf[0] + n, 0xAA, 60 - n); n = 60; }          /* die Karte fuellt mit Beliebigem auf */
            ngesendet++; m.st[6]++; dran = n; memcpy(dra, txf[0], n); leitungaus(dra, n);
            if (!(m.mac & 0x20) != !(gemein() & 0x140)) { duplexfalsch++; m.st[4]++; }
            txnf--; if (txnf) { txn[0] = txn[1]; memcpy(txf[0], txf[1], txn[1]); }
        }
    }
    if (!tb.akt && txnf && m.txan && wirkt()) { tb.akt = 1; tb.bis = t_ + (DWORD)(txn[0] + 24) * (gemein() & 0x180 ? 8 : 80) / 10; }
    if (dlakt && (long)(t_ - dlbis) >= 0) {        /* Rahmen im FIFO: dnComplete in den DPD, weiter (S. 101) */
        a = d32(m.dnl + 8); l = d32(m.dnl + 12);
        if (psumme(a, (WORD)(l & 0x1FFF)) != dlsum) v_(V_PUFFER);
        i = txnf++; txn[i] = (WORD)(l & 0x1FFF); { BYTE FERNM *p = dz(a, txn[i]); if (p) for (k = 0; k < txn[i]; k++) txf[i][k] = p[k]; }
        d32w(m.dnl + 4, d32(m.dnl + 4) | 0x10000UL); m.dncompl = 1; m.dnl = d32(m.dnl); dlakt = 0;
    }
    if (!dlakt && m.dnl && !m.dnst && busan_() && !m.hosterr && !fa.dnklemmt) {
        l = d32(m.dnl + 12); if (m.hosterr) return; k = (WORD)(l & 0x1FFF); n = (WORD)(txnf ? txn[0] : 0); if (txnf > 1) return; if (n + k > 2048) return;   /* 2 KB */
        if ((d32(m.dnl + 4) & 0xC0000000UL) == 0x40000000UL || !(l & 0x80000000UL) || !k || k > 1514) v_(V_DMA);
        dlakt = 1; dlbis = t_ + 50 + k / 10; dlsum = psumme(d32(m.dnl + 8), k);
    }
}
static void motor(void) { hochladen(); senden_(); }
static void zeit(DWORD n)                         /* in Schritten von hoechstens 20 us */
{
    if (++zugriffe > grenze) longjmp(jb, 1);
    while (n > 200) { t_ += 200; n -= 200; motor(); } t_ += n; motor();
}
static WORD anzeige(void)
{
    WORD s = 0;
    if (m.hosterr) s |= 2; if (m.ntxs) s |= 4; if (rfn) s |= 0x10; if (m.intreq) s |= 0x40; if (m.dncompl) s |= 0x200; if (m.upcompl) s |= 0x400;
    s &= m.inden; if (s & m.inten) m.latch = 1; return (WORD)(s | m.latch);
}
static BYTE ausgang(void) { anzeige(); return (BYTE)(m.latch && m.inten && !schlaeft()); }   /* Interruptleitung */

/* ---- Ruecksetzen, S. 151-153 ---- */
static void iconf(void) { m.icfg = ee_[0x12] | (DWORD)ee_[0x13] << 16; }
static void rxreset(WORD p) { if (!(p & 4)) { phyneu(); m.rxan = 0; m.filter = 0; } if (!(p & 8)) { rfn = rfb = 0; m.rxthr = 8188; } if (!(p & 0x100)) { m.upl = 0; m.upst = 0; m.geschaut = 0; m.upcompl = 0; m.dma &= ~0x20UL; } m.maxpkt = 1514; m.neureset |= 1; }
static void txreset(WORD p) { if (!(p & 4)) { m.txan = 0; m.ntxs = 0; if (!fa.asic0502) { phyneu(); if (fa.vergisst) phy_.r0 = 0; } } tb.akt = 0; if (!(p & 8)) { txnf = 0; m.txthr = 8188; } if (!(p & 0x100)) { m.dnl = 0; dlakt = 0; m.dncompl = 0; } m.neureset |= 2; }
static void greset(WORD p)
{
    rxreset(p); txreset(p);                       /* mit Bit 2 bleiben Sender, Empfaenger und Filter, wie sie sind (S. 151-153) */
    if (!(p & 0x10)) { iconf(); m.mac = 0; }
    if (!(p & 0x20)) m.inten = m.inden = m.latch = m.intreq = 0;
    if (!(p & 0x100)) { m.dma = 0; m.hosterr = 0; m.upst_ = m.dnst = 0; }
    memset(m.sta, 0, 6); memset(m.mask, 0, 6); m.fenster = 0; m.stan = 0; m.eebis = t_ + 1620; m.neureset = 3;
}
static void befehl(WORD c)
{
    WORD k = (WORD)(c >> 11), p = (WORD)(c & 0x7FF);
    if ((long)(m.belegt - t_) > 0) v_(V_BELEGT);
    m.letzter = c;
    switch (k) {
    case 0: greset(p); m.belegt = t_ + 8000; break;
    case 1: m.fenster = (BYTE)(p & 7); break;
    case 2: case 23: break;
    case 3: m.rxan = 0; break; case 4: if (m.neureset != 3) v_(V_NACHRESET); m.rxan = 1; break;
    case 5: rxreset(p); m.belegt = t_ + 500; break;
    case 6: if (p == 0) { m.upst_ = 1; m.belegt = t_ + 20; } if (p == 1) { m.upst_ = 0; m.geschaut = 0; } if (p == 2) { m.dnst = 1; m.belegt = t_ + 20; } if (p == 3) m.dnst = 0; break;
    case 9: if (m.neureset != 3) v_(V_NACHRESET); m.txan = 1; break; case 10: m.txan = 0; break;
    case 11: txreset(p); m.belegt = t_ + 200; break;
    case 12: m.intreq = 1; break;
    case 13: if (p & 1) m.latch = 0; if (p & 0x40) m.intreq = 0; if (p & 0x200) m.dncompl = 0; if (p & 0x400) m.upcompl = 0; break;
    case 14: m.inten = p; break; case 15: m.inden = p; break;
    case 16: m.filter = (BYTE)(p & 31); break; case 17: m.rxthr = (WORD)(p << 2); break; case 19: m.txthr = (WORD)(p << 2); break;
    case 21: m.stan = 1; break; case 22: m.stan = 0; break; case 24: break;
    default: v_(V_FENSTER);
    }
    if (fa.klemmt != 0xFFFF && k == fa.klemmt >> 11 && (k != 6 || p == (fa.klemmt & 3))) m.belegt = t_ + 0x70000000UL;
}
/* ---- Zugriffe; r = Versatz ab BAR0 ---- */
static BYTE hoert(void) { if (fa.tot || !fa.da) return 0; if (schlaeft()) { v_(V_SCHLAF); return 0; } return (BYTE)(cfg[4] & 1); }
static WORD lies16_(WORD r)
{
    if (r == 0x0E) return (WORD)(anzeige() | ((long)(m.belegt - t_) > 0 ? 0x1000 : 0) | m.fenster << 13);
    if (r >= 0x10) switch (r) { case 0x34: return (WORD)(t_ / 32); case 0x20: case 0x24: case 0x30: case 0x38: v_(V_FENSTER); return 0; default: return 0; }
    switch (m.fenster << 8 | r) {
    case 0x00A: return (WORD)(m.eecmd & 0x7F | ((long)(m.eebis - t_) > 0 || fa.eeklemmt ? 0x8000 : 0));
    case 0x00C: if ((long)(m.eebis - t_) > 0) { v_(V_EEPROM); return 0xDEAD; } return m.eedat;
    case 0x200: case 0x202: case 0x204: return (WORD)(m.sta[r] | m.sta[r + 1] << 8);
    case 0x304: return m.maxpkt; case 0x306: return m.mac; case 0x308: return 0x000A; case 0x30A: return (WORD)(4096 - rfb); case 0x30C: return 2048;
    case 0x406: return (WORD)(m.netd & 0x40 | (fa.asic0502 ? 0 : 8) << 1 | (m.rxan ? 0x400 : 0) | (m.txan ? 0x800 : 0) | (tb.akt ? 0x200 : 0));
    case 0x408: return miilies(); case 0x40A: return (WORD)(0x800 | (tb.akt ? 0x1000 : 0));
    case 0x500: return m.txthr; case 0x506: return m.rxthr; case 0x50A: return m.inten; case 0x50C: return m.inden;
    case 0x60A: case 0x60C: return 0; case 0x70C: return 0;
    }
    v_(V_FENSTER); return 0;
}
static void schr16_(WORD r, WORD v)
{
    if (r == 0x0E) { befehl(v); return; }
    if ((long)(m.belegt - t_) > 0) v_(V_BELEGT);
    if (r >= 0x10) { v_(V_FENSTER); return; }
    switch (m.fenster << 8 | r) {
    case 0x00A: if ((long)(m.eebis - t_) > 0) { v_(V_EEPROM); return; } m.eecmd = v; if ((v & 0xC0) == 0x80) { m.eedat = (WORD)((v & 63) < 33 ? ee_[v & 63] : 0xFFFF); m.eebis = t_ + 1620; } else v_(V_EEPROM); return;
    case 0x200: case 0x202: case 0x204: m.sta[r] = (BYTE)v; m.sta[r + 1] = (BYTE)(v >> 8); return;
    case 0x206: case 0x208: case 0x20A: m.mask[(r - 6) >> 1] = v; return;
    case 0x304: m.maxpkt = (WORD)(v & 0x1FFC); return; case 0x306: if ((v ^ m.mac) & 0x20) m.neureset = 0; m.mac = v; return;   /* danach RxReset und TxReset, S. 62 */
    case 0x406: m.netd = v; return; case 0x408: mii(v); return; case 0x70C: return;
    }
    v_(V_FENSTER);
}
#define KOSTL 3
#define KOSTS 1
static BYTE m8(WORD r)
{
    zeit(KOSTL); if (!hoert()) return 0xFF;
    if (r == 0x1B) return (BYTE)(m.ntxs ? m.txs[0] : 0);
    if (m.fenster == 6 && r < 10) { BYTE b = m.st[r]; m.st[r] = 0; return b; }
    if (m.fenster == 4 && r == 12) return 0;
    v_(V_FENSTER); return 0;
}
static WORD m16(WORD r) { zeit(KOSTL); return hoert() ? lies16_(r) : 0xFFFF; }
static DWORD m32(WORD r)
{
    zeit(KOSTL); if (!hoert()) return 0xFFFFFFFFUL;
    switch (r) { case 0x20: return m.dma | (m.dnst ? 4 : 0) | (dlakt ? 0x80 : 0) | (m.upcompl ? 8 : 0); case 0x24: return m.dnl; case 0x30: return m.upst | (m.upst_ ? 0x2000 : 0); case 0x38: return m.upl; case 0: if (m.fenster == 3) return m.icfg; }
    v_(V_FENSTER); return 0;
}
static void m8s(WORD r, BYTE v)
{
    WORD k; (void)v; zeit(KOSTS); if (!hoert()) return;
    if (r == 0x1B) { if (m.ntxs) { m.ntxs--; for (k = 0; k < m.ntxs; k++) m.txs[k] = m.txs[k + 1]; } return; }
    v_(V_FENSTER);
}
static void m16s(WORD r, WORD v) { zeit(KOSTS); if (hoert()) schr16_(r, v); motor(); }
static void m32s(WORD r, DWORD v)
{
    zeit(KOSTS); if (!hoert()) return;
    if ((long)(m.belegt - t_) > 0) v_(V_BELEGT);
    switch (r) {
    case 0x20: m.dma = m.dma & 0xC0000000UL | v & 0x00710320UL; return;
    case 0x24: if (v & 7) v_(V_AUSRICHT); if (m.dnl) { v_(V_DNLISTE); return; } m.dnl = v; motor(); return;            /* S. 108 */
    case 0x38: if (v & 7) v_(V_AUSRICHT); if (m.upl && !m.upst_) { v_(V_UPLISTE); return; } m.upl = v; m.geschaut = 0; motor(); return;
    case 0: if (m.fenster == 3) { if ((v ^ m.icfg) & 0x00F00000UL) m.neureset = 0; if ((v ^ m.icfg) & ~0x01F00000UL) v_(V_FENSTER); m.icfg = v; return; }
    }
    v_(V_FENSTER);
}
/* ---- PCI ---- */
#define BASIS 0xE480
#define GORT 0x0050
static WORD pl(WORD o, WORD r) { zeit(20); return o == GORT && fa.da ? cw((WORD)(r & 0xFE)) : 0xFFFF; }
static void ps(WORD o, WORD r, WORD v)
{
    zeit(20); if (o != GORT || !fa.da) return;
    switch (r) {
    case 4: cwe(4, (WORD)(v & 0x157)); break; case 6: break;
    case 0x0C: case 0x0E: case 0x3C: cwe(r, v); break;
    case 0x10: cwe(r, (WORD)(v & 0xFF80 | 1)); break; case 0x12: case 0x14: case 0x16: case 0x30: case 0x32: cwe(r, v); break;
    case 0xE0: if (cfg[0xE0] & 3 && !(v & 3)) { cwe(4, 0); cwe(0x10, 1); cwe(0x12, 0); cwe(0x0C, 0); cwe(0x3C, 0); greset(0); m.belegt = t_ + 8000; phyneu(); }   /* D3 -> D0 vergisst die Einstellung, S. 44, 48 */
        cwe(0xE0, (WORD)(v & 0x0103)); break;
    }
}
static void grund_(void)                          /* Karte wie nach dem Einschalten und dem BIOS */
{
    static const WORD e[33] = { 0x0010, 0x5AAA, 0x0001, 0x9055, 0x2D4F, 0x0036, 0x4D43, 0x6D50, 0x2979, 0, 0x0004, 0x7612, 0x34AB, 0x0010, 0, 0x0020, 0x32A2, 0, 0, 0x0180, 0, 0, 0, 0x10B7, 0x9055, 0x000A };
    WORD k, x = 0;
    memset(&m, 0, sizeof m); memset(&fa, 0, sizeof fa); memset(cfg, 0, sizeof cfg); memset(&sm, 0, sizeof sm); memset(&tb, 0, sizeof tb); memset(verst, 0, sizeof verst);
    memcpy(ee_, e, sizeof e); ee_[0x20] = 0; for (k = 0; k < 32; k++) x ^= ee_[k]; ee_[0x20] = (WORD)((x ^ x >> 8) & 0xFF);
    fa.da = 1; fa.klemmt = 0xFFFF; fa.asic0502 = 1; t_ = 100000000UL; zugriffe = 0; rfn = rfb = txnf = 0; dlakt = 0; txfehler = kaputtbus = dma_verboten = 0; ngesendet = duplexfalsch = rxverworfen = rxueber = 0; nphy = 0;
    cwe(0, 0x10B7); cwe(2, 0x9055); cwe(4, 1); cwe(6, 0x0210); cwe(8, 0x0030); cwe(0x0A, 0x0200); cwe(0x0C, 0x2008); cwe(0x10, BASIS | 1); cwe(0x34, 0xDC); cwe(0x3C, 0x010A); cwe(0xDC, 0x0001); cwe(0xDE, 0x7601);
    phy_.r0 = 0x1000; phy_.r4 = 0x01E1; phy_.partner = 0x41E1; phy_.kabel = 1; phy_.lat = 1; phy_.neg = t_ - 1; iconf(); m.maxpkt = 1514; m.rxthr = m.txthr = 8188;
}
