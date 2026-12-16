; USBAUS.COM: erstes USB-Laufwerk auswerfen wie RDUSB.EXE (DOS-Puffer schreiben, INT 2Fh AX=D503h), meldet AL:
; 0 = Schreibcache des Speichers geleert, 1 = nicht bestaetigt (test/usbfehler.sh, 16.12.2026)
org 100h
    mov ah,0Dh
    int 21h
    mov ax,0D503h
    xor bx,bx
    int 2Fh
    add al,'0'
    mov [n],al
    mov dx,msg
    mov ah,9
    int 21h
    ret
msg db 'Auswerfen: '
n   db '0',13,10,'$'
