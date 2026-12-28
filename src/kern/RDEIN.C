/* RDEIN.MOD - Eingaben einspeisen und Neustart (API 2.8, 28.12.2026, docs/FERN.md): InputSend, SysReset aus RD2.LIB laden es.
 * Tasten kommen wie von INT 09h in den Tastaturpuffer des BIOS, Mausereignisse ruft es im Handler auf, den RDGDI beim Maustreiber
 * angemeldet hat: alles Weitere (Fokus, Menues, Meldungsfenster, Doppelklick, Kuerzel) ist derselbe Weg wie bei echten Eingaben. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#include "RD2ORD.H"

extern FARPROC FAR *_rd2api;
#define BDAB(o) (*(volatile BYTE FAR *)(0x00400000UL + (o)))
#define BDAW(o) (*(volatile WORD FAR *)(0x00400000UL + (o)))
void aus_(void); void an_(void);
#pragma aux aus_ = "cli"
#pragma aux an_ = "sti"
static WORD hz[2], hmaske;                        /* Handler: Offset, Segment */
static void hweg(WORD m, WORD o, WORD s);         /* Funktion 14h: Handler tauschen, alter nach hmaske und hz */
#pragma aux hweg = "push es" "mov es,bx" "mov ax,14h" "int 33h" "mov hmaske,cx" "mov hz,dx" "mov hz+2,es" "pop es" parm [cx] [dx] [bx] modify [ax bx cx dx si di];
static void setz(WORD x, WORD y);                 /* Funktion 4 */
#pragma aux setz = "push es" "push bp" "mov ax,4" "int 33h" "pop bp" "pop es" parm [cx] [dx] modify [ax bx cx dx si di];
static void ruf(WORD ev, WORD bt, WORD x, WORD y);
#pragma aux ruf = "push es" "push bp" "push ds" "call dword ptr hz" "pop ds" "pop bp" "pop es" parm [ax] [bx] [cx] [dx] modify [ax bx cx dx si di];

static WORD taste(WORD a, WORD ks)
{
    MSG m; WORD st = BDAW(0x80), en = BDAW(0x82), k, n; BYTE alt;
    if (st < 0x1E || en > 0x100 || en <= st || BDAW(0x1C) < st || BDAW(0x1C) >= en) { st = 0x1E; en = 0x3E; }   /* altes BIOS ohne diese Felder */
    aus_();
    k = BDAW(0x1C); n = k + 2; if (n >= en) n = st;
    if (n == BDAW(0x1A)) { an_(); return RD_ERR_BUSY; }
    BDAW(k) = a; BDAW(0x1C) = n;
    alt = BDAB(0x17); BDAB(0x17) = (BYTE)((alt & ~0x0F) | (ks & KS_SHIFT ? 2 : 0) | (ks & (KS_CTRL | KS_ALT)));
    an_();
    PostTask(TaskSelf(), M_NULL, 0, 0);           /* eigene Nachricht wartet: PeekMessage liest nur die Eingabe und schaltet nicht um */
    PeekMessage(&m, 0);
    aus_(); BDAB(0x17) = (BYTE)((BDAB(0x17) & 0xF0) | (alt & 0x0F)); an_();
    return 0;
}
static void scan(WORD s, WORD an)                 /* Taste halten/loslassen: KeyState(KS_SCAN), Umschalttasten */
{
    volatile BYTE FAR *t = (volatile BYTE FAR *)_rd2api[RDO_TASTEN]; BYTE b = (BYTE)(1 << (s & 7)), u = 0;
    s &= 0x7F;
    if (s == 0x2A) u = 2; else if (s == 0x36) u = 1; else if (s == 0x1D) u = 4; else if (s == 0x38) u = 8;
    aus_();
    if (an) { t[s >> 3] |= b; BDAB(0x17) |= u; } else { t[s >> 3] &= ~b; BDAB(0x17) &= ~u; }
    an_();
}
static WORD maus(WORD ev, WORD bt, WORD x, WORD y)
{
    SYSINFO si; WORD s, o, m; HDC d;
    KernInfo(&si); if (!si.maus) return RD_ERR_NOTSUP;
    if ((d = GetDC(0)) != 0) { s = GetCaps(d, CAPS_W); o = GetCaps(d, CAPS_H); ReleaseDC(0, d); x = (short)x < 0 ? 0 : x >= s ? s - 1 : x; y = (short)y < 0 ? 0 : y >= o ? o - 1 : y; }   /* wie der Maustreiber: nie ausserhalb des Schirms */
    aus_();
    hweg(0, 0, 0); aus_(); s = hz[1]; o = hz[0]; m = hmaske;
    if (!s || !m) { hweg(m, o, s); an_(); return RD_ERR_NOTSUP; }   /* Treiber ohne Funktion 14h oder kein Handler (Vollbild eines Programms) */
    hweg(m, o, s); aus_();
    setz(x, y); aus_();
    hz[1] = s; hz[0] = o; ruf(ev, bt, x, y);
    an_(); return 0;
}
static WORD RDEXPORT e_InputSend(WORD art, WORD a, WORD b, WORD c)
{
    static WORD unten; WORD k = 0; SYSINFO si;    /* unten: gehaltene Maustasten */
    if (art == IS_TASTE) return taste(a, b);
    if (art == IS_SCAN) { scan(a, b); return 0; }
    if (art == IS_AB || art == IS_AUF) {
        if (c < 1 || c > 3) return RD_ERR_HANDLE;
        KernInfo(&si); if (si.maus & 0x8000 && c < 3) c ^= 3;   /* Linkshaender: RDGDI tauscht noch einmal, gemeint ist die Bedeutung */
        k = 1 << (c - 1); if (art == IS_AB) unten |= k; else unten &= ~k;
        return maus(1 | (art == IS_AB ? 2 : 4) << (2 * (c - 1)), unten, a, b);
    }
    if (art == IS_MAUS) return maus(1, unten, a, b);
    if (art == IS_RAD) return maus(0x80, unten | c << 8, a, b);
    return RD_ERR_NOTSUP;
}
void d21(void);
#pragma aux d21 = "push bp" "push ds" "push es" "mov ah,0Dh" "int 21h" "pop es" "pop ds" "pop bp" modify [ax bx cx dx si di];
WORD usb_da(void);                                /* RDUSB.SYS: Zahl der Einheiten, 0 = nicht geladen */
#pragma aux usb_da = "push bp" "push ds" "push es" "mov ax,0D500h" "xor bx,bx" "xor cx,cx" "xor dx,dx" "int 2Fh" "pop es" "pop ds" "pop bp" "cmp al,0FFh" "jne u0" "cmp bx,5552h" "jne u0" "mov al,dh" "xor ah,ah" "jmp short u1" "u0: xor ax,ax" "u1:" value [ax] modify [bx cx dx si di];
void usb_aus(WORD n);
#pragma aux usb_aus = "push bp" "push ds" "push es" "mov ax,0D503h" "int 2Fh" "pop es" "pop ds" "pop bp" parm [bx] modify [ax cx dx si di];
void kick(void);                                  /* Tastaturbaustein zieht RESET (AT), sonst Sprung ins BIOS (XT) */
#pragma aux kick = "cli" "mov al,0FEh" "out 64h,al" "xor cx,cx" "w1: loop w1" "w2: loop w2" "db 0EAh,0,0,0FFh,0FFh" modify [ax cx];
static WORD RDEXPORT e_SysReset(void)             /* alles auf den Datentraeger, dann Warmstart (wie RDFORMAT, RDFDISK) */
{
    WORD i, n; DWORD t;
    ProfileSave(); d21();
    for (n = usb_da(), i = 0; i < n; i++) usb_aus(i);
    DbgPrint("RDEIN: Neustart");
    for (t = TickCount(); TickCount() - t < 1500; ) TaskYield();   /* Schreibpuffer der Platte */
    d21();
    BDAW(0x72) = 0x1234; kick();
    return 0;
}
static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)ende, (FARPROC)e_InputSend, (FARPROC)e_SysReset } };
void FAR * RDAPI RdModInit(void) { return &ext; }
