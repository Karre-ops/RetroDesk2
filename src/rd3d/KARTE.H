/* KARTE.H - Hilfen fuer die 3D-Treiber von Karten: Ports, Interrupts, physischer Speicher (docs/RD3D.md), 23.12.2026.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
typedef long FIX;                                  /* 16.16 */
#define FX(n) ((FIX)((n) * 65536L))
#define TAKT (*(volatile WORD __far *)LOWP(0x46CUL))
static void outw(WORD p, WORD v);
#pragma aux outw = "out dx, ax" parm [dx] [ax];
static void outb(WORD p, BYTE v);
#pragma aux outb = "out dx, al" parm [dx] [al];
static BYTE inb(WORD p);
#pragma aux inb = "in al, dx" parm [dx] value [al];
DWORD aus_(void);
#pragma aux aus_ = "pushfd" "cli" "pop eax" value [eax];
void an_(DWORD f);
#pragma aux an_ = "push eax" "popfd" parm [eax];
typedef struct { DWORD edi, esi, ebp, res, ebx, edx, ecx, eax; WORD fl, es, ds, fs, gs, ip, cs, sp, ss; } RMR;
static WORD selneu(DWORD phys, DWORD n)            /* physischer Speicher als Selektor (geht in Modulen und mit Speicherschutz) */
{
    R32 r; DWORD lin; WORD s;
    r.eax = 0x0800; r.ebx = phys >> 16; r.ecx = phys & 0xFFFF; r.esi = n >> 16; r.edi = n & 0xFFFF; rd32_int31(&r); if (r.cf) return 0;
    lin = ((r.ebx & 0xFFFF) << 16) | (r.ecx & 0xFFFF); r.eax = 0x0000; r.ecx = 1; rd32_int31(&r); if (r.cf) return 0;
    s = (WORD)r.eax; r.eax = 0x0007; r.ebx = s; r.ecx = lin >> 16; r.edx = lin & 0xFFFF; rd32_int31(&r);
    if (!r.cf) { r.eax = 0x0008; r.ebx = s; r.ecx = (n - 1) >> 16; r.edx = (n - 1) & 0xFFFF; rd32_int31(&r); }
    if (r.cf) { r.eax = 0x0001; r.ebx = s; rd32_int31(&r); return 0; }
    return s;
}
static void selweg(WORD *s) { R32 r; if (*s) { r.eax = 0x0001; r.ebx = *s; rd32_int31(&r); *s = 0; } }
static DWORD lfbadr(WORD w, WORD h, WORD bpp)      /* physische Adresse des linearen Bildspeichers aus den Angaben zum VESA-Modus */
{
    static VESAMODE l[64]; static RMR m; R32 r; WORD n = ScreenVesaList(l, 64), i; BYTE *z = (BYTE *)&m; BYTE __far *mi = TB + TB_XBUF + rd32_xp;
    for (i = 0; i < n; i++) if (l[i].w == w && l[i].h == h && l[i].bpp == bpp) break;
    if (i == n) return 0;
    n = i; for (i = 0; i < sizeof m; i++) z[i] = 0;
    m.eax = 0x4F01; m.ecx = l[n].nr; m.es = (WORD)(rd32_tlin >> 4); m.edi = TB_XBUF + rd32_xp; BSTAPEL(&m); r.eax = 0x0300; r.ebx = 0x10; r.ecx = 0; r.edi = (DWORD)&m; rd32_int31(&r);
    return r.cf || (WORD)m.eax != 0x004F ? 0 : *(DWORD __far *)(mi + 0x28);
}
