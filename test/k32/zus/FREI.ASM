; FREI.COM: loescht D:\K.DAT und C:\GROSS.DAT, schreibt D:\V.DAT (viele FAT-Sektoren), AH=0Dh (dabei scheitert D:), dann C:\NEU.DAT, 60 MB. GPL v2 oder spaeter.
org 100h
    mov dx,h24
    mov ax,2524h
    int 21h
    mov dx,k
    mov ah,41h
    int 21h
    mov dx,g
    mov ah,41h
    int 21h
    mov dx,v
    mov bp,64                   ; 2 MB
    call schr
    mov ah,0Dh
    int 21h
    mov dx,n
    mov bp,1920
    call schr
    mov ah,0Dh
    int 21h
    mov si,t
    call s
    mov ax,[err]
    call hx
    mov si,e
    call s
    ret
schr: mov ah,3Ch
    xor cx,cx
    int 21h
    jc .f
    mov bx,ax
.w: mov ah,40h
    mov cx,8000h
    mov dx,1000h
    int 21h
    jc .z
    dec bp
    jnz .w
.z: mov ah,3Eh
    int 21h
    ret
.f: inc word [err]
    ret
h24: mov al,3
    iret
%include "AUS.INC"
err: dw 0
k: db 'D:\K.DAT',0
g: db 'C:\GROSS.DAT',0
v: db 'D:\V.DAT',0
n: db 'C:\NEU.DAT',0
t: db 'FREI ',0
e: db 13,10,0
