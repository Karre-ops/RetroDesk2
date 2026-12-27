; USBHDR.ASM - Kopf des DOS-Blocktreibers RDUSB.SYS (USB-Sticks), GPL v2 oder spaeter (09.12.2026).
; Geraetekopf, Strategie/Interrupt, eigener Stapel, INT-2Fh-Schnittstelle fuer RDUSB.EXE (AH=D5h),
; Unreal-Modus (FS mit 4 GB Grenze) fuer die Register der Controller oberhalb 1 MB.
; Alles liegt in einem Segment (DGROUP enthaelt _TEXT): CS = DS = SS im Treiber.
.386p
DGROUP group _TEXT, CONST, CONST2, _DATA, _BSS, BSSE, U_TEXT, U_END, O_TEXT, O_END, E_TEXT, E_END, X_TEXT, X_END, I_TEXT, I_END, ENDE
_TEXT segment para public use16 'CODE'
assume cs:DGROUP, ds:DGROUP
public _kopf, _anzahl, _rhp, _gdtr, _gdt, _alt2f, _treiberseg, _lwneu
extrn _dos_anfrage:near, _api2f:near, _erstlw:byte, _nein:byte

_kopf   dd -1                   ; naechster Treiber
        dw 0802h                ; Block, Open/Close/Removable (0800h), 32-Bit-Sektoren (0002h)
        dw strat
        dw intr
_anzahl db 2                    ; Einheiten (INIT setzt sie)
        db 'RDUSB  '
_rhp    dd 0
_treiberseg dw 0
dosss   dw 0
dossp   dw 0
_alt2f  dd 0
_lwneu  db 0                    ; /L:x: Laufwerke nach dem CONFIG.SYS verschieben (bei INT 2Fh AX=AE00h)
belegt  db 0                    ; Treiber laeuft (eigener Stapel belegt)
weiter  db 0                    ; danach an den alten INT-2Fh-Haken
cpuok   db 0                    ; 386 erkannt (erster Aufruf, INIT)
align 8
_gdt    dq 0
        dw 0FFFFh, 0, 9200h, 008Fh     ; 08h Daten, Basis 0, Grenze 4 GB
_gdtr   dw 15
        dd 0

strat proc far
    mov  word ptr cs:_rhp, bx
    mov  word ptr cs:_rhp+2, es
    ret
strat endp

; Bis zur Erkennung des Prozessors nur 8086-Befehle: der Treiber kann auch auf einem 8088 oder 286 in der CONFIG.SYS stehen.
.8086
intr proc far
    cmp  byte ptr cs:cpuok, 0
    je   pruef
    cmp  byte ptr cs:belegt, 0
    je   los
    push bx                         ; der Treiber arbeitet schon (Suche ueber INT 2Fh, Aufruf aus einem Interrupt): "nicht bereit"
    push es
    les  bx, cs:_rhp
    mov  word ptr es:[bx+3], 8102h
    pop  es
    pop  bx
    ret
pruef:
    push ax
    push bx
    push dx
    push ds
    push es
    pushf
    pop  ax
    and  ax, 0FFFh                  ; 8088: Bits 12 bis 15 bleiben 1; 286: Bits 12 bis 14 bleiben 0
    push ax
    popf
    pushf
    pop  ax
    and  ax, 0F000h
    cmp  ax, 0F000h
    je   alt
    mov  ax, 7000h
    push ax
    popf
    pushf
    pop  ax
    test ax, 7000h
    jz   alt
    xor  ax, ax                     ; IOPL und NT wieder 0
    push ax
    popf
    sti
    inc  byte ptr cs:cpuok
    pop  es
    pop  ds
    pop  dx
    pop  bx
    pop  ax
    jmp  short los
alt:sti
    push cs
    pop  ds
    mov  dx, offset DGROUP:altmsg
    mov  ah, 9
    int  21h
    les  bx, _rhp                   ; keine Einheiten, nichts resident
    xor  ax, ax
    mov  es:[bx+13], al
    mov  es:[bx+14], ax
    mov  es:[bx+16], cs
    mov  word ptr es:[bx+3], 100h
    pop  es
    pop  ds
    pop  dx
    pop  bx
    pop  ax
    ret
altmsg db 'RDUSB: braucht mindestens einen 386, nicht geladen.', 13, 10, '$'
.386p
los:
    pushf
    pushad
    push ds
    push es
    push fs
    push gs
    cli
    inc  cs:belegt
    mov  ax, cs
    mov  cs:dosss, ss
    mov  cs:dossp, sp
    mov  ss, ax
    mov  sp, offset _stapel_ende
    sti
    mov  ds, ax
    mov  es, ax
    cld
    call _dos_anfrage
    cli
    mov  ss, cs:dosss
    mov  sp, cs:dossp
    pop  gs
    pop  fs
    pop  es
    pop  ds
    popad
    dec  cs:belegt
    popf
    ret
intr endp

; INT 2Fh: AH = D5h -> api2f(Register auf dem eigenen Stapel), sonst weiter
public int2f_
int2f_ proc far
    cmp  ah, 0D5h
    je   i1
    cmp  ax, 0AE00h              ; COMMAND.COM vor einem Befehl: CONFIG.SYS ist durch
    jne  iw
    cmp  byte ptr cs:_lwneu, 0
    je   iw
    cmp  byte ptr cs:belegt, 0
    jne  iw
    mov  byte ptr cs:weiter, 1
    jmp  short i1
iw: jmp  dword ptr cs:_alt2f
voll:                               ; eine Suche laeuft schon: Kennung wie sonst, alles andere abweisen (D501h: 0 Sticks, D504h, D506h: CX = 0)
    cmp  al, 1
    mov  al, 0
    je   i2v
    mov  al, 0FFh
    mov  cx, 0
    ja   i2v
    mov  bx, 5552h
    mov  cx, 0101h
    mov  dl, cs:_erstlw
    mov  dh, cs:_nein
i2v:iret
i1: cli
    cmp  byte ptr cs:belegt, 0
    jne  voll
    inc  cs:belegt
    sti
    push ds
    push es
    push fs
    push gs
    pushad                       ; EDI ESI EBP ESP EBX EDX ECX EAX
    mov  bx, sp
    mov  cs:dosss, ss
    mov  cs:dossp, sp
    mov  ax, cs
    mov  ss, ax
    mov  sp, offset _stapel_ende
    mov  ds, ax
    cld
    push word ptr cs:dosss       ; Zeiger auf die Register (weit)
    push bx
    call _api2f
    add  sp, 4
    cli
    mov  ss, cs:dosss
    mov  sp, cs:dossp
    popad
    pop  gs
    pop  fs
    pop  es
    pop  ds
    dec  cs:belegt
    cmp  byte ptr cs:weiter, 0
    je   i2
    mov  byte ptr cs:weiter, 0
    jmp  dword ptr cs:_alt2f
i2: iret
int2f_ endp

; void unreal(void): FS mit Basis 0 und Grenze 4 GB (nur im Realmodus aufrufen)
public unreal_
unreal_ proc near
    pushf
    push eax
    push bx
    cli
    lgdt fword ptr cs:_gdtr
    mov  eax, cr0
    or   al, 1
    mov  cr0, eax
    jmp  short u1
u1: mov  bx, 8
    mov  fs, bx
    and  al, 0FEh
    mov  cr0, eax
    jmp  short u2
u2: xor  bx, bx
    mov  fs, bx
    pop  bx
    pop  eax
    popf
    ret
unreal_ endp
_TEXT ends

CONST segment word public use16 'DATA'
CONST ends
CONST2 segment word public use16 'DATA'
CONST2 ends
_DATA segment word public use16 'DATA'
_DATA ends
_BSS segment word public use16 'BSS'
public _stapel, _stapel_ende, _bss_ende
_stapel db 2048 dup (?)          ; gemessen hoechstens 558 Byte (QEMU, OHCI, vier Hubs hintereinander); Rest fuer fremde IRQs: Maus, Klang (16.12.2026)
_stapel_ende label byte
_BSS ends
BSSE segment word public use16 'BSS'
_bss_ende label byte
BSSE ends
; Code je Controller-Typ und INIT in eigenen Segmenten hinter dem BSS: fehlt der Typ (bzw. nach INIT), wird der Platz
; frei; fehlen die letzten, endet der residente Teil davor (10.12.2026)
U_TEXT segment byte public use16 'TYP'
public _u_anf
_u_anf label byte
U_TEXT ends
U_END segment byte public use16 'TYP'
public _u_end
_u_end label byte
U_END ends
O_TEXT segment byte public use16 'TYP'
public _o_anf
_o_anf label byte
O_TEXT ends
O_END segment byte public use16 'TYP'
public _o_end
_o_end label byte
O_END ends
E_TEXT segment byte public use16 'TYP'
public _e_anf
_e_anf label byte
E_TEXT ends
E_END segment byte public use16 'TYP'
public _e_end
_e_end label byte
E_END ends
X_TEXT segment byte public use16 'TYP'
public _x_anf
_x_anf label byte
X_TEXT ends
X_END segment byte public use16 'TYP'
public _x_end
_x_end label byte
X_END ends
I_TEXT segment byte public use16 'TYP'
public _i_anf
_i_anf label byte
I_TEXT ends
I_END segment byte public use16 'TYP'
public _i_end
_i_end label byte
I_END ends
ENDE segment para public use16 'ENDE'

ENDE ends
end
