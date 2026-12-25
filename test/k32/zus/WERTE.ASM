; WERTE.COM: schaltet DAUER ab und schreibt seine Zaehler auf COM1. GPL v2 oder spaeter.
org 100h
    xor ax,ax
    mov es,ax
    mov byte [es:4F0h],0
    mov si,t
    call s
    mov di,4F2h
    mov cx,3
.w: push cx
    mov ax,[es:di]
    call hx
    mov al,' '
    call c
    inc di
    inc di
    pop cx
    loop .w
    mov si,e
    call s
    ret
hx: mov cx,4
.h: rol ax,4
    push ax
    and al,15
    cmp al,10
    jb .d
    add al,7
.d: add al,48
    call c
    pop ax
    loop .h
    ret
s:  lodsb
    or al,al
    jz .e
    call c
    jmp s
.e: ret
c:  push dx
    push ax
    mov dx,3FDh
.x: in al,dx
    test al,20h
    jz .x
    pop ax
    mov dx,3F8h
    out dx,al
    pop dx
    ret
t:  db 'WERTE gut fehler mit13: ',0
e:  db 13,10,0
