; ZWEI.COM: schreibt C:\A.DAT und D:\B.DAT, AH=0Dh, dann fragt es beide Laufwerke (43h) und meldet AX. GPL v2 oder spaeter.
org 100h
    mov dx,h24
    mov ax,2524h
    int 21h
    mov dx,n1
    call schr
    mov dx,n2
    call schr
    mov ah,0Dh
    int 21h
    mov si,t
    call s
    mov dx,n1
    call frag
    mov dx,n2
    call frag
    mov si,e
    call s
    ret
frag: mov ax,4300h
    int 21h
    jc .f
    xor ax,ax
.f: call hx
    mov al,' '
    jmp c
schr: xor cx,cx
    mov ah,3Ch
    int 21h
    mov bx,ax
    mov ah,40h
    mov cx,3000
    mov dx,100h
    int 21h
    mov ah,3Eh
    int 21h
    ret
h24: mov al,3
    iret
%include "AUS.INC"
n1: db 'C:\A.DAT',0
n2: db 'D:\B.DAT',0
t:  db 'ZWEI C D: ',0
e:  db 13,10,0
