; ROH.COM: INT 21h AX=7305h auf der unformatierten Partition D:, wie RDFORMAT: Sektor 0 lesen, Sektor 5 schreiben und zuruecklesen; hinter
; dem Ende (Sektor 20000) und auf Z: muss es scheitern. Meldet je Schritt AX des Fehlers (0 = ging). GPL v2 oder spaeter.
org 100h
    mov dx,h24
    mov ax,2524h
    int 21h
    mov si,t
    call s
    mov ax,cs
    mov [pk+8],ax
    xor si,si                   ; lesen
    mov dl,4
    call ruf
    mov di,puffer
    mov cx,256
    mov ax,5AA5h
    cld
    rep stosw
    mov word [pk],5
    mov si,1                    ; schreiben
    call ruf
    mov di,puffer
    mov cx,256
    xor ax,ax
    rep stosw
    xor si,si
    call ruf
    mov ax,[puffer+510]
    call hx
    mov al,' '
    call c
    mov word [pk],20000
    call ruf
    mov word [pk],0
    mov dl,26
    call ruf
    mov si,e
    call s
    ret
ruf: push dx
    mov ax,7305h
    mov cx,0FFFFh
    mov bx,pk
    int 21h
    jc .f
    xor ax,ax
.f: call hx
    mov al,' '
    call c
    pop dx
    ret
h24: mov al,3
    iret
%include "AUS.INC"
t: db 'ROH ',0
e: db 13,10,0
pk: dw 0,0,1,puffer,0
puffer:
