/* RDCD.C - RDCD.COM: CD-ROM-Laufwerke (ATAPI an IDE) unter DOS und RD2, ISO 9660 nur lesen (docs/CDROM.md, 22.12.2026).
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Ein Programm statt Treiber plus MSCDEX: findet das Laufwerk, haengt sich als Netzlaufwerk in DOS ein (INT 2Fh AH=11h) und beantwortet
 * die wichtigsten MSCDEX-Anfragen (AH=15h). Laden mit INSTALL=C:\RD2\RDCD.COM in CONFIG.SYS, Aufruf ohne Wirkung, wenn kein Laufwerk da ist.
 * Schalter: /L:x Laufwerksbuchstabe, /U entfernen. Ab 286 (IDE mit 16 Bit), DOS 4 oder neuer.
 * Aufbau der DOS-Bereiche (SDA, CDS, SFT) nach Ralf Browns Interrupt-Liste; ATAPI nach SFF-8020i, ISO 9660 nach ECMA-119. */
#include <i86.h>
#include <dos.h>
#include <conio.h>
#include <string.h>
#pragma intrinsic(inp, outp, inpw, outpw, _fmemcpy, _fmemset)
typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned long DWORD;
#define FAR __far
#define TAKT (*(volatile WORD FAR *)MK_FP(0x40, 0x6C))

#pragma pack(1)
typedef struct { WORD es, ds, di, si, bp, bx, dx, cx, ax, ip, cs, fl; } REGS_;
typedef struct { char pfad[67]; WORD fl; void FAR *dpb; WORD w1, w2, w3, wurzel; BYTE net; void FAR *ifs; WORD w4; } CDS;   /* DOS 4+: 88 Bytes */
typedef struct { WORD n, modus; BYTE attr; WORD fl; void FAR *dcb; WORD start, zeit, datum; DWORD gr, pos; WORD rel; DWORD lba; BYTE nr; char name[11]; } SFT;
typedef struct { BYTE lw; char muster[11]; BYTE attr; WORD sek, lbal; BYTE lbah, cd; WORD off; } SDB;   /* Suchstand, 21 Bytes; ab sek von uns belegt; cd: cdnr */
typedef struct { char name[11]; BYTE attr, frei[10]; WORD zeit, datum, start; DWORD gr; } EINTRAG;   /* wie ein FAT-Verzeichniseintrag */
#pragma pack()

/* ---- ATAPI ------------------------------------------------------------------------------------------------------ */
static WORD io, st; static BYTE sl, lw;            /* Ports, 0 oder 10h (Slave), Laufwerk 0 = A: */
static BYTE sinn[18]; static BYTE neu, gew;        /* letzte Fehlerangaben; neu: CD gewechselt; gew: fuer MSCDEX-Frage 9 */
void insw_(WORD port, void FAR *z, WORD n);
#pragma aux insw_ = ".186" "cld" "rep insw" parm [dx] [es di] [cx] modify [di cx];
void outsw_(WORD port, void *q, WORD n);
#pragma aux outsw_ = ".186" "cld" "rep outsw" parm [dx] [si] [cx] modify [si cx];
static WORD zeit; static BYTE haengt;              /* in warten() verstrichene Takte; Laufwerk blieb nach einem Zeitfehler belegt */
static void kurz(void) { inp(st); inp(st); inp(st); inp(st); }   /* 400 ns */
static BYTE warten(BYTE maske, BYTE soll, WORD takte)   /* bis Status & maske == soll; 0 = ok, 1 = Zeit um */
{
    WORD t = TAKT, n = 0; DWORD z = 0;             /* Wechsel zaehlen: um Mitternacht faengt der BIOS-Takt bei 0 an */
    for (;;) {
        if ((inp(st) & maske) == soll) return 0;
        if (TAKT != t || ++z == 0x40000UL) { t = TAKT; z = 0; zeit++; if (++n > takte) return 1; }   /* steht er (Aufruf in einem Interrupt), zaehlen die Abfragen */
    }
}
#define PAUSE(n) warten(0, 1, n)                   /* n bis n + 1 Takte */
static BYTE ruecksetzen(void)                      /* ATAPI-Ruecksetzen: nur unser Laufwerk, nicht die Festplatte am selben Kabel. 0 = frei */
{
    outp(io + 6, 0xA0 | sl); kurz(); outp(io + 7, 8); kurz();
    return haengt = warten(0x80, 0, 90);
}
/* Paketbefehl; Daten nach z (hoechstens n Bytes). 0 = ok, 1 = Fehler (Sense abfragen), 2 = keine Antwort. Ohne IRQ (nIEN), danach wieder an:
   an derselben Leitung haengt oft die Festplatte, deren BIOS den Interrupt braucht */
static DWORD da;                                   /* wirklich uebertragene Bytes */
static BYTE paket(BYTE *cdb, void FAR *z, DWORD n, WORD takte)
{
    WORD k, w; BYTE s, r = 2, ueber = 0; BYTE FAR *p = z;
    da = 0;
    if (haengt && ruecksetzen()) return 2;
    if (warten(0x80, 0, 36)) return 2;
    outp(io + 6, 0xA0 | sl); kurz();
    outp(st, 0x0A);
    if (warten(0x88, 0, 36)) goto aus;
    outp(io + 1, 0); outp(io + 4, 0); outp(io + 5, 8); outp(io + 7, 0xA0); kurz();   /* 2048 Bytes je Block */
    if (warten(0x80, 0, 36) || !(inp(st) & 8)) goto aus;
    outsw_(io, cdb, 6); kurz();
    for (;;) {
        if (warten(0x80, 0, takte)) goto aus;
        s = (BYTE)inp(io + 7);
        if (!(s & 8)) { r = (BYTE)(s & 1); break; }
        k = inp(io + 4) | (WORD)inp(io + 5) << 8;
        if (!k || (da >= n && ++ueber > 32)) goto aus;   /* unsinnig: ohne Bytes oder ohne Ende */
        if (!(inp(io + 2) & 2)) { outsw_(io, (void *)FP_OFF(p), (k + 1) >> 1); p += k; da += k; }   /* zum Laufwerk (nur aus dem eigenen Segment) */
        else if (!(k & 1) && da + k <= n) { insw_(io, p, k >> 1); p = (BYTE FAR *)MK_FP(FP_SEG(p) + (k >> 4), FP_OFF(p) + (k & 15)); da += k; }
        else while (k) {                           /* byteweise: ungerade Zahl oder mehr als verlangt */
            w = inpw(io); if (da < n) { *p++ = (BYTE)w; da++; }
            if (--k) { k--; if (da < n) { *p++ = (BYTE)(w >> 8); da++; } }
        }
        kurz();
    }
aus:
    if (r == 2) ruecksetzen();                     /* sonst bleiben Laufwerk und Anschluss belegt */
    outp(st, 0x08);
    return r;
}
static BYTE cb[12];                                /* Paket, das senden() schickt */
static BYTE senden(void FAR *z, DWORD n, WORD takte)   /* cb schicken, bei Fehler Sense holen */
{
    static BYTE c[12]; BYTE r = paket(cb, z, n, takte); DWORD d = da;
    memset(sinn, 0, sizeof sinn);
    if (r != 1) return r;
    memset(c, 0, 12); c[0] = 3; c[4] = 18; paket(c, sinn, 18, 36); da = d;
    return 1;
}
static BYTE befehl(BYTE op, DWORD lba, WORD anz, void FAR *z, DWORD n, WORD takte)   /* 10-Byte-Befehle */
{
    memset(cb, 0, 12); cb[0] = op;
    cb[2] = (BYTE)(lba >> 24); cb[3] = (BYTE)(lba >> 16); cb[4] = (BYTE)(lba >> 8); cb[5] = (BYTE)lba; cb[7] = (BYTE)(anz >> 8); cb[8] = (BYTE)anz;
    return senden(z, n, takte);
}
static BYTE bereit(void)                           /* 0 = CD da; wartet auf das Anlaufen (gut 15 s), meldet Wechsel in neu */
{
    BYTE r, leer = 0;
    for (zeit = 0; zeit <= 280; ) {
        if (!(r = befehl(0, 0, 0, 0, 0, 90))) return 0;
        if (r == 2) break;                               /* keine Antwort */
        if ((sinn[2] & 15) == 6) { neu = gew = 1; zeit++; continue; }   /* gewechselt oder zurueckgesetzt */
        if ((sinn[2] & 15) == 2 && sinn[12] == 0x3A) {   /* keine CD: kurz nach dem Einlegen melden manche Laufwerke das noch einmal */
            neu = gew = 1; if (++leer == 4) return 1;
            PAUSE(2); continue;
        }
        PAUSE(0);
    }
    if (r == 2) neu = gew = 1;
    return 1;
}
static BYTE lesen(DWORD lba, WORD n, void FAR *z)  /* n Sektoren zu 2048; 0 = ok */
{
    BYTE i, r, stumm = 0;
    for (i = 0; i < 4; i++) {
        if (!(r = befehl(0x28, lba, n, z, (DWORD)n << 11, 280)) && da == (DWORD)n << 11) return 0;
        if (r == 2 && stumm++) return 1;           /* zweimal keine Antwort: nicht noch laenger warten */
        if ((sinn[2] & 15) == 6 || (sinn[2] & 15) == 2) { if (bereit()) return 1; if (neu) return 1; }
    }
    return 1;
}
#define NP 3
static BYTE puf[NP][2048];                         /* Sektorpuffer; suche() nimmt den ersten fuer die Angaben des Laufwerks */
static BYTE suche(void)                            /* erstes ATAPI-CD-Laufwerk; IDENTIFY PACKET DEVICE stoert Festplatten nicht */
{
    static const WORD p[4][2] = { { 0x1F0, 0x3F6 }, { 0x170, 0x376 }, { 0x1E8, 0x3EE }, { 0x168, 0x36E } }; WORD *id = (WORD *)puf[0]; BYTE i, k, alt, m, ok = 0;
    for (i = 0; i < 4 && !ok; i++) for (k = 0; k < 2 && !ok; k++) {
        io = p[i][0]; st = p[i][1]; sl = (BYTE)(k << 4);
        if (inp(io + 7) == 0xFF) continue;         /* niemand an diesen Ports */
        if (i > 1 && ((inp(io + 7) ^ inp(st)) & 0xFD)) continue;   /* 3. und 4. Anschluss: beide Statusregister gleich, sonst ist es eine andere Karte */
        if (warten(0x80, 0, 36)) continue;
        if (i > 1) {                               /* merkt sich die Laufwerkswahl nicht: kein IDE */
            alt = (BYTE)inp(io + 6); outp(io + 6, 0xB0 ^ sl); kurz(); m = (BYTE)inp(io + 6); outp(io + 6, 0xA0 | sl); kurz();
            if (!((m ^ inp(io + 6)) & 0x10)) { outp(io + 6, alt); continue; }
        }
        outp(io + 6, 0xA0 | sl); kurz();
        if (inp(st) != 0xFF && !warten(0x80, 0, 9)) {
            outp(st, 0x0A); outp(io + 7, 0xA1); kurz();
            if (inp(st) && !warten(0x80, 0, 9) && (inp(st) & 9) == 8) {
                insw_(io, id, 256); ok = (BYTE)((id[0] & 0xDF00) == 0x8500);   /* Paketgeraet, Art 5 = CD-ROM */
            }
            inp(io + 7); outp(st, 0x08);
        }
        if (!ok) { outp(io + 6, 0xA0); kurz(); }   /* Festplatte wieder vorwaehlen */
    }
    return ok;
}

/* ---- Sektorpuffer und ISO 9660 ------------------------------------------------------------------------------------- */
static DWORD pl[NP]; static WORD alter[NP], uhr;
static DWORD wlba, wgr, vol; static char label_[11]; static BYTE gut;   /* Wurzel, Groesse der CD in Sektoren; gut: CD gelesen */
static WORD cdnr;                                  /* Pruefsumme der CD, steht in jeder offenen Datei */
static BYTE *sektor(DWORD lba)                     /* 0 = Lesefehler */
{
    BYTE i, k = 0;
    if (lba == 0xFFFFFFFFUL) return 0;             /* so sind leere Puffer gekennzeichnet */
    for (i = 0; i < NP; i++) { if (pl[i] == lba) { alter[i] = ++uhr; return puf[i]; } if (alter[i] < alter[k]) k = i; }
    pl[k] = 0xFFFFFFFFUL;
    if (lesen(lba, 1, puf[k])) return 0;
    pl[k] = lba; alter[k] = ++uhr; return puf[k];
}
static BYTE toc(BYTE t); static BYTE tb[12];
static DWORD summe(const BYTE *p, DWORD k) { WORD i; for (i = 0; i < 2048; i++) k = (k << 5 | k >> 27) ^ p[i]; return k; }
static BYTE pvd(void)                              /* Beschreibung der CD lesen; 0 = ok, sonst DOS-Fehler */
{
    BYTE *p, i; DWORD k, pt;
    for (i = 0; i < NP; i++) pl[i] = 0xFFFFFFFFUL;
    for (i = 16; i < 32; i++) {
        if (!(p = sektor(i))) return 30;
        if (memcmp(p + 1, "CD001", 5) || p[0] == 255) return 13;   /* keine Daten-CD */
        if (p[0] == 1) break;
    }
    if (i == 32) return 13;
    vol = *(DWORD *)(p + 80); wlba = *(DWORD *)(p + 158); wgr = *(DWORD *)(p + 166); pt = *(DWORD *)(p + 140); memcpy(label_, p + 40, 11);
    for (i = 0; i < 11; i++) if (label_[i] < ' ') label_[i] = ' ';
    /* dieselbe CD wieder eingelegt? Verglichen werden Beschreibung (Name, Zeiten, Groesse), Hauptverzeichnis, Liste aller Ordner, Titelzahl und Ende der CD */
    k = summe(p, 0); if ((p = sektor(wlba)) != 0) k = summe(p, k); if ((p = sektor(pt)) != 0) k = summe(p, k);
    if (!toc(0xAA)) k = (k << 5 | k >> 27) + *(DWORD *)(tb + 8) + *(WORD *)(tb + 2);
    cdnr = (WORD)(k >> 16) ^ (WORD)k;
    return 0;
}
static BYTE medium(void)                           /* CD bereit und bekannt; sonst DOS-Fehler */
{
    BYTE k, e = 21;
    for (k = 0; k < 5; k++) {                      /* ein Wechsel meldet sich oft mehrmals (Einlegen, neue CD): von vorn */
        if (bereit()) { gut = 0; return 21; }      /* nicht bereit */
        if (gut && !neu) return 0;
        neu = gut = 0;
        if (!(e = pvd()) && !neu) { gut = 1; return 0; }
        if (!neu) return e;
    }
    return e;
}
/* ISO-Name -> 11 Zeichen wie im FAT-Verzeichnis; ";1" weg, laengere Namen gekuerzt */
static void name11(const BYTE *q, BYTE n, char *z)
{
    BYTE i, k = 0; memset(z, ' ', 11);
    for (i = 0; i < n && q[i] != ';'; i++) {
        BYTE c = q[i]; if (c >= 'a' && c <= 'z') c -= 32;
        if (c == '.') { k = 8; continue; }
        if (k == 8 && !memchr(q, '.', i)) continue;   /* Name voll, Punkt kommt noch */
        if (k < 11) z[k++] = c;
    }
}
typedef struct { DWORD lba, gr; BYTE attr; WORD zeit, datum; char name[11]; } FUND;
static FUND fu;
static const BYTE *satzp;                          /* zuletzt gelesener Satz (150Fh) */
static void satz(const BYTE *p)                    /* Verzeichnissatz -> fu */
{
    satzp = p;
    fu.lba = *(DWORD *)(p + 2) + p[1]; fu.gr = *(DWORD *)(p + 10); fu.attr = (BYTE)(1 | ((p[25] & 2) ? 0x10 : 0) | ((p[25] & 1) ? 2 : 0));
    fu.datum = p[18] < 80 ? 0x21 : (WORD)(p[18] - 80) << 9 | (WORD)p[19] << 5 | p[20]; fu.zeit = (WORD)p[21] << 11 | (WORD)p[22] << 5 | p[23] >> 1;
    if (p[32] == 1 && p[33] < 2) { memset(fu.name, ' ', 11); fu.name[0] = '.'; if (p[33]) fu.name[1] = '.'; }
    else name11(p + 33, p[32], fu.name);
}
/* naechster Satz ab sek/off im Verzeichnis lba (Laenge gr); 0 = fu gefuellt, 18 = Ende, 30 = Lesefehler oder beschaedigter Satz */
static BYTE weiter(DWORD lba, DWORD gr, WORD FAR *sek, WORD FAR *off)
{
    BYTE *p;
    for (;;) {
        if ((DWORD)*sek << 11 >= gr || *sek == 0xFFFF) return 18;
        if (!(p = sektor(lba + *sek))) return 30;
        if (!*off && !p[0]) return 18;             /* jeder Sektor beginnt mit einem Satz: die Laenge des Verzeichnisses stimmt nicht */
        if (*off > 2014 || !p[*off]) { ++*sek; *off = 0; continue; }   /* Saetze gehen nie ueber Sektorgrenzen */
        p += *off; if (p[0] < 34 || !p[32] || p[32] > p[0] - 33 || *off + p[0] > 2048) return 30;
        *off += p[0];
        if (p[25] & 4) continue;                   /* zugehoerige Datei (Apple) */
        satz(p); return 0;
    }
}
static BYTE passt(const char FAR *m, const char *n) { BYTE i; for (i = 0; i < 11; i++) if (m[i] != '?' && m[i] != n[i]) return 0; return 1; }
/* Pfad "X:\A\B" aufloesen -> fu; eltern = 1: nur bis zum Verzeichnis davor. 0 = ok, sonst DOS-Fehler */
static BYTE aufloesen(const char FAR *q, BYTE eltern)
{
    static char t[11]; static BYTE s[13]; WORD sek, off; BYTE k, e; const char FAR *l = 0, FAR *r;
    if ((e = medium()) != 0) return e;
    if (q[1] == ':') q += 2;
    for (r = q; *r; r++) if (*r == '\\') l = r;
    fu.lba = wlba; fu.gr = wgr; fu.attr = 0x10; fu.zeit = 0; fu.datum = 0x21; memset(fu.name, ' ', 11);
    while (*q == '\\' && q[1]) {
        if (eltern && q == l) break;
        if (!(fu.attr & 0x10)) return 3;
        for (q++, k = 0; *q && *q != '\\'; q++) if (k < 13) s[k++] = *q;
        name11(s, k, t); { DWORD a = fu.lba, g = fu.gr; sek = off = 0;
        while (!(e = weiter(a, g, &sek, &off))) if (fu.name[0] != '.' && !memcmp(fu.name, t, 11)) break; }
        if (e) return e == 18 ? (*q ? 3 : 2) : e;
    }
    return 0;
}

/* ---- DOS: Netzlaufwerk ------------------------------------------------------------------------------------------------ */
static BYTE FAR *sda; static CDS FAR *cds;
#define DTA   (*(BYTE FAR * FAR *)(sda + 0x0C))
#define FN1   ((char FAR *)(sda + 0x9E))
#define SUCH  ((SDB FAR *)(sda + 0x19E))
#define GEFU  ((EINTRAG FAR *)(sda + 0x1B3))
#define MUSTER ((char FAR *)(sda + 0x22B))
#define SATTR (*(sda + 0x24D))
#define OMODE (*(sda + 0x24E))
static void sftauf(SFT FAR *f)
{
    f->modus = (f->modus & 0x8000) | (OMODE & 0x70); f->attr = fu.attr; f->fl = 0x8040 | lw; f->dcb = 0; f->start = cdnr; f->zeit = fu.zeit; f->datum = fu.datum;
    f->gr = fu.gr; f->pos = 0; f->rel = 0; f->lba = fu.lba; f->nr = 0; _fmemcpy(f->name, fu.name, 11);
}
static BYTE oeffnen(SFT FAR *f, BYTE modus)
{
    BYTE e = aufloesen(FN1, 0);
    if (e) return e;
    if ((fu.attr & 0x10) || (modus & 3) == 1 || (modus & 3) == 2) return 5;   /* Verzeichnis, Schreiben */
    sftauf(f); return 0;
}
static BYTE lies(SFT FAR *f, WORD FAR *cx)         /* 1108: CX Bytes ab f->pos in die DTA */
{
    WORD rest = *cx, n, o; BYTE FAR *z = DTA, *p, e, k = 0; DWORD lba;
    *cx = 0;
    if (f->pos >= f->gr) return 0;
    if (rest > f->gr - f->pos) rest = (WORD)(f->gr - f->pos);
    while (rest) {
        if ((!*cx || neu) && medium()) return 21;
        if (f->start != cdnr) return 34;           /* andere CD eingelegt */
        lba = f->lba + (f->pos >> 11); o = (WORD)f->pos & 2047;
        if (!o && rest >= 2048) {                  /* ganze Sektoren gleich ans Ziel, am Stueck */
            n = rest >> 11; e = lesen(lba, n, z); n <<= 11;
        } else {
            n = 2048 - o; if (n > rest) n = rest;
            if (!(e = (BYTE)!(p = sektor(lba)))) _fmemcpy(z, p + o, n);
        }
        if (e) { if (neu && k++ < 4) continue; return 30; }   /* Wechsel gemeldet: CD vergleichen, dann noch einmal */
        z = (BYTE FAR *)MK_FP(FP_SEG(z) + (n >> 4), FP_OFF(z) + (n & 15)); f->pos += n; *cx += n; rest -= n;
    }
    return 0;
}
static BYTE suchen(void)                           /* ab dem Stand in SUCH; fuellt GEFU */
{
    SDB FAR *s = SUCH; EINTRAG FAR *g = GEFU; DWORD a = s->lbal | (DWORD)s->lbah << 16, gr; BYTE *p, e;
    if ((s->attr & 8) && s->sek == 0xFFFF) return 18;
    if (s->cd != (BYTE)cdnr) return 34;            /* andere CD eingelegt */
    if (!(p = sektor(a))) return 30;
    gr = *(DWORD *)(p + 10);                       /* erster Satz ist "." mit der Laenge des Verzeichnisses */
    while (!(e = weiter(a, gr, &s->sek, &s->off))) {
        if (a == wlba && fu.name[0] == '.') continue;
        if ((fu.attr & 0x16 & ~s->attr) || !passt(s->muster, fu.name)) continue;
        _fmemset(g, 0, sizeof *g); _fmemcpy(g->name, fu.name, 11); g->attr = fu.attr; g->zeit = fu.zeit; g->datum = fu.datum; g->gr = (fu.attr & 0x10) ? 0 : fu.gr;
        return 0;
    }
    return e;
}
static BYTE erste(void)
{
    SDB FAR *s = SUCH; EINTRAG FAR *g = GEFU; BYTE e = aufloesen(FN1, 1);
    if (e) return e;
    if (!(fu.attr & 0x10)) return 3;
    if (fu.lba >> 24) return 30;                   /* ueber 32 GB: beschaedigt */
    s->lw = (BYTE)(0x80 | lw); _fmemcpy(s->muster, MUSTER, 11); s->attr = SATTR; s->lbal = (WORD)fu.lba; s->lbah = (BYTE)(fu.lba >> 16); s->cd = (BYTE)cdnr; s->sek = s->off = 0;
    if (SATTR == 8) {                              /* nur der Name der CD */
        _fmemset(g, 0, sizeof *g); _fmemcpy(g->name, label_, 11); g->attr = 8; s->sek = 0xFFFF;
        return (BYTE)(label_[0] == ' ' ? 18 : 0);
    }
    return (e = suchen()) == 18 ? 18 : e;
}
static BYTE meins(REGS_ FAR *r, BYTE f)            /* betrifft der Aufruf unser Laufwerk? */
{
    switch (f) {
    case 0x06: case 0x07: case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x21: { SFT FAR *s = (SFT FAR *)MK_FP(r->es, r->di); return (BYTE)((s->fl & 0x803F) == (0x8000 | lw)); }
    case 0x0C: return (BYTE)(*(char FAR *)MK_FP(r->es, r->di) == 'A' + lw);
    case 0x1C: return (BYTE)(*(BYTE FAR *)SUCH == (0x80 | lw));
    default: return (BYTE)((FN1[0] & 0xDF) == 'A' + lw && FN1[1] == ':');
    }
}
/* ---- MSCDEX 1510h: Auftraege an den Geraetetreiber, Musik ------------------------------------------------------------- */
extern BYTE kopf[];                                /* Geraetekopf in CDHDR.ASM */
static BYTE sq[16], kan[8] = { 0, 255, 1, 255, 2, 0, 3, 0 };   /* Q-Kanal, Titelangabe, Kanaele und Lautstaerke */
static BYTE spielt, halt; static DWORD von, bis;   /* laufende Musik in 1/75 s ab CD-Anfang (LBA + 150) */
static BYTE mach(void FAR *z, WORD n, WORD takte)  /* cb schicken; "CD gewechselt" zur Kenntnis nehmen und wiederholen */
{
    BYTE i, r = 1;
    for (i = 0; i < 3; i++) { if ((r = senden(z, n, takte)) != 1 || (sinn[2] & 15) != 6) return r; neu = gew = 1; }
    return r;
}
static BYTE kurzb(BYTE op, BYTE b4, BYTE b8) { memset(cb, 0, 12); cb[0] = op; cb[4] = b4; cb[8] = b8; return mach(0, 0, 280); }
static BYTE sub(void)                              /* Q-Kanal lesen; Musikzustand 11h spielt, 12h Pause, 13h fertig, 0 unbekannt */
{
    memset(cb, 0, 12); memset(sq, 0, 16); cb[0] = 0x42; cb[1] = 2; cb[2] = 0x40; cb[3] = 1; cb[8] = 16;
    return (BYTE)(mach(sq, 16, 90) ? 0 : sq[1]);
}
static BYTE toc(BYTE t) { memset(cb, 0, 12); cb[0] = 0x43; cb[1] = 2; cb[6] = t; cb[8] = 12; return (BYTE)(mach(tb, 12, 280) || (tb[6] != t && t)); }
static DWORD bild(const BYTE *m) { return ((DWORD)m[0] * 60 + m[1]) * 75 + m[2]; }   /* M, S, F -> 1/75 s */
static void msf(BYTE *z, DWORD f) { z[2] = (BYTE)(f % 75); f /= 75; z[1] = (BYTE)(f % 60); z[0] = (BYTE)(f / 60); }
static void rot(BYTE FAR *z, const BYTE *m) { z[0] = m[2]; z[1] = m[1]; z[2] = m[0]; z[3] = 0; }   /* Red Book: F, S, M */
static DWORD stelle(BYTE FAR *p, BYTE art) { return art ? ((DWORD)p[2] * 60 + p[1]) * 75 + p[0] : *(DWORD FAR *)p + 150; }
static BYTE spiele(void)
{
    memset(cb, 0, 12); cb[0] = 0x47; msf(cb + 3, von); msf(cb + 6, bis); spielt = halt = 0;
    if (mach(0, 0, 280)) return 1;
    spielt = 1; return 0;
}
static BYTE laut(void)                             /* Kanaele und Lautstaerke (Mode Page 0Eh) */
{
    static BYTE m[24]; BYTE i;
    memset(cb, 0, 12); cb[0] = 0x5A; cb[2] = 0x0E; cb[8] = 24; memset(m, 0, 24);
    if (mach(m, 24, 90) || (m[8] & 0x3F) != 0x0E) return 1;
    for (i = 0; i < 2; i++) { m[16 + 2 * i] = (BYTE)(kan[2 * i] < 4 ? 1 << kan[2 * i] : 0); m[17 + 2 * i] = kan[2 * i + 1]; }
    m[0] = m[1] = 0; m[8] &= 0x3F;
    memset(cb, 0, 12); cb[0] = 0x55; cb[1] = 0x10; cb[8] = 24; return mach(m, 24, 90);
}
static WORD ioctl_ein(BYTE FAR *p)
{
    DWORD d;
    switch (p[0]) {
    case 0: *(void FAR * FAR *)(p + 1) = (void FAR *)kopf; return 0;
    case 1: if (!sub()) return 0x8002; if (p[1]) rot(p + 2, sq + 9); else { d = bild(sq + 9); *(DWORD FAR *)(p + 2) = d < 150 ? 0 : d - 150; } return 0;
    case 4: _fmemcpy(p + 1, kan, 8); return 0;
    case 6: *(DWORD FAR *)(p + 1) = 0x0316 | (bereit() ? 0x0800 : 0); return 0;   /* roh lesen, Musik, Lautstaerke, HSG und Red Book; Bit 11 = keine CD */
    case 7: *(WORD FAR *)(p + 2) = p[1] ? 2352 : 2048; return 0;
    case 8: if (toc(0xAA)) return 0x8002; *(DWORD FAR *)(p + 1) = bild(tb + 9) - 150; return 0;
    case 9: if (bereit() || gew) { gew = 0; p[1] = 0xFF; } else p[1] = 1; return 0;
    case 10: if (toc(0xAA)) return 0x8002; p[1] = tb[2]; p[2] = tb[3]; rot(p + 3, tb + 9); return 0;
    case 11: if (toc(p[1])) return 0x8008; rot(p + 2, tb + 9); p[6] = (BYTE)(tb[5] << 4 | tb[5] >> 4); return 0;
    case 12: if (!sub()) return 0x8002; p[1] = (BYTE)(sq[5] << 4 | sq[5] >> 4); p[2] = (BYTE)(sq[6] / 10 << 4 | sq[6] % 10); p[3] = sq[7];
        _fmemcpy(p + 4, sq + 13, 3); p[7] = 0; _fmemcpy(p + 8, sq + 9, 3); return 0;
    case 15: { BYTE m[3]; p[1] = halt; p[2] = 0; msf(m, von); rot(p + 3, m); msf(m, bis); rot(p + 7, m); } return 0;
    }
    return 0x8003;
}
static WORD ioctl_aus(BYTE FAR *p)
{
    switch (p[0]) {
    case 0: kurzb(0x1E, 0, 0); spielt = halt = 0; neu = gew = 1; gut = 0; return kurzb(0x1B, 2, 0) ? 0x800C : 0;   /* entriegeln, auswerfen */
    case 1: return kurzb(0x1E, (BYTE)(p[1] & 1), 0) ? 0x800C : 0;
    case 2: neu = gew = 1; return 0;
    case 3: _fmemcpy(kan, p + 1, 8); return laut() ? 0x800C : 0;
    case 5: neu = gew = 1; return kurzb(0x1B, 3, 0) ? 0x800C : 0;
    }
    return 0x8003;
}
static WORD auftrag(BYTE FAR *q)                   /* Auftrag ausfuehren; Ergebnis fuer das Statuswort */
{
    BYTE FAR *z = *(BYTE FAR * FAR *)(q + 14); DWORD n;
    switch (q[2]) {
    case 3: return ioctl_ein(z);
    case 12: return ioctl_aus(z);
    case 7: case 11: case 13: case 14: case 130: case 131: return 0;   /* leeren, oeffnen, schliessen, vorauslesen, suchen */
    case 128:
        n = stelle(q + 20, q[13]) - 150; if (bereit()) return 0x8002;
        if (!q[24]) return lesen(n, *(WORD FAR *)(q + 18), z) ? 0x800B : 0;
        memset(cb, 0, 12); cb[0] = 0xBE; cb[2] = (BYTE)(n >> 24); cb[3] = (BYTE)(n >> 16); cb[4] = (BYTE)(n >> 8); cb[5] = (BYTE)n; cb[7] = q[19]; cb[8] = q[18]; cb[9] = 0xF8;
        return senden(z, 2352UL * *(WORD FAR *)(q + 18), 280) ? 0x800B : 0;   /* roh, 2352 Bytes */
    case 132: von = stelle(q + 14, q[13]); bis = von + *(DWORD FAR *)(q + 18); if (bereit()) return 0x8002; return spiele() ? 0x800C : 0;
    case 133: if (spielt && !halt) { halt = 1; return kurzb(0x4B, 0, 0) ? 0x800C : 0; }
        if (halt) { spielt = halt = 0; von = bis = 0; kurzb(0x4E, 0, 0); } return 0;   /* zweites Anhalten beendet */
    case 136: if (!halt) return 0x800C; halt = 0; return kurzb(0x4B, 0, 1) ? 0x800C : 0;
    }
    return 0x8003;
}
static void ausfuehren(BYTE FAR *q)
{
    WORD e = auftrag(q);
    if (spielt && !halt && sub() != 0x11) spielt = 0;
    *(WORD FAR *)(q + 3) = e | 0x0100 | (spielt && !halt ? 0x0200 : 0);
}
#define EIGEN 0x5244                               /* "RD" */
WORD haken(REGS_ FAR *r)
{
    BYTE f = (BYTE)r->ax, e = 0; SFT FAR *s = (SFT FAR *)MK_FP(r->es, r->di);
    if (r->ax >> 8 == 0xD6) { if (f || r->bx != EIGEN) return 0; r->ax = 0x00FF; r->bx = 0x4452; r->cx = FP_SEG((void FAR *)kopf); r->dx = lw; return 1; }
    if (r->ax >> 8 == 0x15) {
        switch (f) {
        case 0x00: r->bx = 1; r->cx = lw; return 1;
        case 0x0B: r->bx = 0xADAD; r->ax = r->cx == lw ? 0x15FF : 0; return 1;
        case 0x0C: r->bx = 0x0217; return 1;       /* wie MSCDEX 2.23 */
        case 0x0D: *(BYTE FAR *)MK_FP(r->es, r->bx) = lw; return 1;
        case 0x01: *(BYTE FAR *)MK_FP(r->es, r->bx) = 0; *(void FAR * FAR *)MK_FP(r->es, r->bx + 1) = (void FAR *)kopf; return 1;
        }
        if ((BYTE)r->cx != lw) return 0;
        switch (f) {
        case 0x02: case 0x03: case 0x04: case 0x05: {   /* Namen der Copyright-, Inhalts- und Literaturdatei; Beschreibungssektor DX */
            BYTE FAR *z = (BYTE FAR *)MK_FP(r->es, r->bx), *p = 0; BYTE i;
            if (!(e = medium()) && !(p = sektor(f == 5 ? 16UL + r->dx : 16UL))) e = 30;
            if (e) { r->ax = 21; r->fl |= 1; return 1; }
            if (f == 5) { _fmemcpy(z, p, 2048); r->ax = p[0] == 1 ? 1 : p[0] == 255 ? 255 : 0; }
            else { p += 702 + 37 * (f - 2); for (i = 0; i < 37 && p[i] > ' '; i++) z[i] = p[i]; z[i] = 0; }
            r->fl &= ~1; return 1; }
        case 0x0E: if (!r->bx) r->dx = 0x0100; r->fl &= ~1; return 1;   /* immer Hauptverzeichnis */
        case 0x0F: satzp = 0; if (!(e = aufloesen((char FAR *)MK_FP(r->es, r->bx), 0)) && !satzp) e = 2;
            if (e) { r->ax = e; r->fl |= 1; } else { _fmemcpy(MK_FP(r->si, r->di), satzp, satzp[0]); r->ax = 1; r->fl &= ~1; } return 1;
        case 0x10: ausfuehren((BYTE FAR *)MK_FP(r->es, r->bx)); r->fl &= ~1; return 1;
        case 0x08:
            if (medium() || lesen((DWORD)r->si << 16 | r->di, r->dx, MK_FP(r->es, r->bx))) { r->ax = 21; r->fl |= 1; } else r->fl &= ~1; return 1;
        }
        return 0;
    }
    if (!f || f > 0x2E || !meins(r, f)) return 0;
    switch (f) {
    case 0x05: if (!(e = aufloesen(FN1, 0)) && !(fu.attr & 0x10)) e = 3; if (e == 2) e = 3; break;                /* CHDIR */
    case 0x06: if (s->n) s->n--; break;                                                                            /* Close */
    case 0x07: case 0x0A: case 0x0B: case 0x20: break;                                                             /* Commit, Sperren */
    case 0x08: e = lies(s, &r->cx); break;
    case 0x0C: if (!(e = medium())) { WORD k = 1; while (vol / k > 65535UL && k < 0x8000) k <<= 1; r->ax = k; r->bx = (WORD)(vol / k); r->cx = 2048; r->dx = 0; } break;
    case 0x0F: if (!(e = aufloesen(FN1, 0))) { r->ax = fu.attr; r->bx = (WORD)(fu.gr >> 16); r->di = (WORD)fu.gr; r->cx = fu.zeit; r->dx = fu.datum; } if (e) break; r->fl &= ~1; return 1;
    case 0x16: e = oeffnen(s, OMODE); break;
    case 0x2E: if ((sda[0x2DD] & 15) != 1 && !((sda[0x2DD] & 15) == 0)) { e = 5; break; }                           /* erweitertes Oeffnen: nur vorhandene */
        if (!(e = oeffnen(s, sda[0x2E1]))) r->cx = 1; break;
    case 0x1B: e = erste(); break;
    case 0x1C: e = medium(); if (!e) e = suchen(); break;
    case 0x21: s->pos = s->gr + ((DWORD)r->cx << 16 | r->dx); r->dx = (WORD)(s->pos >> 16); r->ax = (WORD)s->pos; r->fl &= ~1; return 1;
    case 0x01: case 0x03: case 0x09: case 0x0E: case 0x11: case 0x13: case 0x17: case 0x18: e = 5; break;          /* alles, was schreibt */
    default: return 0;
    }
    if (e) { r->ax = e; r->fl |= 1; } else r->fl &= ~1;
    return 1;
}

/* ---- Laden --------------------------------------------------------------------------------------------------------------- */
extern DWORD alt2f; extern BYTE ende[]; extern void int2f(void);
extern struct { WORD ax, bx, cx, dx, si, ds, es; } rg; extern void ruf(BYTE nr);   /* CDHDR.ASM: Interrupt nr mit den Registern aus rg (die C-Bibliothek braucht dafuer 700 Bytes mehr) */
#define EIGSEG FP_SEG((void FAR *)kopf)
static WORD dos(WORD ax, WORD bx, WORD dx, WORD ds, WORD es) { rg.ax = ax; rg.bx = bx; rg.dx = dx; rg.ds = ds; rg.es = es; ruf(0x21); return rg.ax; }
static void aus(const char *t) { dos(0x0900, 0, (WORD)t, EIGSEG, 0); }
static BYTE FAR *listen(void) { dos(0x5200, 0, 0, EIGSEG, 0); return (BYTE FAR *)MK_FP(rg.es, rg.bx); }   /* List of Lists */
void main(void)
{
    BYTE FAR *psp = (BYTE FAR *)MK_FP(EIGSEG, 0), FAR *lol; BYTE n = psp[0x80], i, wl = 0xFF, weg = 0, max; static char m[] = "RDCD: CD-Laufwerk ?:  $"; WORD v;
    for (i = 1; i <= n; i++) if (psp[0x80 + i] == '/') {
        BYTE c = (BYTE)(psp[0x81 + i] & 0xDF);
        if (c == 'L' && psp[0x82 + i] == ':') wl = (BYTE)((psp[0x83 + i] & 0xDF) - 'A');
        if (c == 'U') weg = 1;
    }
    rg.ax = 0xD600; rg.bx = EIGEN; rg.cx = 0; rg.ds = rg.es = EIGSEG; ruf(0x2F);
    if ((BYTE)rg.ax == 0xFF && rg.bx == 0x4452) {      /* schon geladen */
        WORD seg = rg.cx; BYTE l = (BYTE)rg.dx; DWORD a;
        if (!weg) { aus("RDCD ist schon geladen.\r\n$"); return; }
        dos(0x352F, 0, 0, EIGSEG, 0);
        if (rg.es != seg) { aus("RDCD: spaeter geladene Programme zuerst entfernen.\r\n$"); return; }
        lol = listen();
        cds = *(CDS FAR * FAR *)(lol + 0x16) + l; cds->fl = 0;
        a = *(DWORD FAR *)MK_FP(seg, (WORD)&alt2f); dos(0x252F, 0, (WORD)a, (WORD)(a >> 16), 0);
        dos(0x4900, 0, 0, EIGSEG, seg);
        aus("RDCD entfernt.\r\n$"); return;
    }
    if (weg) { aus("RDCD ist nicht geladen.\r\n$"); return; }
    if ((BYTE)dos(0x3000, 0, 0, EIGSEG, 0) < 4) { aus("RDCD braucht DOS 4 oder neuer.\r\n$"); return; }
    if (!suche()) { aus("RDCD: kein CD-Laufwerk an den IDE-Anschluessen.\r\n$"); return; }
    neu = gew = 1;
    lol = listen();
    cds = *(CDS FAR * FAR *)(lol + 0x16); max = lol[0x21];
    if (wl != 0xFF) { if (wl < 2 || wl >= max || cds[wl].fl & 0xC000) { aus("RDCD: Laufwerksbuchstabe belegt oder ueber LASTDRIVE.\r\n$"); return; } }
    else { for (wl = 2; wl < max && (cds[wl].fl & 0xC000); wl++) ; if (wl >= max) { aus("RDCD: kein freier Laufwerksbuchstabe (LASTDRIVE).\r\n$"); return; } }
    lw = wl; cds += wl;
    dos(0x5D06, 0, 0, EIGSEG, 0); sda = (BYTE FAR *)MK_FP(rg.ds, rg.si);
    _fmemset(cds, 0, sizeof(CDS)); cds->pfad[0] = (char)('A' + lw); cds->pfad[1] = ':'; cds->pfad[2] = '\\'; cds->fl = 0xC000; cds->wurzel = 2; cds->net = 0x80;
    kopf[20] = (BYTE)(lw + 1);
    dos(0x352F, 0, 0, EIGSEG, 0); alt2f = (DWORD)rg.es << 16 | rg.bx;
    dos(0x252F, 0, (WORD)int2f, EIGSEG, 0);
    m[18] = (char)('A' + lw); aus(m); aus("\r\n$");
    v = *(WORD FAR *)(psp + 0x2C); *(WORD FAR *)(psp + 0x2C) = 0; dos(0x4900, 0, 0, EIGSEG, v);   /* Umgebung frei */
    dos(0x3100, 0, ((WORD)ende + 15) >> 4, EIGSEG, 0);
}
