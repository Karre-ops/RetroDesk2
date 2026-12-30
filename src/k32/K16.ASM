; K16.ASM - Startstueck des RD2-Kerns fuer 386+ (docs/KERN32.md), GPL v2 oder spaeter.
; Gewoehnlich holt der Lader (LADER.ASM, LADER.C) nur den Kern ab "kern" und braucht dieses Stueck nicht. Bis 128 KB (bis A4a) startet die Datei auch
; ohne ihn: Der Startsektor (FreeDOS-Startcode, wie ihn RDSYS schreibt) laedt sie als KERNEL.SYS nach 0060:0000, BL = Laufwerk.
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
i_wahl: dd 0                            ; vom Lader (LADER.C): 1 = RDKERN.SYS, 2 = RDKERN.ALT, +100h = weil ein anderer Kern nicht ging
        db   'KOPF'                     ; ab hier fuer den Lader, tools/mkk32.sh traegt die Pruefsumme ein
k_off:  dd kern
k_len:  dd kende - kern
k_crc:  dd 0
k_text: times 32 db 0                   ; fuer die Startauswahl: Datum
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
        jnz  aus
        call speicher
        mov  si, t_mem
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

%include "src/k32/START.INC"
align 8
gdt:    dq 0
        dq 00CF9A000000FFFFh            ; 08 Code flach
        dq 00CF92000000FFFFh            ; 10 Daten flach
        dq 40CF9A000000FFFFh            ; 18 Code, Basis 40000000h: C0110000h + Basis = 110000h
        dq 40CF92000000FFFFh            ; 20 Daten ebenso
gdtr:   dw 39
        dd 0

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
        align 4, db 0
kende:
