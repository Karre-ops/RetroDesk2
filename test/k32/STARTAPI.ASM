; STARTAPI.COM [NAME] - INT 2Fh, AX=D70Bh: ohne NAME liest es KSTART nach STAND.BIN, mit NAME erlaubt es den Treiber wieder (* = alle), mit /N startet es geordnet neu.
org 100h
        mov  si, 81h
l1:     lodsb
        cmp  al, ' '
        je   l1
        cmp  al, 13
        je   stand
        dec  si
        mov  di, si
l2:     inc  di
        cmp  byte [di], 13
        jne  l2
        mov  byte [di], 0
        cmp  word [si], '/N'
        je   neu
        cmp  byte [si], '*'
        jne  l3
        mov  byte [si], 0
l3:     mov  ax, 0D70Bh
        mov  bx, 1
        int  2Fh
        add  al, '0'
        mov  [text + 9], al
        mov  dx, text
        mov  ah, 9
        int  21h
        ret
neu:    mov  ax, 0D70Ah
        mov  bx, 1
        int  2Fh
        ret
stand:  mov  ax, 0D70Bh
        xor  bx, bx
        mov  di, puf
        int  2Fh
        mov  ah, 3Ch
        xor  cx, cx
        mov  dx, name
        int  21h
        mov  bx, ax
        mov  ah, 40h
        mov  cx, 104
        mov  dx, puf
        int  21h
        mov  ah, 3Eh
        int  21h
        ret
text:   db   'STARTAPI=?', 13, 10, '$'
name:   db   'STAND.BIN', 0
puf:    times 104 db 0EEh
