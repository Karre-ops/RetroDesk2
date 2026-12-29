/* TAKT32.C - Systemtakt fuer RD2/32 (PLAN_API 2b): Rueckrufe mit Teiler 1 und 8 ueber 2 s, TaktCount, BIOS-Uhr,
 * Warten in einer Schleife ohne API (Rueckrufe kommen im eigenen Code), TaktKill. Ergebnis ueber DbgHex, Ende mit 0. */
/* SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2_32.H"

static volatile WORD n1, n8;
/* 1 s ohne API rechnen, waehrend ein Segmentregister auf sel (LOW) steht: wie oft steht ploetzlich etwas anderes darin? Zeit: BIOS-Uhr ueber GS */
unsigned probe_es(unsigned sel);
#pragma aux probe_es = "push gs" "push es" "mov gs,ax" "mov es,ax" "mov esi,gs:[46Ch]" "xor edi,edi" \
    "l1: mov bx,es" "cmp bx,ax" "je l2" "inc edi" "mov es,ax" "l2: mov ebx,gs:[46Ch]" "sub ebx,esi" "cmp ebx,19" "jb l1" "pop es" "pop gs" parm [eax] value [edi] modify [ebx esi];
unsigned probe_fs(unsigned sel);
#pragma aux probe_fs = "push gs" "push fs" "mov gs,ax" "mov fs,ax" "mov esi,gs:[46Ch]" "xor edi,edi" \
    "l1: mov bx,fs" "cmp bx,ax" "je l2" "inc edi" "mov fs,ax" "l2: mov ebx,gs:[46Ch]" "sub ebx,esi" "cmp ebx,19" "jb l1" "pop fs" "pop gs" parm [eax] value [edi] modify [ebx esi];
unsigned probe_gs(unsigned sel);
#pragma aux probe_gs = "push gs" "mov gs,ax" "mov esi,gs:[46Ch]" "xor edi,edi" \
    "l1: mov bx,gs" "cmp bx,ax" "je l2" "inc edi" "mov gs,ax" "l2: mov ebx,gs:[46Ch]" "sub ebx,esi" "cmp ebx,19" "jb l1" "pop gs" parm [eax] value [edi] modify [ebx esi];
unsigned probe_ds(unsigned sel);
#pragma aux probe_ds = "push gs" "push ds" "mov gs,ax" "mov ds,ax" "mov esi,gs:[46Ch]" "xor edi,edi" \
    "l1: mov bx,ds" "cmp bx,ax" "je l2" "inc edi" "mov ds,ax" "l2: mov ebx,gs:[46Ch]" "sub ebx,esi" "cmp ebx,19" "jb l1" "pop ds" "pop gs" parm [eax] value [edi] modify [ebx esi];
static void RDAPI t1(void) { n1++; }
static void RDAPI t8(void) { n8++; }
short RDAPI RdMain(HINST inst, LPCSTR cmd, WORD show)
{
    WORD a, b, i; DWORD t0, b0, c0; volatile DWORD __far *bios = (volatile DWORD __far *)(BiosPtr() + 0x46C);   /* Speicherschutz: nur ueber LOW */
    (void)inst; (void)cmd; (void)show;
    a = TaktSet(t1, 1); b = TaktSet(t8, 8);
    DbgHex("TAKT32: Nummern", ((DWORD)a << 16) | b);
    c0 = TaktCount(); b0 = *bios; t0 = TickCount();
    while (TickCount() - t0 < 2000) TaskYield();
    DbgHex("TAKT32: ms", TickCount() - t0);
    DbgHex("TAKT32: Takte", TaktCount() - c0);
    DbgHex("TAKT32: BIOS", *bios - b0);
    DbgHex("TAKT32: Teiler1", n1); DbgHex("TAKT32: Teiler8", n8);
    i = n1; while ((WORD)(n1 - i) < 145) ;       /* ohne API: Rueckrufe im eigenen Code (1 s) */
    DbgPrint("TAKT32: Schleife ok");
    { unsigned sel = ((volatile WORD *)&bios)[2];   /* Selektor aus dem Zeiger (Versatz 32 Bit, dann Selektor); der Weg ueber __segment liefert hier den Versatz */
      DbgHex("TAKT32: Selektor", sel);
      DbgHex("TAKT32: GS falsch", probe_gs(sel)); DbgHex("TAKT32: ES falsch", probe_es(sel)); DbgHex("TAKT32: FS falsch", probe_fs(sel)); DbgHex("TAKT32: DS falsch", probe_ds(sel)); }   /* DS zuletzt: ging das schief, stuerzte das Programm hier ab */
    TaktKill(a); i = n1; t0 = TickCount(); while (TickCount() - t0 < 300) TaskYield();
    DbgHex("TAKT32: nach Kill", n1 - i);
    TaktKill(b);
    { JOYSTATE js; DbgHex("TAKT32: JoyRead", JoyRead(0, &js)); }   /* RD32.MOD traegt es ein: ohne Gameport 8, nicht 0 */
    DbgPrint("TAKT32: Ende");
    return 0;
}
