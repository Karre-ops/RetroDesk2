; K16.ASM - Startstueck des RD2-Kerns fuer 386+ (docs/KERN32.md), GPL v2 oder spaeter.
; Der Startsektor (FreeDOS-Startcode, wie ihn RDSYS schreibt) laedt die Datei als KERNEL.SYS nach 0060:0000, BL = Laufwerk.
; Aufgabe: Prozessor und Speicher pruefen, A20, Schutzmodus, Kern nach 110000h kopieren und anspringen.
; Das 1. MB ab 100000h bis 10FFFFh bleibt frei (HMA der V86-Aufgaben).
cpu 386
org 0
KPHYS equ 110000h
bits 16
        jmp  short start
        db   'RD2K'
align 8
info:                                   ; Uebergabe an kmain, siehe K.H (KINFO)
i_boot: dd 0
i_ext:  dd 0                            ; KB ab 1 MB am Stueck
i_conv: dd 0                            ; KB bis 640 KB
i_len:  dd kende - kern
start:  cli
        cld
        mov  ax, cs
        mov  ds, ax
        mov  es, ax
        mov  [i_boot], bl
        mov  dx, 7000h
        mov  ss, dx
        mov  sp, 0FFF0h
        sti
        mov  si, t_cpu                  ; bis hierher und in "aus" nur Befehle des 8088: auf ihm stehen die Flagbits 12 bis 15 fest auf 1,
        pushf                           ; beim 286 sind sie im Realmodus 0, ab dem 386 lassen sich 12 bis 14 setzen und loeschen
        pop  ax
        and  ax, 0FFFh
        push ax
        popf
        pushf
        pop  ax
        and  ax, 0F000h
        cmp  ax, 0F000h
        je   zualt
        or   ax, 7000h
        push ax
        popf
        pushf
        pop  ax
        and  ax, 7000h
        jnz  neu
zualt:  jmp  aus                        ; kein bedingter Sprung ueber mehr als 127 Bytes: 0F ist auf dem 8088 POP CS
neu:    sti
        smsw ax
        test al, 1
        mov  si, t_v86
        jnz  aus
        int  12h
        mov  [i_conv], ax
; Speicher ab 1 MB: E820, sonst E801, sonst 88h
        xor  ebx, ebx
e8:     mov  eax, 0E820h
        mov  edx, 534D4150h
        mov  ecx, 20
        mov  di, puf
        int  15h
        jc   e8_e
        cmp  eax, 534D4150h
        jne  e8_e
        cmp  dword [puf+16], 1
        jne  e8_n
        cmp  dword [puf+4], 0
        jne  e8_n
        mov  eax, [puf]
        cmp  eax, 100000h
        ja   e8_n
        mov  ecx, [puf+8]
        cmp  dword [puf+12], 0
        je   e8_k
        mov  ecx, 0FFFFFFFFh
        sub  ecx, eax
e8_k:   add  ecx, eax                   ; Ende
        jnc  e8_o
        mov  ecx, 0FFFFFC00h
e8_o:   sub  ecx, 100000h
        jbe  e8_n
        shr  ecx, 10
        mov  [i_ext], ecx
        jmp  short sp_ok
e8_n:   or   ebx, ebx
        jnz  e8
e8_e:   xor  cx, cx
        xor  dx, dx
        mov  ax, 0E801h
        int  15h
        jc   e88
        or   cx, cx
        jz   e801a
        mov  ax, cx
        mov  bx, dx
e801a:  movzx eax, ax
        movzx ebx, bx
        cmp  eax, 3C00h
        jb   e801b
        shl  ebx, 6
        add  eax, ebx
e801b:  or   eax, eax
        jz   e88
        mov  [i_ext], eax
        jmp  short sp_ok
e88:    mov  ah, 88h
        clc                             ; alte BIOS lassen CF stehen, hier noch von E801 gesetzt
        int  15h
        jnc  e88a                       ; das BIOS kennt die Funktion nicht: kein Speicher ueber 1 MB
        xor  ax, ax
e88a:   movzx eax, ax
        mov  [i_ext], eax
sp_ok:  mov  si, t_mem
        cmp  dword [i_ext], 2048
        jb   aus
        call a20
        mov  si, t_a20
        jnz  aus
        cli
        mov  al, 80h                    ; NMI aus waehrend des Umschaltens
        out  70h, al
        xor  eax, eax
        mov  ax, cs
        shl  eax, 4
        mov  ebp, eax                   ; ebp = lineare Basis dieses Stuecks
        lea  ebx, [eax+gdt]
        mov  [gdtr+2], ebx
        lea  ebx, [eax+pm]
        mov  [pmsp], ebx
        lgdt [gdtr]
        mov  eax, cr0
        or   al, 1
        mov  cr0, eax
        jmp  dword far [pmsp]
align 4
pmsp:   dd 0
        dw 8
aus:    lodsb
        or   al, al
        jz   halt
        mov  ah, 0Eh
        mov  bx, 7
        int  10h
        jmp  short aus
halt:   hlt
        jmp  short halt

; A20 einschalten: BIOS, Port 92h, Tastaturcontroller. ZF = an
a20:    call a20t
        jz   a20x
        mov  ax, 2401h
        int  15h
        call a20t
        jz   a20x
        in   al, 92h
        or   al, 2
        and  al, 0FEh
        out  92h, al
        call a20t
        jz   a20x
        call kbw
        mov  al, 0D1h
        out  64h, al
        call kbw
        mov  al, 0DFh
        out  60h, al
        call kbw
        mov  cx, 100
a20l:   call a20t
        jz   a20x
        push cx
        xor  cx, cx
        loop $
        pop  cx
        loop a20l
        or   al, 1
a20x:   ret
kbw:    xor  cx, cx
kbw1:   in   al, 64h
        test al, 2
        loopnz kbw1
        ret
a20t:   push ds                         ; ZF = 1, wenn 0:500h und FFFF:510h verschieden sind
        push es
        xor  ax, ax
        mov  ds, ax
        dec  ax
        mov  es, ax
        mov  bx, [500h]
        mov  ax, bx
        inc  ax
        mov  [500h], ax
        wbloop: jmp short $+2
        cmp  [es:510h], ax
        mov  [500h], bx
        jne  a20an
        mov  ax, bx                     ; gleich: noch ein zweiter Wert gegen Zufall
        xor  ax, 55AAh
        mov  [500h], ax
        cmp  [es:510h], ax
        mov  [500h], bx
        jne  a20an
        or   al, 1
        jmp  short a20tx
a20an:  xor  ax, ax
a20tx:  pop  es
        pop  ds
        ret

t_cpu:  db  13, 10, 'RD2: Dieser Kern braucht einen 386 oder neuer.', 0
t_v86:  db  13, 10, 'RD2: Der Prozessor ist schon im Schutzmodus.', 0
t_mem:  db  13, 10, 'RD2: Dieser Kern braucht mindestens 3 MB Speicher.', 0
t_a20:  db  13, 10, 'RD2: A20 laesst sich nicht einschalten.', 0
align 8
gdt:    dq 0
        dq 00CF9A000000FFFFh            ; 08 Code flach
        dq 00CF92000000FFFFh            ; 10 Daten flach
        dq 40CF9A000000FFFFh            ; 18 Code, Basis 40000000h: C0110000h + Basis = 110000h
        dq 40CF92000000FFFFh            ; 20 Daten ebenso
gdtr:   dw 39
        dd 0
puf:    times 24 db 0

bits 32
pm:     mov  ax, 10h
        mov  ds, ax
        mov  es, ax
        mov  ss, ax
        mov  esp, 7FFF0h
        lea  esi, [ebp+kern]
        mov  edi, KPHYS
        mov  ecx, (kende - kern + 3) / 4
        cld
        rep  movsd
        lea  ebx, [ebp+info]            ; physisch, unter 1 MB
        mov  ax, 20h
        mov  ds, ax
        mov  es, ax
        mov  ss, ax
        jmp  18h:0C0000000h + KPHYS
align 16
kern:   incbin "obj/k32/kern.bin"
kende:
