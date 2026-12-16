; WARTE.COM: 12 s warten (BIOS-Ticks), test/usb.sh (09.12.2026)
org 100h
    xor ax,ax
    mov es,ax
    mov bx,[es:46Ch]
    add bx,18*12        ; 12 s
l:  hlt
    mov ax,[es:46Ch]
    cmp ax,bx
    jne l
    ret
