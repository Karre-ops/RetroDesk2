; OHNEAPM.COM - INT 15h AH=53h meldet Fehler wie ein BIOS ohne APM (test/beenden.sh)
; SPDX-License-Identifier: GPL-2.0-or-later  (c) 2026 Karsten, siehe COPYING
org 100h
        jmp start
alt     dd 0
neu:    cmp ah, 53h
        je .weg
        jmp far [cs:alt]
.weg:   mov ah, 86h
        push bp
        mov bp, sp
        or byte [bp + 6], 1
        pop bp
        iret
start:  mov ax, 3515h
        int 21h
        mov [alt], bx
        mov [alt + 2], es
        mov dx, neu
        mov ax, 2515h
        int 21h
        mov dx, start
        int 27h
