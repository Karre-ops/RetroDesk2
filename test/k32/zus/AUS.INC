; AUS.INC: Zahl (AX) und Text (DS:SI) auf COM1. GPL v2 oder spaeter.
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
