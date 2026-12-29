; HAKEN.COM: biegt INT 9, INT 60h und INT 61h um und endet, ohne sie zurueckzugeben. GPL v2 oder spaeter.
org 100h
    mov ax,2509h
    mov dx,h
    int 21h
    mov ax,2560h
    int 21h
    mov ax,2561h
    mov dx,0F000h
    mov ds,dx
    mov dx,5678h
    int 21h
    mov ax,4C17h
    int 21h
h:  iret
