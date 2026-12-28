; LADER.ASM - Lader des RD2-Kerns (RDLADER.SYS, installiert als KERNEL.SYS; docs/KERN32.md), GPL v2 oder spaeter.
; Der Startsektor (FreeDOS-Startcode, wie ihn RDSYS schreibt) laedt die Datei nach 0060:0000, BL = Laufwerk; sein BPB steht bei 1FE0:7C00.
; Hier: Prozessor und Speicher pruefen, nach oben umziehen, Schutzmodus-Kopien und Spruenge. Dateien suchen und auswaehlen: LADER.C.
; Alles liegt in einem Segment (CS = DS = ES = SS), auf 64 KB ausgerichtet: kein Lesepuffer ueberschreitet eine DMA-Grenze.
;   0000h Code, Daten, BSS | 6000h Lesepuffer, 32 KB (PUF in LADER.C) | E000h Stapel
cpu 386
KPHYS equ 110000h
segment _TEXT  use16 public align=16 class=CODE
segment CONST  use16 public align=2 class=DATA
segment CONST2 use16 public align=2 class=DATA
segment _DATA  use16 public align=2 class=DATA
segment _BSS   use16 public align=2 class=BSS
group DGROUP _TEXT CONST CONST2 _DATA _BSS
extern _lader, _edata, _end, _crctab
global _info, _i_boot, _i_ext, _i_conv, _i_len, _i_wahl, _bios13, _r_cx, _r_dx, _hoch, _tief, _crc, _a20an, _dpt, _startkern, _startdos, _fern

segment _TEXT
..start:
        jmp  short start
        db   'RD2L'
align 8
_info:                                  ; Uebergabe an den Kern, siehe K.H (KINFO)
_i_boot:
i_boot: dd 0
_i_ext:
i_ext:  dd 0
_i_conv:
i_conv: dd 0
_i_len: dd 0
_i_wahl:
        dd 0
        db   'KOPF'                     ; Laenge und Pruefsumme wie in K16.ASM, traegt tools/kernkopf.py ein; KERNNEU prueft sie
        dd   0, 0, 0
start:  cli
        cld
        mov  ax, cs
        mov  ds, ax
        mov  es, ax
        mov  [i_boot], bl
        mov  dx, 1FE0h                  ; Stapel des Startsektors: da ist sicher Speicher
        mov  ss, dx
        mov  sp, 7BA0h
        sti
        mov  si, t_cpu                  ; bis hierher und in "aus" nur Befehle des 8088
        call cpu_da
        jnc  neu
zualt:  jmp  aus                        ; kein bedingter Sprung ueber mehr als 127 Bytes: 0F ist auf dem 8088 POP CS
neu:    sti
        smsw ax
        test al, 1
        mov  si, t_v86
        jnz  zualt
        int  12h
        mov  si, t_klein
        cmp  ax, 256
        jb   zualt
        cmp  ax, 640
        jbe  k640
        mov  ax, 640
k640:   shl  ax, 6
        sub  ax, 1000h
        and  ax, 0F000h                 ; 3000h bis 9000h: ueber BPB und Startsektor
        mov  es, ax
        xor  si, si
        xor  di, di
        mov  cx, 3000h
        rep  movsw
        push ax
        push word oben
        retf
oben:   mov  ds, ax
        mov  es, ax
        cli
        mov  ss, ax
        mov  sp, 0FFF0h
        sti
        mov  di, _edata wrt DGROUP
        mov  cx, 6000h
        sub  cx, di
        xor  al, al
        rep  stosb
        call speicher
        movzx eax, word [i_conv]        ; die hohe Haelfte von INT 12h ist nicht festgelegt
        mov  [i_conv], eax
        xor  eax, eax
        mov  ax, cs
        mov  [rmsp+2], ax
        shl  eax, 4
        mov  [basis], eax
        or   [g_c16+2], eax
        or   [g_d16+2], eax
        lea  ebx, [eax+gdt]
        mov  [gdtr+2], ebx
        lea  ebx, [eax+pm]
        mov  [pmsp], ebx
        call _lader
        jmp  short halt                 ; kehrt nur zurueck, wenn nichts startfaehig ist
aus:    lodsb
        or   al, al
        jz   halt
        mov  ah, 0Eh
        mov  bx, 7
        int  10h
        jmp  short aus
halt:   hlt
        jmp  short halt

%include "src/k32/START.INC"
t_klein: db 13, 10, 'RD2: Weniger als 256 KB Speicher unter 1 MB.', 0

; int bios13(ax, bx, cx, dx, si): INT 13h, 0 = gut, sonst Fehler (AH, mindestens 1); CX und DX danach in r_cx, r_dx
_bios13:
        push bp
        mov  bp, sp
        push si
        push di
        push ds
        push es
        mov  ax, [bp+4]
        mov  bx, [bp+6]
        mov  cx, [bp+8]
        mov  dx, [bp+10]
        mov  si, [bp+12]
        push bp
        stc
        int  13h
        sti
        cld
        pop  bp
        pop  es
        pop  ds
        mov  [_r_cx], cx
        mov  [_r_dx], dx
        mov  al, ah
        mov  ah, 0
        jc   .f
        xor  ax, ax
        jmp  short .x
.f:     or   al, al
        jnz  .x
        inc  ax
.x:     pop  di
        pop  si
        pop  bp
        ret

; void dpt(u16 spt): Diskettentabelle (INT 1Eh) mit der richtigen Sektorzahl je Spur. Steht dort weniger, liest manches BIOS nicht bis zum Ende
; der Spur. dptweg stellt den Vektor vor dem Sprung in einen Kern zurueck
_dpt:   push bp
        mov  bp, sp
        push si
        push di
        push ds
        push es
        push ds
        pop  es
        xor  ax, ax
        mov  ds, ax
        lds  si, [78h]
        mov  [es:dptalt], si
        mov  [es:dptalt+2], ds
        mov  ax, ds
        or   ax, si
        jz   .x
        mov  di, dpttab
        mov  cx, 11
        rep  movsb
        mov  al, [bp+4]
        mov  [es:dpttab+4], al
        xor  ax, ax
        mov  ds, ax
        cli
        mov  word [78h], dpttab
        mov  [7Ah], es
        sti
        mov  byte [es:dptda], 1
.x:     pop  es
        pop  ds
        pop  di
        pop  si
        pop  bp
        ret
dptweg: cmp  byte [dptda], 0
        je   .x
        mov  byte [dptda], 0
        mov  eax, [dptalt]
        push es
        xor  bx, bx
        mov  es, bx
        mov  [es:78h], eax
        pop  es
        mov  ah, 0
        mov  dl, [i_boot]
        int  13h
        push cs
        pop  ds
        push cs
        pop  es
.x:     ret
dptalt: dd 0
dpttab: times 12 db 0
dptda:  db 0

; int a20an(void): 1 = an
_a20an: push si
        push di
        call a20
        mov  ax, 0                      ; Flags bleiben
        jnz  .x
        inc  ax
.x:     pop  di
        pop  si
        ret

; u16 fern(u32 linear): Wort irgendwo unter 1 MB
_fern:  push bp
        mov  bp, sp
        push es
        mov  eax, [bp+4]
        mov  bx, ax
        and  bx, 15
        shr  eax, 4
        mov  es, ax
        mov  ax, [es:bx]
        pop  es
        pop  bp
        ret

; void tief(u32 linear, u16 von, u16 laenge): unter 1 MB kopieren
_tief:  push bp
        mov  bp, sp
        push si
        push di
        push es
        mov  eax, [bp+4]
        mov  di, ax
        and  di, 15
        shr  eax, 4
        mov  es, ax
        mov  si, [bp+8]
        mov  cx, [bp+10]
        rep  movsb
        pop  es
        pop  di
        pop  si
        pop  bp
        ret

; void hoch(u32 physisch, u16 von, u16 laenge): im Schutzmodus ueber 1 MB kopieren (Laenge durch 4 teilbar), Pruefsumme _crc ueber das, was
; oben angekommen ist
_hoch:  push bp
        mov  bp, sp
        pushad
        push ds
        push es
        mov  edi, [bp+4]
        movzx esi, word [bp+8]
        movzx ecx, word [bp+10]
        cli
        mov  al, 80h                    ; NMI aus
        out  70h, al
        in   al, 71h
        lgdt [gdtr]
        mov  eax, cr0
        or   al, 1
        mov  cr0, eax
        jmp  28h:.p
.p:     mov  ax, 10h
        mov  es, ax
        mov  ax, 30h
        mov  ds, ax
        push edi
        push ecx
        shr  ecx, 2
        a32 rep movsd
        pop  ecx
        pop  edi
        mov  eax, [_crc]
        jecxz .f
.l:     movzx ebx, byte [es:edi]
        xor  bl, al
        shr  eax, 8
        xor  eax, [ebx*4+_crctab]
        inc  edi
        dec  ecx
        jnz  .l
.f:     mov  [_crc], eax
        mov  ax, 30h
        mov  es, ax                     ; Grenze 64 KB fuer den Realmodus
        mov  eax, cr0
        and  al, 0FEh
        mov  cr0, eax
        jmp  far [rmsp]
rm:     pop  es
        pop  ds
        mov  al, 0
        out  70h, al
        in   al, 71h
        sti
        popad
        pop  bp
        ret

; void startkern(void): Kern liegt bei 110000h, Uebergabe wie in K16.ASM: EBX = physische Adresse von info
_startkern:
        call dptweg
        cli
        mov  al, 80h
        out  70h, al
        lgdt [gdtr]
        mov  eax, cr0
        or   al, 1
        mov  cr0, eax
        mov  ebp, [basis]
        add  ebp, _info
        jmp  dword far [pmsp]

; void startdos(void): Datei bei 0060:0000 so anspringen wie der Startsektor
_startdos:
        call dptweg
        mov  bl, [i_boot]
        mov  dl, bl
        mov  ax, 1FE0h
        cli
        mov  ds, ax
        mov  es, ax
        mov  ss, ax
        mov  bp, 7C00h
        mov  sp, 7BA0h
        sti
        jmp  60h:0

align 8
gdt:    dq 0
        dq 00CF9A000000FFFFh            ; 08 Code flach
        dq 00CF92000000FFFFh            ; 10 Daten flach
        dq 40CF9A000000FFFFh            ; 18 Code, Basis 40000000h: C0110000h + Basis = 110000h
        dq 40CF92000000FFFFh            ; 20 Daten ebenso
g_c16:  dq 00009A000000FFFFh            ; 28 dieses Segment, 16 Bit
g_d16:  dq 000092000000FFFFh            ; 30
gdtr:   dw 55
        dd 0
align 4
pmsp:   dd 0
        dw 8
rmsp:   dw rm
        dw 0
basis:  dd 0
_crc:   dd 0
_r_cx:  dw 0
_r_dx:  dw 0

bits 32
pm:     mov  ax, 10h
        mov  ss, ax
        mov  ds, ax
        mov  es, ax
        mov  esp, 7FFF0h
        mov  ebx, ebp
        mov  ax, 20h
        mov  ds, ax
        mov  es, ax
        mov  ss, ax
        jmp  18h:0C0000000h + KPHYS
