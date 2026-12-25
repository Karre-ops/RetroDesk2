; WARTE.COM: wartet 20 s nur mit HLT, wie die Hauptschleife von RD2. Die Echtzeituhr (IRQ 8) meldet sich 1024-mal je Sekunde, dazu der Takt (IRQ 0).
; Meldet, wie viele Takte hoechstens ohne einen Interrupt der Uhr vergingen (im Mittel kommen 56 auf einen), dazu Takte und deren Zahl. GPL v2 oder spaeter.
org 100h
    mov ax,3570h
    int 21h
    mov [alt],bx
    mov [alt+2],es
    mov dx,h70
    mov ax,2570h
    int 21h
    cli
    mov al,0Bh
    out 70h,al
    in al,71h
    or al,40h
    mov ah,al
    mov al,0Bh
    out 70h,al
    mov al,ah
    out 71h,al
    mov al,0Ch
    out 70h,al
    in al,71h
    in al,0A1h
    and al,0FEh
    out 0A1h,al
    in al,21h
    and al,0FBh
    out 21h,al
    sti
    mov ax,40h
    mov es,ax
    mov bx,[es:6Ch]             ; Beginn
    mov dx,bx                   ; letzter Takt, in dem sich die Uhr meldete
    mov bp,[zahl]
.w: hlt
    mov ax,[es:6Ch]
    cmp bp,[zahl]
    je .s
    mov bp,[zahl]
    mov dx,ax
.s: mov cx,ax
    sub cx,dx
    cmp cx,[laengst]
    jbe .k
    mov [laengst],cx
.k: sub ax,bx
    mov [takte],ax
    cmp ax,364
    jb .w
    cli
    mov al,0Bh
    out 70h,al
    in al,71h
    and al,0BFh
    mov ah,al
    mov al,0Bh
    out 70h,al
    mov al,ah
    out 71h,al
    in al,0A1h
    or al,1
    out 0A1h,al
    sti
    mov si,t
    call s
    mov ax,[laengst]
    call hx
    mov al,' '
    call c
    mov ax,[takte]
    call hx
    mov al,' '
    call c
    mov ax,[zahl]
    call hx
    mov si,e
    call s
    lds dx,[alt]
    mov ax,2570h
    int 21h
    ret
h70: push ax
    mov al,0Ch
    out 70h,al
    in al,71h
    inc word [cs:zahl]
    mov al,20h
    out 0A0h,al
    out 20h,al
    pop ax
    iret
%include "AUS.INC"
alt: dd 0
zahl: dw 0
laengst: dw 0
takte: dw 0
t: db 'WARTE ',0
e: db 13,10,0
