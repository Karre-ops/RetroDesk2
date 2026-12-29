/* RDFERN.C - Fernsteuerung ueber das Netz (28.12.2026, docs/FERN.md, Gegenstueck tools/rdfern.py): Tasten, Maus, Dateien, Programme, Neustart.
 * AUS, solange niemand es von Hand startet oder RD2.INI [Fern] An=1 setzt. Ohne Kennwort lauscht es nie. Eine Verbindung zugleich, nur von der
 * eingetragenen Gegenstelle (leer: eigenes Teilnetz). Rahmen: 'R' 'F' Art Folge Laenge(2) Daten CRC32(4), alles mit dem Niederbyte zuerst.
 * Der Schluessel aus dem Kennwort steht in RDFERN.KEY im RD2-Ordner. Befehlszeile "A": Start mit RD2 (SHELL), Fenster ohne Fokus. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2ORD.H"
extern FARPROC FAR *_rd2api;

void CrcInit(void); DWORD CrcRechne(DWORD crc, const BYTE FAR *p, WORD n);   /* apps/zip/CRC.C */
#define DMAX  1024                                /* Daten je Rahmen */
#define RMAX  (DMAX + 24)
#define PUF   8192
#define PORT  7030
#define GMAX  8                                   /* so viele Tasten zugleich halten */
#define MACL  8
/* Befehle */
enum { B_ANMELD = 0x01, B_INFO = 0x10, B_TASKS, B_EINGABE, B_LISTE, B_HOLEN, B_SENDEN, B_DATEN, B_FERTIG, B_ABBRUCH, B_LOESCHEN, B_ORDNER, B_ORDNERWEG,
       B_UMBENENNEN, B_PRUEFEN, B_START, B_BEENDEN, B_TASKENDE, B_NICHTS, B_WACHE, B_LETZTER };
/* Antworten */
#define A_HALLO  0x81
#define A_OK     0x82
#define A_FEHLER 0x83
#define A_DATEN  0x84
#define A_ENDE   0x85
/* Fehler ueber RD_ERR_* hinaus */
#define F_BEFEHL  0x101
#define F_ANMELD  0x102
#define F_SPERRE  0x103
#define F_VERBOT  0x104
#define F_PRUEF   0x105
#define F_PFAD    0x106
#define E_PAUSE   100                             /* Eingabe-Satz: a = ms */
#define CM_EIN   101
#define CM_TRENN 102
#define CM_ENDE  109
#define ID_AN    20
#define ID_PORT  21
#define ID_IP    22
#define ID_KW    23
#define ID_KWT   24
enum { N_WARTE, N_START, N_LAUSCHT, N_AUS };      /* Netz */
enum { V_KEINE, V_ANMELD, V_DA };                 /* Verbindung */
enum { T_NICHTS, T_EINGABE, T_LISTE, T_HOLEN, T_PRUEFEN, T_SENDEN, T_START, T_ENDE };   /* laufende Arbeit */

static HINST hi; static HWND fe; static HMENU mn; static char ini[80];
static BYTE netz, verb, arbeit, selbst, rdnet, neustart, endart, weg; static WORD port, warten, zeit, vzeit;
static HSOCK ls, hc; static DWORD gegen, rip, ezeit;
static BYTE K[32], ks[32], ns[16], hatk; static DWORD mzahl;
static BYTE fehlv, stufe; static DWORD sperre0, sperrms;
static BYTE rb[RMAX], ab[RMAX]; static WORD rl, al, ap;   /* Empfang, Ausgang (ap: schon gesendet) */
static BYTE folge;
static HMEM hp; static BYTE FAR *pu; static WORD pn, pi;   /* Puffer fuer Dateien */
static short dat = -1; static DWORD dl, dcrc, dsoll, dscrc; static char pfad[80], tmp[80]; static BYTE dfehl; static WORD dferr;
static FINDDATA fd; static BYTE fnoch;
static WORD ein[DMAX / 2], en, ei; static DWORD naechst;
static char sprog[80], sarg[128]; static BYTE sfl;
static char letzt[60]; static short zh;
static char kdat[80]; static DWORD lip; static WORD lzeit; static BYTE fragt;   /* Schluesseldatei; zuletzt angemeldet: Adresse, Stunde << 8 | Minute */
static BYTE dsha, dhs[32];                        /* SENDEN mit SHA-256 der Datei */

/* ---------------- Hilfen ---------------- */
static WORD slen(LPCSTR s) { WORD n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, LPCSTR s, WORD n) { while (--n && *s) *d++ = *s++; *d = 0; }
static void scat(char *d, LPCSTR s, WORD n) { WORD l = slen(d); if (l < n) scpy(d + l, s, (WORD)(n - l)); }
static void mcpy(void *d, const void *s, WORD n) { BYTE *a = d; const BYTE *b = s; while (n--) *a++ = *b++; }
static char gr(char c) { return (char)(c >= 'a' && c <= 'z' ? c - 32 : c); }
static BYTE gleich(LPCSTR a, LPCSTR b) { while (*a && gr(*a) == gr(*b)) { a++; b++; } return (BYTE)(!*a && !*b); }
static void zahl(char *p, DWORD v, WORD n) { char t[12], z[2]; short i = 0; do t[i++] = (char)('0' + v % 10); while (v /= 10); *p = 0; z[1] = 0; while (i) { z[0] = t[--i]; scat(p, z, n); } }
static void zanh(char *p, DWORD v, WORD n) { char t[12]; zahl(t, v, sizeof t); scat(p, t, n); }
static void ipanh(char *p, DWORD ip, WORD n) { WORD i; for (i = 0; i < 4; i++, ip >>= 8) { zanh(p, ip & 0xFF, n); if (i < 3) scat(p, ".", n); } }
static DWORD iplies(LPCSTR s)                     /* 0 = leer oder falsch */
{
    DWORD r = 0; WORD i, v;
    for (i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9') return 0;
        for (v = 0; *s >= '0' && *s <= '9' && v < 256; s++) v = v * 10 + *s - '0';
        if (v > 255 || *s != (i < 3 ? '.' : 0)) return 0;
        s++; r |= (DWORD)v << (8 * i);
    }
    return r;
}
static void sag(WORD nr, LPCSTR a)                /* letzte Aktion ins Fenster und Protokoll */
{
    char t[90];
    scpy(letzt, StrGet(hi, nr), sizeof letzt); if (a) scat(letzt, a, sizeof letzt);
    scpy(t, "RDFERN: ", sizeof t); scat(t, letzt, sizeof t); DbgPrint(t);
    InvalidateRect(fe, 0, TRUE);
}

/* ---------------- SHA-256, HMAC ---------------- */
static const DWORD sk[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
typedef struct { DWORD h[8], n; BYTE b[64]; } SHA;
/* Drehen und Schieben um 1 bis 15 Bit in Worten: die Laufzeitroutine schiebt 32 Bit einzeln, das kostete das Vielfache */
static DWORD rr(DWORD x, BYTE n);
#pragma aux rr = "mov bx,ax" "mov si,dx" "shr ax,cl" "shr dx,cl" "neg cl" "add cl,16" "shl si,cl" "shl bx,cl" "or ax,si" "or dx,bx" parm [dx ax] [cl] value [dx ax] modify [bx si cl];
static DWORD sr(DWORD x, BYTE n);
#pragma aux sr = "mov bx,dx" "shr ax,cl" "shr dx,cl" "neg cl" "add cl,16" "shl bx,cl" "or ax,bx" parm [dx ax] [cl] value [dx ax] modify [bx cl];
static DWORD wt(DWORD x);                         /* um 16 */
#pragma aux wt = "xchg ax,dx" parm [dx ax] value [dx ax];
static void block(SHA *s)
{
    static DWORD w[64], v[8]; DWORD a, b; WORD i; BYTE *q = (BYTE *)w;
    for (i = 0; i < 64; i++) *q++ = s->b[i ^ 3];
    for (i = 16; i < 64; i++) { a = w[i - 15]; b = w[i - 2]; w[i] = w[i - 16] + w[i - 7] + (rr(rr(a, 11) ^ a, 7) ^ sr(a, 3)) + (rr(wt(rr(b, 2) ^ b), 1) ^ sr(b, 10)); }   /* 7,18,>>3 und 17,19,>>10 */
    for (i = 0; i < 8; i++) v[i] = s->h[i];
    for (i = 0; i < 64; i++) {
        a = v[4]; a = v[7] + rr(rr(rr(a, 14) ^ a, 5) ^ a, 6) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + sk[i] + w[i];
        b = v[0]; b = rr(rr(rr(b, 9) ^ b, 11) ^ b, 2) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + b;
    }
    for (i = 0; i < 8; i++) s->h[i] += v[i];
}
static void s_an(SHA *s)
{
    static const DWORD a[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    mcpy(s->h, a, 32); s->n = 0;
}
static void s_da(SHA *s, const void *p, WORD n)
{
    const BYTE *b = p; WORD i, k;
    for (; n; n -= k, b += k) { i = (WORD)s->n & 63; k = 64 - i; if (k > n) k = n; mcpy(s->b + i, b, k); s->n += k; if (i + k == 64) block(s); }
}
static void s_aus(SHA *s, BYTE *z)
{
    DWORD l = s->n << 3; BYTE x = 0x80; WORD i;
    s_da(s, &x, 1); x = 0; while (((WORD)s->n & 63) != 56) s_da(s, &x, 1);   /* Laenge hat 8 Bytes, die oberen 4 sind 0 */
    for (i = 0; i < 4; i++) s_da(s, &x, 1);
    for (i = 0; i < 4; i++) { x = (BYTE)(l >> (24 - 8 * i)); s_da(s, &x, 1); }
    for (i = 0; i < 32; i++) z[i] = (BYTE)(s->h[i >> 2] >> (24 - 8 * (i & 3)));
}
static SHA ds;                                    /* SHA-256 der Datei, die gerade kommt */
static SHA ma;                                    /* laufender HMAC: m_an, s_da(&ma, ..), m_aus */
static void m_pad(const BYTE *k, BYTE x) { WORD i; BYTE b; s_an(&ma); for (i = 0; i < 64; i++) { b = (BYTE)((i < 32 ? k[i] : 0) ^ x); s_da(&ma, &b, 1); } }
static void m_an(const BYTE *k) { m_pad(k, 0x36); }
static void m_aus(const BYTE *k, BYTE *z) { static BYTE t[32]; s_aus(&ma, t); m_pad(k, 0x5C); s_da(&ma, t, 32); s_aus(&ma, z); }
static BYTE verschieden(const BYTE *a, const BYTE *b, WORD n) { BYTE r = 0; while (n--) r |= *a++ ^ *b++; return r; }   /* immer gleich lang */
static void schluessel(LPCSTR w, BYTE *z) { char t[64]; scpy(t, w, sizeof t); s_an(&ma); s_da(&ma, "RD2-FERN:", 9); s_da(&ma, t, slen(t)); s_aus(&ma, z); }

/* ---------------- Einstellungen: RD2.INI [Fern] ---------------- */
static const char sek[] = "Fern";
static WORD merken(LPCSTR w) { schluessel(w, K); hatk = 1; return FileSaveSafe(kdat, K, 32); }   /* neues Kennwort: nur der Schluessel, in eigener Datei, die nie ueber das Netz geht; 0 = gespeichert */
static void lies(void)
{
    char t[70]; short f;
    port = (WORD)ProfileGetInt(ini, sek, "Port", PORT); if (!port) port = PORT;
    ProfileGetStr(ini, sek, "Gegenstelle", "", t, 20); gegen = iplies(t); if (t[0] && !gegen) gegen = 0xFFFFFFFFUL;   /* Tippfehler: niemand */
    ProfileGetStr(ini, sek, "Kennwort", "", t, 64);
    if (t[0]) {                                   /* von Hand eingetragen: Klartext gleich wieder weg */
        BYTE kurz = (BYTE)(slen(t) < 8);
        if (!kurz && merken(t)) return;           /* Datei geht nicht: Eintrag bleibt, sonst waere das Kennwort nach dem Neustart weg */
        ProfileSetStr(ini, sek, "Kennwort", 0); ProfileSave();
        if (!kurz) return;
        scpy(letzt, StrGet(hi, 25), sizeof letzt); DbgPrint("RDFERN: Kennwort= zu kurz, entfernt");
    }
    hatk = 0;
    if ((f = FileOpen(kdat, FO_READ | FO_DENYNONE)) >= 0) { if (FileRead(f, t, 33) == 32) { mcpy(K, t, 32); hatk = 1; } FileClose(f); }
}
static void netz_neu(void);
static BOOL RDCALLBACK dproc(HWND d, WORD msg, WORD p1, DWORD p2)
{
    char t[64], g[20]; BOOL ok; long v;
    (void)p2;
    if (msg == M_INITDIALOG) {
        DlgCheck(d, ID_AN, ProfileGetInt(ini, sek, "An", 0) == 1); DlgSetInt(d, ID_PORT, port);
        ProfileGetStr(ini, sek, "Gegenstelle", "", t, 20); DlgSetText(d, ID_IP, t);
        DlgSetText(d, ID_KWT, StrGet(hi, hatk ? 20 : 21)); SetFocus(DlgItem(d, hatk ? ID_AN : ID_KW)); return TRUE;
    }
    if (msg != M_COMMAND || p1 != ID_OK) return FALSE;
    v = DlgGetInt(d, ID_PORT, &ok); DlgGetText(d, ID_IP, g, sizeof g); DlgGetText(d, ID_KW, t, sizeof t);
    if (!ok || v < 1 || v > 32767) { MsgBox(d, StrGet(hi, 22), StrGet(hi, 1), MB_OK | MB_WARN); return TRUE; }
    if (g[0] && !iplies(g)) { MsgBox(d, StrGet(hi, 23), StrGet(hi, 1), MB_OK | MB_WARN); return TRUE; }
    if (t[0] ? slen(t) < 8 : !hatk) { MsgBox(d, StrGet(hi, 24), StrGet(hi, 1), MB_OK | MB_WARN); SetFocus(DlgItem(d, ID_KW)); return TRUE; }
    if (t[0] && merken(t)) { MsgBox(d, StrGet(hi, 26), StrGet(hi, 1), MB_OK | MB_WARN); return TRUE; }
    ProfileSetStr(ini, sek, "Gegenstelle", g); ProfileSetStr(ini, sek, "An", DlgChecked(d, ID_AN) ? "1" : "0");
    zahl(t, (DWORD)v, sizeof t); ProfileSetStr(ini, sek, "Port", t); ProfileSave();
    DialogEnd(d, 1); return TRUE;
}
static void einstellen(void) { if (DialogRun(hi, 10, fe, dproc, 0) == 1) { lies(); netz_neu(); } }

/* ---------------- Rahmen senden ---------------- */
static void raus(void) { if (hc && ap < al) ap += NetSend(hc, ab + ap, (WORD)(al - ap)); }
static BYTE frei(void) { raus(); return (BYTE)(ap >= al); }
static void rahmen(BYTE art, WORD n)              /* Daten stehen schon in ab + 6 */
{
    DWORD c;
    ab[0] = 'R'; ab[1] = 'F'; ab[2] = art; ab[3] = folge; *(WORD *)(ab + 4) = n;
    c = ~CrcRechne(0xFFFFFFFFUL, ab, (WORD)(n + 6)); *(DWORD *)(ab + 6 + n) = c;
    al = n + 10; ap = 0; if (!hc) al = 0; raus();
}
static void ok(void) { rahmen(A_OK, 0); }
static void ok2(DWORD a, DWORD b, BYTE art) { *(DWORD *)(ab + 6) = a; *(DWORD *)(ab + 10) = b; rahmen(art, 8); }
static void nein(WORD e) { *(WORD *)(ab + 6) = e ? e : RD_ERR_NOTFOUND; rahmen(A_FEHLER, 2); }
static void erg(WORD r) { if (r) nein(r); else ok(); }

/* ---------------- Verbindung ---------------- */
static void datzu(void)                           /* laufende Uebertragung abbrechen: nie eine halbe Datei */
{
    if (dat >= 0) { FileClose(dat); dat = -1; }
    if (tmp[0]) { FileDelete(tmp); tmp[0] = 0; }
    pn = pi = 0;
}
static BYTE unten; static WORD gscan[GMAX];          /* von fern gehaltene Maustasten und Tasten */
static WORD einspeisen(WORD art, WORD a, WORD b, WORD c)
{
    WORD i, r;
    if (art == IS_SCAN) {                         /* nur druecken, was sich beim Trennen auch wieder loslassen laesst */
        for (i = 0; i < GMAX && gscan[i] != a; i++) ;
        if (b && i == GMAX) { for (i = 0; i < GMAX && gscan[i]; i++) ; if (i == GMAX) return RD_ERR_FULL; }
        if (i < GMAX) gscan[i] = b ? a : 0;
    }
    r = InputSend(art, a, b, c);
    if (art == IS_AB && c - 1 < 3) unten |= 1 << c;
    if (art == IS_AUF && c - 1 < 3) unten &= ~(1 << c);
    return r;
}
static void loslassen(void)                       /* Verbindung weg: nichts bleibt gedrueckt */
{
    WORD i; POINT p;
    for (i = 0; i < GMAX; i++) if (gscan[i]) einspeisen(IS_SCAN, gscan[i], 0, 0);
    if (unten) CursorPos(&p); for (i = 1; i < 4; i++) if (unten & 1 << i) einspeisen(IS_AUF, p.x, p.y, i);
}
static void trennen(WORD txt)
{
    WORD i;
    loslassen();
    TimerKill(fe, 2);
    if (arbeit != T_ENDE && arbeit != T_START) { if (arbeit) datzu(); arbeit = T_NICHTS; }
    if (hc) { NetClose(hc); hc = 0; }
    for (i = 0; i < 32; i++) ks[i] = 0;
    if (verb && txt) { verb = V_KEINE; sag(txt, 0); }
    verb = V_KEINE; rl = al = ap = 0;
}
static WORD gesperrt(void) { DWORD d = TickCount() - sperre0; if (!sperrms) return 0; if (d < sperrms) return (WORD)((sperrms - d) / 1000 + 1); sperrms = 0; return 0; }
static void netz_neu(void) { trennen(0); if (ls) NetClose(ls); ls = 0; netz = N_WARTE; warten = 0; if (!hatk) { netz = N_AUS; } InvalidateRect(fe, 0, TRUE); }
static void nonce(void)
{
    static WORD nz; RDTIME t; WORD v, i; POINT p;
    s_an(&ma); s_da(&ma, K, 32); s_da(&ma, ns, 16); s_da(&ma, ks, 32); nz++; s_da(&ma, &nz, 2);
    TimeGet(&t); s_da(&ma, &t, sizeof t); CursorPos(&p); s_da(&ma, &p, sizeof p);
    for (i = 0; i < 16; i++) { DWORD c = TaktCount(); v = 0; _asm { cli
        mov al, 0
        out 43h, al
        in al, 40h
        mov ah, al
        in al, 40h
        sti
        mov v, ax } s_da(&ma, &v, 2); s_da(&ma, &c, 4); s_da(&ma, (void *)(i * 64 + (WORD)&rb), 32); }
    s_aus(&ma, ma.b); mcpy(ns, ma.b, 16);
}
static void annehmen(HSOCK s)
{
    NETINFO ni; DWORD ip = NetPeer(s); char t[20]; WORD n;
    t[0] = 0; ipanh(t, ip, sizeof t);
    if (hc || arbeit == T_ENDE || arbeit == T_START) { NetClose(s); sag(39, t); return; }   /* nur eine Verbindung; ein bestaetigter Neustart oder Start geht vor */
    if (NetCaps(&ni)) { NetClose(s); return; }
    if (!ip || (gegen ? ip != gegen : (ip ^ ni.ip) & ni.maske)) { NetClose(s); sag(38, t); return; }
    hc = s; rip = ip; verb = V_ANMELD; vzeit = 0; rl = al = ap = 0; folge = 0; mzahl = 0; arbeit = T_NICHTS; ezeit = TickCount();
    n = gesperrt(); nonce(); ab[6] = 1; ab[7] = (BYTE)(n != 0); *(WORD *)(ab + 8) = n; mcpy(ab + 10, ns, 16); rahmen(A_HALLO, 20);
    if (n) { trennen(0); sag(37, t); return; }
    InvalidateRect(fe, 0, TRUE);
}
static void anmelden(BYTE *p, WORD n)
{
    static BYTE m[32]; char t[20];
    if (n != 48) { nein(F_ANMELD); trennen(33); return; }
    m_an(K); s_da(&ma, "C", 1); s_da(&ma, ns, 16); s_da(&ma, p, 16); m_aus(K, m);
    if (verschieden(m, p + 16, 32)) {
        nein(F_ANMELD); trennen(33); if (++fehlv >= 3) { fehlv = 0; sperrms = 60000UL << stufe; if (stufe < 5) stufe++; sperre0 = TickCount(); }
        return;
    }
    fehlv = stufe = 0;
    m_an(K); s_da(&ma, "K", 1); s_da(&ma, ns, 16); s_da(&ma, p, 16); m_aus(K, ks);
    m_an(K); s_da(&ma, "S", 1); s_da(&ma, ns, 16); s_da(&ma, p, 16); m_aus(K, ab + 6); rahmen(A_OK, 32);
    { RDTIME z; TimeGet(&z); lip = rip; lzeit = (WORD)(z.std << 8 | z.min); }
    verb = V_DA; t[0] = 0; ipanh(t, rip, sizeof t); sag(30, t);
}

/* ---------------- Befehle ---------------- */
static BYTE pfadgut(const BYTE *p, WORD n, WORD max) { WORD i; for (i = 0; i < n && p[i]; i++) if (p[i] < ' ') return 0; return (BYTE)(i < n && i && i < max); }
static WORD pf(const BYTE *p, WORD n)             /* Pfad pruefen, 0 = gut */
{
    static DRIVEINFO di; static const char s[] = "RDFERN.KEY"; WORD i, k = 0;
    if (!pfadgut(p, n, 80)) return F_PFAD;
    for (i = 0; p[i]; i++) if (p[i] == '\\' || p[i] == '/' || p[i] == ':') k = i + 1;
    for (i = 0; s[i] && gr(p[k + i]) == s[i]; i++) ;
    if (!s[i]) return F_VERBOT;                   /* der Schluessel geht nie ueber die Leitung und wird nicht von fern getauscht */
    if (!DriveInfo((p[1] == ':' ? gr(p[0]) - '@' : 0) | DI_NURTYP, &di) && di.flags & DI_PHANTOM) return RD_ERR_NODISK;   /* B: im Laufwerk A: braeuchte jemanden, der wechselt */
    return 0;
}
WORD ioctl0(WORD h);                              /* INT 21h 4400h: Bit 7 = Geraet */
#pragma aux ioctl0 = "mov ax,4400h" "int 21h" "jnc i1" "xor dx,dx" "i1:" parm [bx] value [dx] modify [ax];
static BYTE geraet(short *f)                      /* CON, COM1 ... wuerden warten, bis jemand am Rechner etwas tut: gleich wieder zu */
{
    if (!(ioctl0(*f) & 0x80)) return 0;
    FileClose(*f); *f = -1; SetLastError(F_PFAD); return 1;
}
static BYTE lesauf(LPCSTR p) { dat = FileOpen(p, FO_READ | FO_DENYNONE); if (dat >= 0 && !geraet(&dat)) return 1; dat = -1; return 0; }   /* 0 = LastError */
static void zeile(char *t, LPCSTR a, LPCSTR b) { scat(t, a, DMAX); scat(t, "=", DMAX); scat(t, b, DMAX); scat(t, "\n", DMAX); }
static void zeilez(char *t, LPCSTR a, DWORD v) { char z[12]; zahl(z, v, sizeof z); zeile(t, a, z); }
WORD k32v(void);                                  /* RDKERN.SYS: Fassung, 0 = DOS */
#pragma aux k32v = "push bp" "push ds" "push es" "mov ax,0D700h" "xor bx,bx" "xor dx,dx" "int 2Fh" "pop es" "pop ds" "pop bp" "cmp ax,5244h" "mov ax,bx" "je k1" "xor ax,ax" "k1:" value [ax] modify [bx cx dx si di];
static void info(void)
{
    static RDSYSDATA sd; SYSINFO si; POINT p; HDC d; char *t = (char *)ab + 6, z[80]; WORD v; NETINFO ni; TASKINFO ti; HTASK h;
    sd.groesse = sizeof sd; SysInfo(&sd); KernInfo(&si); t[0] = 0;
    v = KernVersion(); zeile(t, "rd2", RD2_FASSUNG); zahl(z, v >> 8, sizeof z); scat(z, ".", sizeof z); zanh(z, v & 0xFF, sizeof z); zeile(t, "api", z);
    v = k32v(); if (v) { scpy(z, "RDKERN ", sizeof z); zanh(z, v >> 8, sizeof z); scat(z, ".", sizeof z); zanh(z, v & 0xFF, sizeof z); }
    else { scpy(z, "DOS ", sizeof z); zanh(z, si.dos >> 8, sizeof z); scat(z, ".", sizeof z); zanh(z, si.dos & 0xFF, sizeof z); }
    zeile(t, "kern", z); zeilez(t, "cpu", si.cpu); zeilez(t, "grafik", sd.grafik);
    d = GetDC(0); zeilez(t, "breite", GetCaps(d, CAPS_W)); zeilez(t, "hoehe", GetCaps(d, CAPS_H)); ReleaseDC(0, d);
    zeilez(t, "kb_frei", MemAvail(MEMA_KONV) >> 10); zeilez(t, "kb_block", sd.kb_frei); zeilez(t, "kb_xms", sd.kb_xms);
    for (v = 0, h = TaskFirst(&ti); h; h = TaskNext(h, &ti)) v++;
    zeilez(t, "tasks", v); zeilez(t, "maus", si.maus & 0xFF); CursorPos(&p); zeilez(t, "x", p.x); zeilez(t, "y", p.y);
    zeile(t, "ordner", si.home); z[0] = 0; GetWindowText(GetActive(), z, sizeof z); zeile(t, "fenster", z);
    if (!NetCaps(&ni)) { z[0] = 0; ipanh(z, ni.ip, sizeof z); zeile(t, "ip", z); }
    zeilez(t, "laufzeit", TickCount() / 1000);
    rahmen(A_OK, slen(t));
}
static void tasks(void)
{
    TASKINFO ti; HTASK h; WORD n = 0, i; BYTE *p = ab + 6;
    for (h = TaskFirst(&ti); h && n < DMAX - 24; h = TaskNext(h, &ti)) {
        *(WORD *)(p + n) = h; *(WORD *)(p + n + 2) = ti.kb; *(WORD *)(p + n + 4) = ti.flags; n += 6;
        for (i = 0; i < 15 && ti.name[i]; i++) p[n++] = ti.name[i]; p[n++] = 0;
    }
    rahmen(A_OK, n);
}
static BYTE verboten(LPCSTR p)                    /* Formatieren und Partitionieren gibt es nicht ueber das Netz; auch nicht als Teil der Parameter */
{
    static const char v[] = "RDFORMAT\0FORMAT\0FDISK\0RDFDISK\0"; WORD i, k, l; char c; LPCSTR a = p;
    for (; *p; p++) for (i = 0; v[i]; i += l + 1) {
        l = slen(v + i); c = p > a ? gr(p[-1]) : 0;
        if (c >= 'A' && c <= 'Z' && !(p > a + 1 && p[-2] == '/')) continue;   /* mitten im Wort (INFORMAT); /CFORMAT zaehlt */
        for (k = 0; k < l && gr(p[k]) == v[i + k]; k++) ;
        if (k == l) { c = gr(p[l]); if (c < 'A' || c > 'Z') return 1; }
    }
    return 0;
}
static void programm(void)                        /* sprog, sarg, sfl: Bit 0 Startart Voll */
{
    WORD r = 0xFFFF, i, k = 0, l = slen(sprog); char alt[80], ord[80]; BYTE exe = (BYTE)(l > 4 && gleich(sprog + l - 4, ".EXE")); HTASK t;
    arbeit = T_NICHTS; sag(31, sprog);
    if (!lesauf(sprog)) { nein(LastError()); return; }
    FileClose(dat); dat = -1;
    if (exe && !(sfl & 1)) {
        SetLastError(0);
        if ((t = TaskExec(sprog, sarg, SW_SHOW)) != 0) { ((RDENDE FAR *)_rd2api[RDO_TASKENDE])->zahl[t] |= RDENDE_STILL; ok2(t, 0, A_OK); return; }   /* wie DiskAsk(FALSE): auf die Frage nach einer Diskette antwortet hier niemand, das Netz stuende */
        if (LastError() != RD_ERR_FORMAT) { nein(LastError()); return; }
    }
    DirGet(0, alt);
    for (i = 0; sprog[i]; i++) { ord[i] = sprog[i]; if (sprog[i] == '\\') k = i; }
    ord[k == 2 ? 3 : k] = 0; if (k) DirChange(ord);
    if (sfl & 1) {                                 /* RD2 endet ganz: Antwort vorher, danach startet RD2 neu */
        DWORD z = TickCount(); ok2(0, 0, A_OK); while (TickCount() - z < 1500) { raus(); TaskYield(); }
        trennen(0); r = RunDos(sprog, sarg, RD_DOS_VOLL);
    } else { SetLastError(0); r = RunDos(sprog, sarg, RD_DOS_KEEP); ezeit = TickCount(); if (r == 0xFFFF && LastError()) nein(LastError()); else ok2(0, r, A_OK); }
    if (alt[0]) DirChange(alt);
}
static void dfehler(WORD e) { datzu(); dfehl = 1; dferr = e ? e : RD_ERR_DISK; nein(dferr); }
static void schreib(void) { if (pn && !dfehl) { if (FileWrite(dat, pu, pn) != pn) dfehler(LastError() ? LastError() : RD_ERR_FULL); } pn = 0; }
static void daten(BYTE *p, WORD n)
{
    WORD i;
    if (dfehl) return;
    if (n > DMAX || dl + n > dsoll) { dfehler(F_PRUEF); return; }
    dcrc = CrcRechne(dcrc, p, n); dl += n; if (dsha) s_da(&ds, p, n);
    for (i = 0; i < n; i++) pu[pn + i] = p[i];
    if ((pn += n) > PUF - DMAX) schreib();
}
static void fertig(void)
{
    WORD r; static BYTE m[32];
    schreib();
    if (dfehl) { arbeit = T_NICHTS; return; }     /* Fehler ist schon gemeldet */
    r = FileClose(dat); dat = -1; arbeit = T_NICHTS;
    if (r) { datzu(); nein(r); return; }
    if (dsha) s_aus(&ds, m);
    if (dl != dsoll || ~dcrc != dscrc || (dsha && verschieden(m, dhs, 32))) { datzu(); nein(F_PRUEF); sag(36, pfad); return; }
    if ((r = FileReplace(tmp, pfad)) != 0) { datzu(); nein(r); return; }
    tmp[0] = 0; ok2(dl, ~dcrc, A_OK); sag(35, pfad);
}
/* Waechter (WACHE, 28.12.2026): kommt so viele Sekunden kein gueltiger Befehl, startet der Zeitgeber-Interrupt den Rechner neu. Hilft, wenn RD2 steht
 * (Frage nach einer Diskette, haengendes Programm) und niemand davor sitzt. Steckt DOS gerade in einem Zugriff, wartet er bis zu 30 s laenger. */
static volatile WORD wsoll, wrest; static WORD wnr, wspaet; static BYTE FAR *indos;
BYTE FAR *dosmerk(void);
#pragma aux dosmerk = "push es" "mov ah,34h" "int 21h" "mov dx,es" "pop es" value [dx bx] modify [ax cx];
void kick(void);                                  /* wie RDEIN.C: Tastaturbaustein zieht RESET (AT), sonst Sprung ins BIOS (XT) */
#pragma aux kick = "cli" "mov al,0FEh" "out 64h,al" "xor cx,cx" "w1: loop w1" "w2: loop w2" "db 0EAh,0,0,0FFh,0FFh" modify [ax cx];
static void RDAPI __loadds wacht(void)
{
    if (!wsoll || (wrest && --wrest)) return;
    if ((indos[0] || indos[-1]) && ++wspaet < 30) return;
    *(WORD FAR *)0x00400072UL = 0x1234; kick();
}
static void fuettern(void) { wrest = wsoll; wspaet = 0; }
static void befehl(BYTE art, BYTE *p, WORD n)
{
    WORD i; char t[12];
    if (arbeit == T_SENDEN) {
        if (art == B_DATEN) { daten(p, n); return; }
        if (art == B_FERTIG) { fertig(); return; }
        if (art == B_ABBRUCH) { datzu(); arbeit = T_NICHTS; ok(); return; }
        datzu(); arbeit = T_NICHTS;
    }
    switch (art) {
    case B_INFO: info(); return;
    case B_TASKS: tasks(); return;
    case B_NICHTS: case B_ABBRUCH: ok(); return;
    case B_EINGABE:
        if (!n || n & 7) break;
        mcpy(ein, p, n); en = n / 2; ei = 0; naechst = TickCount(); arbeit = T_EINGABE; TimerSet(fe, 2, 20); return;
    case B_LISTE:
        if ((i = pf(p, n)) != 0) { nein(i); return; }
        i = FileFindFirst((char *)p, FA_DIR | FA_HIDDEN | FA_SYSTEM | FA_RDONLY, &fd);
        if (i && i != RD_ERR_NOTFOUND) { nein(i); return; }
        fnoch = (BYTE)!i; dl = 0; arbeit = T_LISTE; return;
    case B_HOLEN: case B_PRUEFEN:
        if ((i = pf(p, n)) != 0) { nein(i); return; }
        scpy(pfad, (char *)p, sizeof pfad);
        if (!lesauf(pfad)) { nein(LastError()); return; }
        dl = 0; dcrc = 0xFFFFFFFFUL; pn = pi = 0; arbeit = (BYTE)(art == B_HOLEN ? T_HOLEN : T_PRUEFEN); sag(34, pfad); return;
    case B_SENDEN:
        if ((i = n < 10 ? F_PFAD : pf(p + 8, (WORD)(n - 8))) != 0) { nein(i); return; }
        i = slen((char *)p + 8) + 9; dsha = (BYTE)(n == i + 32); if (dsha) { mcpy(dhs, p + i, 32); s_an(&ds); } else if (n != i) { nein(F_PFAD); return; }
        dsoll = *(DWORD *)p; dscrc = *(DWORD *)(p + 4); scpy(pfad, (char *)p + 8, sizeof pfad); dl = 0; dcrc = 0xFFFFFFFFUL; pn = 0; dfehl = 0;
        i = FileAttr(pfad, 0, 0); if (i != 0xFFFF && i & (FA_DIR | FA_RDONLY)) { nein(RD_ERR_WPROT); return; }
        if ((i = FileBeside(pfad, tmp)) != 0) { tmp[0] = 0; nein(i); return; }
        if ((dat = FileCreate(tmp, 0)) < 0 || geraet(&dat)) { dat = -1; tmp[0] = 0; nein(LastError()); return; }
        arbeit = T_SENDEN; sag(34, pfad); ok(); return;
    case B_LOESCHEN: case B_ORDNER: case B_ORDNERWEG:
        if ((i = pf(p, n)) != 0) { nein(i); return; }
        sag(32, (char *)p); SetLastError(0);
        i = art == B_LOESCHEN ? FileDelete((char *)p) : art == B_ORDNER ? DirMake((char *)p) : DirRemove((char *)p); erg(i); return;
    case B_UMBENENNEN:
        { WORD e = pf(p, n); i = slen((char *)p) + 1; if (e || (e = pf(p + i, (WORD)(n - i))) != 0) { nein(e); return; } }
        sag(32, (char *)p); erg(FileRename((char *)p, (char *)p + i)); return;
    case B_START:
        if ((i = n < 4 ? F_PFAD : pf(p + 1, (WORD)(n - 1))) != 0) { nein(i); return; }
        i = slen((char *)p + 1) + 2; if (i >= n || p[n - 1]) { nein(F_PFAD); return; }
        sfl = p[0]; scpy(sprog, (char *)p + 1, sizeof sprog); scpy(sarg, (char *)p + i, sizeof sarg);
        if (verboten(sprog) || verboten(sarg)) { nein(F_VERBOT); sag(40, sprog); return; }
        arbeit = T_START; return;                 /* erst aus der Nachrichtenschleife: RunDos haelt alles an */
    case B_BEENDEN:
        if (n != 1 || p[0] > 2) break;
        endart = p[0]; arbeit = T_ENDE; vzeit = 0; naechst = TickCount(); if (ls) NetClose(ls); ls = 0; netz = N_AUS;   /* ab jetzt kommt niemand mehr dazwischen */
        ok(); zahl(t, endart, sizeof t); sag(41, t); return;
    case B_WACHE:
        if (n != 2 || ((i = *(WORD *)p) != 0 && (i < 10 || i > 3600))) break;
        if (!wnr) { indos = dosmerk(); wnr = TaktSet(wacht, 146); }   /* etwa jede Sekunde */
        if (!wnr) { nein(RD_ERR_NOMEM); return; }
        wsoll = 0; wrest = i; wspaet = 0; wsoll = i; zahl(t, i, sizeof t); sag(43, t); ok(); return;
    case B_TASKENDE:
        if (n != 2) break;
        i = *(WORD *)p; if (!i || i == TaskSelf()) { nein(F_VERBOT); return; }
        { TASKINFO ti; HTASK h; for (h = TaskFirst(&ti); h && h != i; h = TaskNext(h, &ti)) ; if (!h) { nein(RD_ERR_NOTFOUND); return; } }
        TaskKill(i, 0xFFFD); ok(); return;
    }
    nein(F_BEFEHL);
}
static void auswerten(void)                       /* ein ganzer, geprueft richtiger Rahmen in rb */
{
    BYTE art = rb[2], *p = rb + 6; static BYTE m[32]; WORD n = *(WORD *)(rb + 4);
    ezeit = TickCount();
    if (!(arbeit == T_SENDEN && art == B_DATEN)) folge = rb[3];
    if (verb == V_ANMELD) { if (art == B_ANMELD) anmelden(p, n); else { nein(F_ANMELD); trennen(33); } return; }
    if (art != B_DATEN) {                         /* jeder Befehl traegt eine Pruefsumme mit Sitzungsschluessel und Zaehler */
        if (n < MACL) { nein(F_ANMELD); trennen(33); return; }
        n -= MACL; m_an(ks); s_da(&ma, "B", 1); s_da(&ma, &mzahl, 4); s_da(&ma, &art, 1); s_da(&ma, p, n); m_aus(ks, m); mzahl++;
        if (verschieden(m, p + n, MACL)) { nein(F_ANMELD); trennen(33); return; }
    } else if (arbeit != T_SENDEN) return;        /* Rest nach einem Fehler */
    fuettern(); p[n] = 0; befehl(art, p, n);
}
static void lesen(void)
{
    WORD n, soll, r = 0;
    while (hc && r < 12 && frei() && (arbeit == T_NICHTS || arbeit == T_SENDEN || arbeit == T_HOLEN)) {
        soll = 6;
        if (rl >= 6) {
            soll = *(WORD *)(rb + 4);             /* erst die Laenge pruefen, dann rechnen: FFF6h + 10 waere 0 */
            if (rb[0] != 'R' || rb[1] != 'F' || soll > RMAX - 12) { nein(F_BEFEHL); trennen(33); return; }
            soll += 10;
        }
        if (rl < soll) { if (!(n = NetRecv(hc, rb + rl, (WORD)(soll - rl)))) return; rl += n; continue; }
        if (~CrcRechne(0xFFFFFFFFUL, rb, (WORD)(soll - 4)) != *(DWORD *)(rb + soll - 4)) { nein(F_PRUEF); trennen(33); return; }
        rl = 0; r++;
        if (arbeit == T_HOLEN) { if (rb[2] == B_ABBRUCH) { datzu(); arbeit = T_NICHTS; } else { trennen(33); return; } }
        auswerten();
    }
}
/* ---------------- laufende Arbeit ---------------- */
static void weiter(void)
{
    WORD n, i, r = 0; BYTE *p = ab + 6;
    if (hc && !frei() && arbeit != T_EINGABE) { if (arbeit != T_ENDE) return; }
    if (arbeit == T_HOLEN) { lesen(); if (arbeit != T_HOLEN || !frei()) return; }   /* Abbruch kommt auch durch, wenn der Ausgang nie leer steht */
    switch (arbeit) {
    case T_EINGABE:
        if ((long)(TickCount() - naechst) < 0) return;
        if (ei < en) {
            n = ein[ei];
            if (n == E_PAUSE) { naechst = TickCount() + ein[ei + 1]; ei += 4; ezeit = TickCount(); return; }
            r = n ? einspeisen(n, ein[ei + 1], ein[ei + 2], ein[ei + 3]) : F_BEFEHL;
            if (r == RD_ERR_BUSY) return;         /* Tastaturpuffer voll: gleich noch einmal */
            if (r) { arbeit = T_NICHTS; TimerKill(fe, 2); nein(r); return; }
            ei += 4; naechst = TickCount() + 25; ezeit = TickCount(); return;
        }
        arbeit = T_NICHTS; TimerKill(fe, 2); ok(); return;
    case T_LISTE:
        for (n = 0; fnoch && n < DMAX - 24; ) {
            p[n] = fd.attr; *(WORD *)(p + n + 1) = fd.zeit; *(WORD *)(p + n + 3) = fd.datum; *(DWORD *)(p + n + 5) = fd.groesse; n += 9;
            for (i = 0; fd.name[i]; i++) p[n++] = fd.name[i]; p[n++] = 0; dl++;
            fnoch = (BYTE)!FileFindNext(&fd);
        }
        ezeit = TickCount();
        if (n) rahmen(A_DATEN, n); else { arbeit = T_NICHTS; ok2(dl, 0, A_ENDE); }
        return;
    case T_HOLEN: case T_PRUEFEN:
        do {
            ezeit = TickCount();
            if (pi >= pn) {
                pi = 0; SetLastError(0); pn = FileRead(dat, pu, PUF);
                if (pn == 0xFFFF || (!pn && LastError())) { i = LastError(); datzu(); arbeit = T_NICHTS; nein(i ? i : RD_ERR_DISK); return; }
                if (!pn) { datzu(); arbeit = T_NICHTS; ok2(dl, ~dcrc, A_ENDE); return; }
                dcrc = CrcRechne(dcrc, pu, pn); dl += pn;
                if (arbeit == T_PRUEFEN) { pi = pn; return; }
            }
            n = pn - pi; if (n > DMAX) n = DMAX;
            for (i = 0; i < n; i++) p[i] = pu[pi + i];
            pi += n; rahmen(A_DATEN, n);
        } while (frei() && ++r < 8);
        return;
    case T_START: programm(); return;
    case T_ENDE:
        if (TickCount() - naechst < 800) return;  /* Antwort soll noch hinaus */
        arbeit = T_NICHTS; trennen(0); if (ls) { NetClose(ls); ls = 0; } netz = N_AUS;
        InputSend(IS_ENDE, 0, 0, 0); ProfileSave();
        if (endart == 1) { SetLastError(0); if (RunDos("", "", RD_DOS_NEU) == 0xFFFF && LastError()) netz_neu(); return; }   /* geht der Neustart nicht: weiter erreichbar */
        neustart = (BYTE)(endart == 2); ExitRD(0); return;
    }
}
/* ---------------- Netz ---------------- */
static void lauschen(void)
{
    char t[30];
    if (!(ls = NetListen(fe, port, NO_TCP))) { netz = N_WARTE; warten = 10; return; }
    netz = N_LAUSCHT; t[0] = 0; ipanh(t, NetLocalIP(), sizeof t); scat(t, ":", sizeof t); zanh(t, port, sizeof t); sag(3, t);
}
static void takt(void)                            /* jede Sekunde */
{
    WORD e;
    if (arbeit) fuettern();                       /* Auftrag laeuft noch */
    if (arbeit == T_ENDE) return;
    if (verb && NetState(hc) != NS_OPEN && arbeit != T_START) trennen(42);
    if (verb && !arbeit && TickCount() - ezeit > (verb == V_DA ? 60000UL : 15000UL)) trennen(42);
    if (verb && arbeit && arbeit != T_START && TickCount() - ezeit > 90000UL) trennen(42);
    switch (netz) {
    case N_WARTE:
        if (warten) { warten--; return; }
        if ((e = NetStart(fe)) == 0) { netz = N_START; zeit = 0; InvalidateRect(fe, 0, TRUE); return; }
        if (e == RD_ERR_NOTFOUND && !rdnet) {      /* kein Paketreiber: RDNET laedt ihn (wie UHR); stellt die Uhr gerade das Netz, tut die es schon */
            char p[80]; WORD i;
            rdnet++; warten = 6; if (ProfileGetInt(ini, "Netz", "Zeit", 0) && zeit++ < 1) { rdnet = 0; return; }
            scpy(p, ini, sizeof p); i = slen(p); p[i - 7] = 0; scat(p, "RDNET.EXE", sizeof p); TaskExec(p, "LS", SW_SHOW); return;
        }
        warten = 15; sag(4, 0); return;
    case N_START:
        if (NetLocalIP()) { lauschen(); return; }
        if (++zeit > 60) { netz = N_WARTE; warten = 15; sag(4, 0); }
        return;
    case N_LAUSCHT:
        if (NetState(ls) == NS_OPEN && NetLocalIP()) return;
        trennen(42); if (ls) NetClose(ls); ls = 0; netz = N_WARTE; warten = 3; rdnet = 0; sag(4, 0); return;
    }
}
static void malen(void)
{
    PAINT ps; HDC d; short y = 3; char t[90];
    d = BeginPaint(fe, &ps); SetBkMode(d, BK_TRANSPARENT); SetTextColor(d, C_BLACK);
    if (netz == N_LAUSCHT) { scpy(t, StrGet(hi, 3), sizeof t); ipanh(t, NetLocalIP(), sizeof t); scat(t, ":", sizeof t); zanh(t, port, sizeof t); }
    else scpy(t, StrGet(hi, !hatk ? 5 : netz == N_START ? 6 : 4), sizeof t);
    TextOut(d, 4, y, t, -1); y += zh + 2;
    scpy(t, StrGet(hi, 7), sizeof t); if (gegen == 0xFFFFFFFFUL) scat(t, "?", sizeof t); else if (gegen) ipanh(t, gegen, sizeof t); else scat(t, StrGet(hi, 8), sizeof t);
    TextOut(d, 4, y, t, -1); y += zh + 2;
    scpy(t, StrGet(hi, verb == V_DA ? 9 : verb ? 11 : lip ? 13 : 10), sizeof t); if (verb) ipanh(t, rip, sizeof t);
    else if (lip) { ipanh(t, lip, sizeof t); scat(t, ", ", sizeof t); zanh(t, lzeit >> 8, sizeof t); scat(t, (lzeit & 0xFF) < 10 ? ":0" : ":", sizeof t); zanh(t, lzeit & 0xFF, sizeof t); }
    TextOut(d, 4, y, t, -1); y += zh + 2;
    TextOut(d, 4, y, letzt, -1);
    EndPaint(fe, &ps);
}
static DWORD proc1(HWND w, WORD msg, WORD p1, DWORD p2)
{
    switch (msg) {
    case M_PAINT: malen(); return 0;
    case M_TIMER: if (p1 == 1) takt(); weiter(); lesen(); return 0;
    case M_NETSTATE: if (netz == N_START) { if (p1 == NS_OPEN) lauschen(); else { netz = N_WARTE; warten = 15; sag(4, 0); } } return 0;
    case M_NETACCEPT: if (LOWORD(p2) == ls && ls) { annehmen(p1); lesen(); } else NetClose(p1); return 0;
    case M_NETDATA: case M_NETSEND: if (p1 == hc && hc) { weiter(); lesen(); weiter(); } return 0;
    case M_NETCLOSED: if (p1 == hc && hc) { lesen(); if (hc) trennen(42); } else if (p1 == ls && ls) { ls = 0; netz = N_WARTE; warten = 3; } return 0;
    case M_USER: weg = 0; weiter(); lesen(); TaskYield(); return 0;   /* andere Programme zwischendurch */
    case M_COMMAND:
        if (p1 == CM_EIN) einstellen(); else if (p1 == CM_TRENN) trennen(42); else if (p1 == CM_ENDE) PostMessage(w, M_CLOSE, 0, 0);
        return 0;
    case M_MENUOPEN: MenuEnable(mn, CM_TRENN, verb != V_KEINE); return 0;
    case M_CLOSE:                                 /* Alt+F4 aus der Ferne sperrte den Bediener aus: fragen, vorgewaehlt ist Nein */
        if (netz != N_AUS) { WORD r; if (fragt) return 0; fragt = 1; r = MsgBox(w, StrGet(hi, 12), StrGet(hi, 1), MB_YESNO | MB_WARN | MB_DEFNO); fragt = 0; if (r != ID_YES) return 0; }
        trennen(42); if (ls) NetClose(ls); ls = 0; netz = N_AUS; DestroyWindow(w); return 0;
    case M_DESTROY: PostQuit(0); return 0;
    }
    return DefWindowProc(w, msg, p1, p2);
}
static DWORD RDAPI proc(HWND w, WORD msg, WORD p1, DWORD p2)
{
    DWORD r;
    if (!fe) fe = w;
    r = proc1(w, msg, p1, p2);
    /* Dateien: ohne auf den Zeitgeber zu warten. Hier und nicht in RdMain: so geht es auch weiter, solange Einstellungen oder Rueckfrage offen sind */
    if (arbeit && arbeit != T_EINGABE && arbeit != T_ENDE && arbeit != T_SENDEN && (!hc || frei()) && !weg) weg = (BYTE)PostMessage(fe, M_USER, 0, 0);
    return r;
}
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WNDCLASS wc; MSG m; HDC d; short W, H, b, h; SYSINFO si; TASKINFO ti, ich; HTASK t; HWND vor = GetActive(); WORD i;
    (void)show; hi = inst;
    KernInfo(&si); scpy(ini, si.home, 70); i = slen(ini); if (i && ini[i - 1] != '\\') scat(ini, "\\", sizeof ini); scpy(kdat, ini, sizeof kdat); scat(ini, "RD2.INI", sizeof ini); scat(kdat, "RDFERN.KEY", sizeof kdat);
    if (cmd && gr(cmd[0]) == 'A' && !cmd[1]) { selbst = 1; if (ProfileGetInt(ini, sek, "An", 0) != 1) return 0; }   /* nur, wenn ausdruecklich eingeschaltet */
    for (t = TaskFirst(&ti); t; t = TaskNext(t, &ti)) if (t == TaskSelf()) ich = ti;
    for (t = TaskFirst(&ti); t; t = TaskNext(t, &ti)) if (t != TaskSelf() && gleich(ti.name, ich.name)) {   /* laeuft schon: sein Fenster nach vorn, auch aus der Ablage */
        static char a[40], n[40]; HWND w = 0; if (selbst) return 0; scpy(a, StrGet(inst, 1), sizeof a);
        while ((w = GetChild(0, w)) != 0) if (GetWindowText(w, n, sizeof n), gleich(n, a)) { ShowWindow(w, SW_RESTORE); SetActive(w); DbgPrint("RDFERN: Fenster nach vorn"); break; }
        return 0;
    }
    if (!(hp = MemAlloc(PUF, MEM_MOVABLE)) || !(pu = (BYTE FAR *)MemLock(hp))) return 1;
    DiskAsk(FALSE); CrcInit(); lies();           /* fehlende Diskette: Fehler an den Bediener statt Frage am Rechner */
    wc.name = "RdFern"; wc.proc = proc; wc.stil = 0; wc.daten = 0; wc.inst = inst; wc.symbol = 0; wc.hinter = RD_DEFAULT;
    RegisterClass(&wc);
    d = GetDC(0); W = GetCaps(d, CAPS_W); H = GetCaps(d, CAPS_H); zh = GetCaps(d, CAPS_TEXTH); b = (short)(TextWidth(d, "M", 1) * 40); ReleaseDC(0, d);
    if (b > W) b = W; h = (short)(6 * (zh + 2) + 14); if (h > H - 2 * zh) h = (short)(H - 2 * zh);
    fe = CreateWindow("RdFern", StrGet(inst, 1), WS_NORMAL | WS_VISIBLE, (short)(W - b), (short)(H - h), b, h, 0, 1, inst);
    if (!fe) { MemUnlock(hp); MemFree(hp); return 1; }
    mn = MenuLoad(inst, 1); MenuSet(fe, mn);
    if (selbst) { if (vor && IsWindow(vor)) SetActive(vor); } else SetFocus(fe);
    TimerSet(fe, 1, 1000); netz_neu(); DbgPrint("RDFERN: bereit");
    if (!hatk && !selbst) einstellen();
    while (GetMessage(&m)) DispatchMessage(&m);
    trennen(0); InputSend(IS_ENDE, 0, 0, 0);
    MenuFree(mn); MemUnlock(hp); MemFree(hp);
    if (neustart) {                               /* alle anderen sind mit ExitRD beendet; hoechstens 8 s warten */
        DWORD z = TickCount();
        while (TickCount() - z < 8000) { for (i = 0, t = TaskFirst(&ti); t; t = TaskNext(t, &ti)) i++; if (i < 2) break; TaskYield(); }
        SysReset();
    }
    return 0;
}
