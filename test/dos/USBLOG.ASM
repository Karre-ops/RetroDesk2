; USBLOG.COM: Protokoll von RDUSB.SYS (nur mit /D) auf die Standardausgabe, z. B. USBLOG > A:\USBLOG.TXT (09.12.2026)
org 100h
    mov ax,0D500h
    int 2Fh
    cmp al,0FFh
    jne kein
    mov ax,0D506h
    push cs
    pop es
    mov di,puf
    mov cx,8192
    int 2Fh
    jcxz leer
    mov ah,40h
    mov bx,1
    mov dx,puf
    int 21h
    mov ax,4C00h
    int 21h
leer: mov dx,m3
    jmp aus
kein: mov dx,m2
aus: mov ah,9
    int 21h
    mov ax,4C01h
    int 21h
m2 db 'RDUSB.SYS ist nicht geladen',13,10,'$'
m3 db 'Kein Protokoll: in CONFIG.SYS DEVICE=...\RDUSB.SYS /D eintragen',13,10,'$'
puf:
