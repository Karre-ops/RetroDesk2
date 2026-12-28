/* EL90X.H - Chipteil fuer 3Com 3C905B-TX ("Cyclone", PCI 10B7:9055) und gleich zu bedienende Karten, 28.12.2026.
 * Gemeinsam fuer EL90X.DRV (16 Bit, Abfrage) und EL90X.K32 (32 Bit, Interrupt). Der Rufer stellt vorher bereit: BYTE, WORD, DWORD, FERN (Zeigerart),
 * e8/e16/e32(reg), a8/a16/a32(reg, wert) auf die Ports der Karte, WARTE(us), PLIES(ort, reg), PSCHR(ort, reg, wort) auf den PCI-Konfigurationsraum.
 *
 * Quellen: 3Com, "3C90x and 3C90xB NICs Technical Reference", Teil 89-0766-000, August 1998 (im Folgenden REF Seite). Gegengelesen, nichts
 * uebernommen: Linux 3c59x.c (GPL-2.0), FreeBSD if_xl.c (BSD, 4 Klauseln, Bill Paul), iPXE 3c90x.c (BSD, 2 Klauseln, Thomas Miletich).
 * Bis zum Lauf auf einer echten Karte ungeprueft: kein Emulator bildet sie nach (test/el90x.sh prueft gegen ein eigenes Registermodell).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */

/* Register ausserhalb der Fenster */
#define R_BEF   0x0E                              /* schreiben: Befehl << 11 | Wert, lesen: IntStatus, Bits 15..13 Fenster */
#define R_TXST  0x1B
#define R_DMA   0x20                              /* DmaCtrl */
#define R_DNLST 0x24
#define R_UPST  0x30
#define R_ZEIT  0x34                              /* FreeTimer, 3,2 us je Schritt, laeuft alle 210 ms ueber */
#define R_UPLST 0x38
/* Befehle */
#define B_RESET 0x0004                            /* GlobalReset ohne PHY: sonst handelt er die Verbindung sekundenlang neu aus (REF 151, iPXE, Linux) */
#define B_FENST 0x0800
#define B_RXAUS 0x1800
#define B_RXAN  0x2000
#define B_RXNEU 0x2804                            /* RxReset ohne PHY (REF 152, Linux) */
#define B_UPHLT 0x3000
#define B_UPAN  0x3001
#define B_DNHLT 0x3002
#define B_DNAN  0x3003
#define B_TXAN  0x4800
#define B_TXAUS 0x5000
#define B_TXNEU 0x5800
#define B_IRQ   0x6000
#define B_QUIT  0x6800
#define B_INTAN 0x7000
#define B_ANZ   0x7800                            /* welche Bits IntStatus zeigt */
#define B_FILT  0x8000
#define B_RXFRUEH 0x8800                          /* Wert / 4 */
#define B_STAN  0xA800
#define B_STAUS 0xB000
#define ANZEIGE 0x0446                            /* hostError, txComplete, intRequested, upComplete */
#define QUITT   0x0661                            /* was B_QUIT loescht: Latch, rxEarly, intRequested, dnComplete, upComplete */

#define PUFG 1536                                 /* je Empfangspuffer; zugleich Grenze fuer uebergrosse Rahmen */
typedef struct { DWORD naechst, st, adr, len; } ELD;     /* UPD und DPD (Typ 0) mit einem Stueck: gleicher Aufbau (REF 93, 116) */
#define ELPLATZ(n) (16 + 16 * (n) + PUFG + PUFG * (n))   /* DPD, UPDs, Sendepuffer, Empfangspuffer: alles auf 16 Bytes */

static volatile ELD FERN *dpd, FERN *upd; static BYTE FERN *sp, FERN *ep; static DWORD bbus; static WORD nrx, rnr;   /* rnr: naechster UPD */
static BYTE mac[6], verb, voll, kaputt, phy, host, noch, summe, stehts, ohne, angest; static WORD mbit, ort, schritt, haengt, zeit0, zahl0, fehlt;   /* verb: 0 unbekannt, 1 keine Verbindung, 2 da */
static WORD neu, asic, txletzt, rxletzt; static DWORD ntx, nrxg, ftx, frx;   /* Zaehler fuer die Auskunft */

static void bef(WORD c) { a16(R_BEF, c); }
static void fen(WORD n) { bef((WORD)(B_FENST | n)); }
static BYTE fertig(WORD max)                      /* Befehl beendet? hoechstens etwa max * 10 us; eine tote Karte liest sich FFFFh */
{
    WORD k;
    for (k = 0; e16(R_BEF) & 0x1000; k++) { if (k >= max) return 0; if (k > 8) WARTE(10); }
    return 1;
}
static BYTE befw(WORD c, WORD max) { bef(c); return fertig(max); }

/* ---- EEPROM (Fenster 0): 162 us je Wort, belegt-Bit 15 ---- */
static BYTE eeprom(WORD a, WORD *v)
{
    WORD k;
    fen(0);
    for (k = 0; e16(0x0A) & 0x8000; k++) { if (k >= 100) return 0; WARTE(100); }
    a16(0x0A, (WORD)(0x80 | a)); WARTE(170);
    for (k = 0; e16(0x0A) & 0x8000; k++) { if (k >= 100) return 0; WARTE(100); }
    *v = e16(0x0C); return 1;
}

/* ---- PHY (Fenster 4, Register 8: Bit 0 Takt, 1 Daten, 2 Karte sendet). Das Ruecklesen haelt den Takt unter 2,5 MHz ---- */
static void mt(WORD v) { a16(8, v); e16(8); e16(8); a16(8, (WORD)(v | 1)); e16(8); e16(8); }
static void mk(DWORD v, WORD n)
{
    WORD k; fen(4);
    for (k = 0; k < 32; k++) mt(6);
    while (n--) mt((WORD)(v >> n & 1 ? 6 : 4));
}
static WORD ml(WORD r)                            /* FFFFh: niemand antwortet */
{
    WORD k, v = 0, da = 1;
    mk(0x1800UL | 24 << 5 | r, 14);               /* 01 10, Adresse 24, Register */
    for (k = 0; k < 18; k++) {                    /* zwei Takte Wechsel (der zweite 0 = PHY da), dann 16 Bits */
        WORD b;
        a16(8, 0); e16(8); b = (WORD)(e16(8) >> 1 & 1); a16(8, 1); e16(8); e16(8);
        if (k == 1) da = b; if (k > 1) v = (WORD)(v << 1 | b);
    }
    mt(0); a16(8, 0);
    return da ? 0xFFFF : v;
}
static void ms(WORD r, WORD v) { mk(0x50020000UL | (DWORD)24 << 23 | (DWORD)r << 18 | v, 32); mt(0); a16(8, 0); }
static void phyan(void)                           /* steht das Aushandeln? sonst anstossen, nicht darauf warten; hoechstens dreimal je Abriss */
{
    WORD c = ml(0), a;
    phy = (BYTE)(c != 0xFFFF); if (!phy) return;
    a = ml(4); if (((a & 0x1E0) == 0x1E0 && (c & 0x1C00) == 0x1000) || angest >= 3) return;
    angest++; ms(4, 0x01E1); ms(0, 0x1200);
}
/* TxReset setzt auf 40-0476/40-0483 auch den PHY zurueck (REF 153, Bit 2): die Verbindung kann danach zwei Sekunden weg sein, und der 40-0483 faengt mit
 * abgeschaltetem Aushandeln an (REF 187). Bit 2 bleibt trotzdem geloescht: gesetzt liesse es den Sendeteil und TxStatus aus, und Linux, FreeBSD und
 * iPXE setzen es auch nicht. Dafuer sieht leitung() ohne Verbindung bei jedem achten Mal nach dem PHY. */
static BYTE leitung(void)                         /* Verbindung ansehen; 1 = Vollduplex hat sich geaendert */
{
    WORD s, a; BYTE v;
    s = phy ? ml(1) : 0xFFFF; if (!(s & 4)) s = ml(1);   /* ein Abriss bleibt bis zum Lesen stehen */
    if (s == 0xFFFF || !(s & 4)) { verb = (BYTE)(s != 0xFFFF); if (++ohne >= 8) { ohne = 0; phyan(); } return 0; }
    verb = 2; ohne = angest = 0; if (!(s & 0x20)) return 0;   /* Aushandeln laeuft noch */
    a = (WORD)(ml(4) & ml(5) & 0x1E0);
    if (!a && !(ml(1) & 4)) return 0;             /* eben abgerissen: beim naechsten Mal */
    mbit = (WORD)(a & 0x180 ? 100 : a ? 10 : 0);  /* 0: Gegenstelle handelt nicht aus und der PHY nennt nichts: halb duplex (IEEE 802.3, Linux) */
    v = (BYTE)(a & 0x100 || (a & 0xC0) == 0x40);   /* REF 63: 100 voll, 100 halb, 10 voll, 10 halb */
    if (v == voll) return 0;
    voll = v; return 1;
}

/* ---- PCI: aus dem Schlaf holen (dabei vergisst die Karte ihre Einstellung, REF 44, 48), nur die Ports an. Den Bus bekommt sie erst nach
 * dem Ruecksetzen: nach einem Warmstart kann sie noch Pufferadressen des vorigen Systems haben ---- */
static void strom(void)
{
    static const BYTE r[8] = { 0x10, 0x12, 0x14, 0x16, 0x30, 0x32, 0x0C, 0x3C }; static WORD w[8]; WORD p, k, c;
    if (PLIES(ort, 6) & 0x10) {
        p = (WORD)(PLIES(ort, 0x34) & 0xFC);
        for (k = 0; k < 16 && p >= 0x40; k++) { c = PLIES(ort, p); if ((c & 0xFF) == 1) break; p = (WORD)(c >> 8 & 0xFC); }
        if (k < 16 && p >= 0x40 && PLIES(ort, p + 4) & 3) {
            c = PLIES(ort, 4); for (k = 0; k < 8; k++) w[k] = PLIES(ort, r[k]);
            PSCHR(ort, p + 4, 0x8000); WARTE(20000);
            for (k = 0; k < 8; k++) PSCHR(ort, r[k], w[k]);
            PSCHR(ort, 4, c);
        }
    }
    c = PLIES(ort, 0x0C); if (c >> 8 < 32) PSCHR(ort, 0x0C, (WORD)(c & 0xFF | 0x4000));
    PSCHR(ort, 4, (WORD)(PLIES(ort, 4) & ~4 | 1));
}
static void busan(void) { PSCHR(ort, 4, (WORD)(PLIES(ort, 4) | 5)); }

/* ---- Karte zuruecksetzen und kennenlernen. schritt sagt, woran es lag: 3 antwortet nicht, 4 Ruecksetzen haengt, 5 EEPROM, 6 keine Adresse ---- */
static BYTE karte(void)
{
    static WORD ee[33]; WORD k, x = 0; DWORD c;
    schritt = 3; if (e16(R_BEF) == 0xFFFF) return 0;
    bef(B_INTAN); bef(B_ANZ);
    schritt = 4; if (!befw(B_RESET, 2000)) return 0;
    WARTE(5000);
    schritt = 3; fen(5); if (e16(R_BEF) >> 13 != 5) return 0; fen(2); if (e16(R_BEF) >> 13 != 2) return 0;
    schritt = 5; for (k = 0; k < 33; k++) { if (!eeprom(k, &ee[k])) return 0; x ^= ee[k]; }
    summe = (BYTE)!((x ^ x >> 8) & 0xFF);         /* falsche Pruefsumme nur melden: die 905C zaehlt anders */
    schritt = 6; for (k = 0; k < 3; k++) { mac[2 * k] = (BYTE)(ee[10 + k] >> 8); mac[2 * k + 1] = (BYTE)ee[10 + k]; }   /* OEM-Adresse, hohes Byte zuerst (REF 80, 83) */
    for (k = 0; k < 6 && !mac[k]; k++) ;
    if (k == 6 || mac[0] & 1) return 0;           /* leer, oder FF: Gruppenadresse */
    fen(7); e16(0x0C); a16(0x0C, 0);              /* kein Wecken ueber das Netz (FreeBSD, REF 48) */
    fen(3); c = e32(0); a32(0, c & ~0x00F00000UL | 0x00800000UL);   /* xcvrSelect 8 = eingebautes Aushandeln; die uebrigen Bits gehoeren dem Speicher */
    fen(4); asic = (WORD)(e16(6) >> 1 & 0x1F);
    ohne = angest = 0; phyan(); schritt = 0; return 1;
}
static void anhalten(void)                        /* nichts mehr empfangen, senden, in den Speicher schreiben */
{
    WORD k;
    bef(B_INTAN); bef(B_ANZ); bef(B_STAUS); bef(B_RXAUS); bef(B_TXAUS); befw(B_UPHLT, 200); befw(B_DNHLT, 200);
    for (k = 0; k < 100 && e32(R_DMA) & 0x80; k++) WARTE(10);
}
/* Beide Richtungen von vorn, auch nach Aenderung von Vollduplex (REF 62: danach RxReset und TxReset) */
static BYTE einrichten(void)
{
    WORD k; DWORD b = bbus + 16 + 16 * nrx + PUFG;
    anhalten();
    fen(3); a16(6, (WORD)(voll ? 0x20 : 0));
    if (!befw(B_TXNEU, 2000) || !befw(B_RXNEU, 20000)) { kaputt = 1; schritt = 4; return 0; }   /* die 905CX braucht fuer RxReset bis 100 ms (FreeBSD) */
    fen(3); a16(4, PUFG);                         /* erst nach RxReset, das 1514 laedt (REF 122) */
    fen(2); for (k = 0; k < 6; k += 2) { a16(k, (WORD)(mac[k] | mac[k + 1] << 8)); a16(k + 6, 0); }
    fen(6); for (k = 0; k < 10; k++) e8(k); e16(10); e16(12);
    fen(4); e8(12); a16(6, 0x0040);               /* Zaehler geloescht, obere Bits der Bytezaehler */
    for (k = 0; k < nrx; k++) {
        upd[k].naechst = bbus + 16 + 16 * (k + 1 == nrx ? 0 : k + 1);
        upd[k].adr = b + (DWORD)PUFG * k; upd[k].len = 0x80000000UL | PUFG; upd[k].st = 0;
    }
    rnr = 0; haengt = 0; noch = 0; stehts = 0;
    if (!befw(B_UPHLT, 200)) { kaputt = 1; schritt = 4; return 0; }
    a32(R_UPLST, bbus + 16); bef(B_UPAN); bef(B_DNAN);
    a32(R_DMA, 0x00100020UL); bef(B_RXFRUEH | PUFG >> 2);   /* erst ganze Rahmen in den Speicher: sonst kann der 40-0502 haengen (REF 224); kein MWI (REF 87) */
    bef(B_FILT | 5); bef(B_QUIT | QUITT); bef(B_ANZ | ANZEIGE); bef(B_STAN);
    bef(B_TXAN); bef(B_RXAN); fen(4);
    zeit0 = e16(R_ZEIT); kaputt = 0; return 1;
}
static BYTE neustart(void)                        /* nach einem Fehler auf dem PCI-Bus: nur GlobalReset hilft (REF 106) */
{
    neu++; if (host < 255) host++;
    if (host > 8 || !karte()) { kaputt = 1; bef(B_INTAN); bef(B_ANZ); return 0; }
    leitung(); return einrichten();
}
static void halt(void) { anhalten(); befw(B_RESET, 2000); PSCHR(ort, 4, (WORD)(PLIES(ort, 4) & ~4)); }   /* zuletzt der Karte den Bus nehmen: gilt auch, wenn sie auf nichts mehr hoert */

/* ---- Senden: ein Auftrag zur Zeit, die Karte haelt 2 KB. Rahmen kuerzer als 60 Bytes fuellt der Rufer auf ---- */
static void txneu(BYTE wieder)                    /* nach Unterlauf und Dauersenden (REF 103) */
{
    WORD k;
    befw(B_DNHLT, 200);
    for (k = 0; k < 100 && e32(R_DMA) & 0x80; k++) WARTE(10);
    fen(4); for (k = 0; k < 200 && e16(0x0A) & 0x1000; k++) WARTE(10);
    if (!befw(B_TXNEU, 2000)) { kaputt = 1; schritt = 4; return; }
    bef(B_TXAN); haengt = 0;
    if (wieder && dpd->naechst == 0 && dpd->len) { dpd->st = 0x10000000UL; a32(R_DNLST, bbus); }
    bef(B_DNAN);
}
static void txstand(void)                         /* Fehler beim Senden: abholen, Sender wieder an */
{
    WORD k; BYTE s;
    for (k = 0; k < 32 && (s = e8(R_TXST)) & 0x80 && s != 0xFF; k++) {
        a8(R_TXST, 0); if (s & 0x3E) { ftx++; txletzt = s; }
        if (s & 0x30) { txneu((BYTE)(s & 0x10 && !noch)); noch = 1; } else bef(B_TXAN);
    }
}
static BYTE txfrei(void)                          /* 1 = Sendepuffer frei; wartet hoechstens etwa 2 ms */
{
    WORD k, m = (WORD)(verb == 1 ? 5 : 200);
    if (kaputt) { if (++haengt & 63 || (host = 0, !neustart())) return 0; }
    txstand();
    for (k = 0; k < m && e32(R_DNLST); k++) WARTE(10);
    if (k < m) { haengt = 0; return 1; }
    if (++haengt >= 20) {                         /* geht gar nichts mehr hinaus: Sender neu, TCP wiederholt. Fehlt nur die Verbindung, braeche TxReset das Aushandeln wieder ab */
        haengt = 0; if (leitung()) einrichten(); else if (verb != 1) { neu++; txneu(0); }
    }
    return 0;
}
static void txlos(WORD n) { dpd->naechst = 0; dpd->st = 0x10000000UL; dpd->adr = bbus + 16 + 16 * nrx; dpd->len = 0x80000000UL | n; noch = 0; a32(R_DNLST, bbus); ntx++; }

/* ---- Empfang: Ring aus nrx Puffern ---- */
static void rxfrei(void)                          /* Puffer zurueck an die Karte. Erst das obere Wort: Bit 28 darf nie mit geloeschtem Fertig-Bit zusammentreffen (REF 118) */
{
    volatile WORD FERN *s = (volatile WORD FERN *)&upd[rnr].st;
    s[1] = 0; s[0] = 0; if (++rnr == nrx) rnr = 0;
    bef(B_UPAN);                                  /* steht sie am vollen Ring, geht es weiter (REF 120) */
}
static WORD rxda(void)                            /* Laenge des naechsten brauchbaren Rahmens in rxpuf(), 0 = keiner */
{
    WORD w, s;
    for (w = 0; w < nrx; w++) {
        s = *(volatile WORD FERN *)&upd[rnr].st; if (!(s & 0x8000)) return 0;
        stehts = 0;
        if (!(s & 0x4000) && (s & 0x1FFF) >= 14 && (s & 0x1FFF) <= 1514) { nrxg++; host = 0; return (WORD)(s & 0x1FFF); }
        frx++; rxletzt = ((volatile WORD FERN *)&upd[rnr].st)[1]; rxfrei();
    }
    return 0;
}
#define rxpuf() (ep + PUFG * rnr)
/* Karte steht oder ist schon weiter, obwohl der naechste Puffer frei ist: Stelle suchen, sonst neu. UpStatus soll man nach REF 131 nur im UpStall lesen,
 * dort ist upStalled aber immer 1 (REF 129) und sagt nichts mehr. Ohne Halt liest es auch FreeBSD; hier handelt erst der zweite Treffer nach UpUnStall */
static void rxsteht(void)
{
    WORD k, i; BYTE st; DWORD p = e32(R_UPLST);   /* erst der Zeiger, dann der Puffer: kommt dazwischen ein Rahmen an, ist der Puffer fertig */
    st = (BYTE)(!p || e32(R_UPST) & 0x2000);
    if (*(volatile WORD FERN *)&upd[rnr].st & 0x8000 || (!st && p == bbus + 16 + 16 * rnr)) { stehts = 0; return; }
    if (++stehts < 2) { bef(B_UPAN); return; }
    stehts = 0;
    for (k = 1; k < nrx; k++) { i = (WORD)((rnr + k) % nrx); if (*(volatile WORD FERN *)&upd[i].st & 0x8000) { neu++; rnr = i; return; } }
    if (st) { neu++; einrichten(); }
}
static void pflege(void)                          /* bei jeder Abfrage; das Seltene etwa fuenfmal je Sekunde */
{
    WORD s, t;
    if (kaputt) return;
    s = e16(R_BEF); if (s == 0xFFFF) { if (++fehlt > 1000) { kaputt = 1; schritt = 3; } return; }
    fehlt = 0;
    if (s & 2) { neustart(); return; }
    if (s & 4) txstand();
    t = e16(R_ZEIT); if (t >= zeit0 && ++zahl0 < 8192) { zeit0 = t; return; }
    zeit0 = t; zahl0 = 0;
    if (leitung()) einrichten(); else rxsteht();
}
