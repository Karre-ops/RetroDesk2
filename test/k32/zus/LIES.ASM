; LIES.COM: oeffnet C:\DA.DAT und liest; legt C:\NEU.DAT an. Meldet AX der Fehler (0 = gut). GPL v2 oder spaeter.
org 100h
    mov dx,h24
    mov ax,2524h
    int 21h
    mov si,t
    call s
    mov ax,3D00h
    mov dx,n1
    int 21h
    jc .a
    xor ax,ax
.a: call hx
    mov al,' '
    call c
    mov ah,3Ch
    xor cx,cx
    mov dx,n2
    int 21h
    jc .b
    xor ax,ax
.b: call hx
    mov si,e
    call s
    ret
h24: mov al,3
    iret
%include "AUS.INC"
n1: db 'C:\DA.DAT',0
n2: db 'C:\NEU.DAT',0
t: db 'LIES ',0
e: db 13,10,0
