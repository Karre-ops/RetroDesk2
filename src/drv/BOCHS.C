/* BOCHS.C - Kartentreiber (Fassung 2) fuer die Bochs-VBE-Karte (QEMU -vga std, Bochs, VirtualBox), 21.12.2026.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
 * Keine 2D-Einheit: kf = 0, RDFB.MOD zeichnet alles in Software. Gerade das soll dieser Treiber pruefen.
 * Register ueber Index 1CEh / Daten 1CFh (Kennung B0C0h..B0C5h), Modus und Bank direkt, ohne INT 10h.
 * Modi 640x480, 800x600, 1024x768 je in 8, 16 (565) und 32 Bit. */
#include <i86.h>
#include <conio.h>
#include <string.h>
#include "RD2DRV.H"
#include "HWB.H"
#pragma intrinsic(inpw, outpw)

#define IDX 0x1CE
#define DAT 0x1CF
enum { B_ID, B_XRES, B_YRES, B_BPP, B_ENABLE, B_BANK, B_VIRTW, B_VIRTH, B_XOFF, B_YOFF, B_MEM64K };
static WORD rd(WORD i) { outpw(IDX, i); return inpw(DAT); }
static void wr(WORD i, WORD v) { outpw(IDX, i); outpw(DAT, v); }

static const KMODE mo[] = {
    { 640, 480, 8, 640, 0, 0, 0, 0, 0, 0, 0 },
    { 800, 600, 8, 800, 0, 0, 0, 0, 0, 0, 1 },
    { 1024, 768, 8, 1024, 0, 0, 0, 0, 0, 0, 2 },
    { 640, 480, 16, 1280, 11, 5, 5, 6, 0, 5, 3 },      /* 565 */
    { 800, 600, 16, 1600, 11, 5, 5, 6, 0, 5, 4 },
    { 1024, 768, 16, 2048, 11, 5, 5, 6, 0, 5, 5 },
    { 640, 480, 32, 2560, 16, 8, 8, 8, 0, 8, 6 },      /* 0RGB */
    { 800, 600, 32, 3200, 16, 8, 8, 8, 0, 8, 7 },
    { 1024, 768, 32, 4096, 16, 8, 8, 8, 0, 8, 8 },
};
#define NM (sizeof mo / sizeof mo[0])
static WORD id, mem64;

static WORD RDEXPORT k_init(WORD param)
{
    (void)param;
    id = rd(B_ID);
    if (id < 0xB0C0 || id > 0xB0C5) return RD_ERR_NOTSUP;
    mem64 = id >= 0xB0C2 ? rd(B_MEM64K) : 0;   /* Bildspeicher in 64 KB (aeltere Kennungen kennen das Register nicht) */
    if (!mem64 || mem64 > 0x400) mem64 = 64;     /* dann 4 MB annehmen */
    return 0;
}
static void RDEXPORT k_done(void) { }
static void RDEXPORT k_info(KARTEINFO FAR *ki)
{
    _fmemset(ki, 0, sizeof *ki);
    _fmemcpy(ki->chip, "Bochs VBE", 10);
    ki->speicher = (DWORD)mem64 << 16;
}
static WORD RDEXPORT k_modes(KMODE FAR *m, WORD max)
{
    WORD i, n = 0;
    for (i = 0; i < NM && n < max; i++)
        if ((DWORD)mo[i].zeile * mo[i].h <= (DWORD)mem64 << 16) m[n++] = mo[i];
    return n;
}
static WORD RDEXPORT k_setmode(WORD nr)
{
    const KMODE *m;
    if (nr >= NM) return RD_ERR_NOTSUP;
    m = &mo[nr];
    wr(B_ENABLE, 0);
    wr(B_XRES, m->w); wr(B_YRES, m->h); wr(B_BPP, m->bpp);
    wr(B_VIRTW, m->w); wr(B_XOFF, 0); wr(B_YOFF, 0);
    wr(B_ENABLE, 0x01);                        /* an, Fenster bei A000h (ohne linearen Bildspeicher) */
    wr(B_BANK, 0);
    return 0;
}
static void RDEXPORT k_textmode(void) { wr(B_ENABLE, 0); }   /* RDFB schaltet danach mit INT 10h den Textmodus ein */
static void RDEXPORT k_neu(void) { }
static void RDEXPORT k_bank(WORD n) { wr(B_BANK, n); }

static KARTE tab = {
    { { 'R', 'D', 'R', 'V' }, DRV_KARTE, 0x0200, sizeof(KARTE), "Bochs VBE", k_init, k_done },
    k_info, k_modes, k_setmode, k_textmode, k_neu,
    0xA000, 64, k_bank,
    0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0
};
FARPROC RDEXPORT DrvTab(void) { return (FARPROC)(void FAR *)&tab; }
/* Suche: 1CEh/1CFh gehoeren auf manchem alten Rechner einer anderen Karte (Erweiterungsregister von ATI), deshalb wird dort nur
 * geschrieben, wenn das PCI-BIOS eine Karte nennt, die diese Register hat. Ohne PCI: Karte=BOCHS.DRV von Hand eintragen. */
WORD pcida(void);                                 /* 1 = PCI-BIOS vorhanden */
#pragma aux pcida = "push bp" "mov ax,0B101h" "xor dx,dx" "xor di,di" "int 1Ah" "pop bp" "mov ax,0" "jc l1" "or ah,ah" "jnz l1" \
    "cmp dx,4350h" "jne l1" "inc ax" "l1:" value [ax] modify [bx cx dx si di es]
WORD pcifind(WORD ger, WORD hst);                 /* 1 = Geraet gefunden */
#pragma aux pcifind = "push bp" "mov ax,0B102h" "xor si,si" "int 1Ah" "pop bp" "mov al,0" "jc l2" "or ah,ah" "jnz l2" "inc ax" "l2:" "mov ah,0" \
    parm [cx] [dx] value [ax] modify [bx cx dx si di es]
static BYTE bekannt(void)                         /* QEMU/Bochs, VirtualBox, QEMU mit QXL, virtio, VMware-Grafik */
{
    static const WORD k[5][2] = { { 0x1234, 0x1111 }, { 0x80EE, 0xBEEF }, { 0x1B36, 0x0100 }, { 0x1AF4, 0x1050 }, { 0x15AD, 0x0405 } }; WORD i;
    if (pcida()) for (i = 0; i < 5; i++) if (pcifind(k[i][1], k[i][0])) return 1;
    return 0;
}
static WORD RDEXPORT k_pruefe(char FAR *t, WORD n)
{
    WORD i;
    if (n) *t = 0;
    if (!bekannt()) return RD_ERR_NOTFOUND;
    i = rd(B_ID);
    if (i < 0xB0C0 || i > 0xB0C5) return RD_ERR_NOTFOUND;
    if (n > 10) _fmemcpy(t, "Bochs VBE", 10);
    return 0;
}
HWK_ANF(2)
    HWK_PCI(0x1234, 0x1111, HT_EMULATOR), HWK_PCI(0x80EE, 0xBEEF, HT_UNGEPRUEFT)
HWK_ENDE
HWB3(HB_GRAFIK, HE_SICHER, HF_386, "Bochs VBE (QEMU, VirtualBox)", "System", "Karte", "BOCHS.DRV", k_pruefe, HV_KEINE, 0, 0)
