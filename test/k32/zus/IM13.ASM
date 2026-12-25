; IM13.COM: liest mit INT 13h von Platte 80h; der naechste Takt beendet das Programm mitten im Aufruf (AH=4Ch). GPL v2 oder spaeter.
org 100h
    mov ax,3508h
    int 21h
    mov [alt8],bx
    mov [alt8+2],es
    mov dx,h8
    mov ax,2508h
    int 21h
.n: push cs
    pop es
    mov ax,0220h
    mov bx,puffer
    inc byte [zyl]
    mov ch,[zyl]
    mov cl,1
    mov dx,0080h
    mov byte [cs:da],1
    int 13h
    mov byte [cs:da],0
    jmp .n
h8: pushf
    call far [cs:alt8]
    cmp byte [cs:da],1
    jne .aus
    push cs
    pop ds
    push ds
    lds dx,[alt8]
    mov ax,2508h
    int 21h
    pop ds
    mov si,t
    call s
    mov ax,4C00h
    int 21h
.aus: iret
%include "AUS.INC"
alt8: dd 0
da: db 0
zyl: db 0
t: db 'IM13 beendet',13,10,0
puffer:
