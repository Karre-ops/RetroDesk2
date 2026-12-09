; USBSCAN.COM: RDUSB.SYS-Suche ueber INT 2Fh AX=D501h, meldet die Zahl der Sticks (test/usb.sh, 09.12.2026)
org 100h
    mov ax,0D500h
    int 2Fh
    cmp al,0FFh
    jne kein
    mov ax,0D501h
    int 2Fh
    add al,'0'
    mov [n],al
    mov dx,msg
    mov ah,9
    int 21h
    mov ax,4C00h
    int 21h
kein: mov dx,m2
    mov ah,9
    int 21h
    mov ax,4C01h
    int 21h
msg db 'USB-Sticks: '
n db '0',13,10,'$'
m2 db 'RDUSB fehlt',13,10,'$'
