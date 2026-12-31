/* RDENDE.MOD - Rechner neu starten oder ausschalten (30.12.2026, docs/SPEC.md): SysReset, SysAus aus RD2.LIB laden es. Vorher ExitRD.
 * Hoechstens 1024 Bytes: die Systemdiskette (360 KB) hat nicht mehr Platz. Zuerst alles auf den Datentraeger, auch der Schreibpuffer von SMARTDRV.
 * Ausschalten ueber APM ab 1.1; geht es nicht (8088, AT-Netzteil), sagt ein Text, dass ausgeschaltet werden darf, und Eingabe startet neu.
 * SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING */
#include "RD2.H"
#define BDAW(o) (*(volatile WORD FAR *)(0x00400000UL + (o)))
void d21(void);                                   /* DOS-Puffer, dann SMARTDRV */
#pragma aux d21 = "push bp" "push ds" "push es" "mov ah,0Dh" "int 21h" "mov ax,4A10h" "mov bx,1" "int 2Fh" "pop es" "pop ds" "pop bp" modify [ax bx cx dx si di];
WORD usb_da(void);                                /* RDUSB.SYS: Zahl der Einheiten, 0 = nicht geladen */
#pragma aux usb_da = "push bp" "push ds" "push es" "mov ax,0D500h" "xor bx,bx" "xor cx,cx" "xor dx,dx" "int 2Fh" "pop es" "pop ds" "pop bp" "cmp al,0FFh" "jne u0" "cmp bx,5552h" "jne u0" "mov al,dh" "xor ah,ah" "jmp short u1" "u0: xor ax,ax" "u1:" value [ax] modify [bx cx dx si di];
void usb_aus(WORD n);
#pragma aux usb_aus = "push bp" "push ds" "push es" "mov ax,0D503h" "int 2Fh" "pop es" "pop ds" "pop bp" parm [bx] modify [ax cx dx si di];
void kick(void);                                  /* Tastaturbaustein zieht RESET (AT), sonst Sprung ins BIOS (XT) */
#pragma aux kick = "cli" "mov al,0FEh" "out 64h,al" "xor cx,cx" "w1: loop w1" "w2: loop w2" "db 0EAh,0,0,0FFh,0FFh" modify [ax cx];
WORD apm(WORD ax, WORD bx, WORD cx);              /* BX danach, 0 = Fehler */
#pragma aux apm = "push bp" "push ds" "push es" "stc" "int 15h" "pop es" "pop ds" "pop bp" "jnc a1" "xor bx,bx" "a1:" parm [ax] [bx] [cx] value [bx] modify [ax cx dx si di];
void video(WORD ax);
#pragma aux video = "push bp" "push ds" "push es" "int 10h" "pop es" "pop ds" "pop bp" parm [ax] modify [ax bx cx dx si di];
void tty(char c);
#pragma aux tty = "push bp" "mov ah,0Eh" "mov bx,7" "int 10h" "pop bp" parm [al] modify [ax bx];
void maus0(void);                                 /* Maustreiber zuruecksetzen: sonst malt der Zeiger der Oberflaeche weiter */
#pragma aux maus0 = "push bp" "push ds" "push es" "xor ax,ax" "int 33h" "pop es" "pop ds" "pop bp" modify [ax bx cx dx si di];
BYTE taste(void);                                 /* wartet; 13 = Eingabe */
#pragma aux taste = "push bp" "xor ah,ah" "int 16h" "pop bp" value [al] modify [ah];
static void pause(WORD ms) { DWORD t = TickCount(); while (TickCount() - t < ms) TaskYield(); }
static void sichern(void)
{
    WORD i, n; ProfileSave(); d21(); for (n = usb_da(), i = 0; i < n; i++) usb_aus(i);
    pause(1500); d21();                           /* Schreibpuffer der Platte */
}
static WORD los(void) { BDAW(0x72) = 0x1234; kick(); return 0; }
static WORD RDEXPORT e_SysReset(void) { sichern(); DbgPrint("RDENDE: Neustart"); return los(); }
static WORD RDEXPORT e_SysAus(void)
{
    static const char de[] = "Sie k\x94nnen den Computer jetzt ausschalten.\r\nEnter: Neustart", en[] = "You can switch off the computer now.\r\nEnter: restart"; const char *p;
    sichern(); DbgPrint("RDENDE: Aus");
    if (apm(0x5300, 0, 0) == 0x504D) {            /* "PM" */
        apm(0x5301, 0, 0); apm(0x530E, 0, 0x0102); apm(0x5308, 1, 1); apm(0x530D, 1, 1); apm(0x5307, 1, 3); pause(3000);
    }
    if (*(DWORD FAR *)(0x33 * 4UL)) maus0();
    video((BDAW(0x10) & 0x30) == 0x30 ? 7 : 3); for (p = LangGet() == RD_LANG_EN ? en : de; *p; p++) tty(*p);
    while (taste() != 13) ; return los();
}
static void RDEXPORT ende(void) { }
static struct { WORD n; FARPROC f[3]; } ext = { 3, { (FARPROC)ende, (FARPROC)e_SysReset, (FARPROC)e_SysAus } };
void FAR * RDAPI RdModInit(void) { return &ext; }
