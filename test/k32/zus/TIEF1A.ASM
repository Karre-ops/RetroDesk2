; TIEF1A.COM: INT 1Ah ruft INT 21h/3Ch, das wieder INT 1Ah braucht: Schachteln, bis der Kern abweist. Vorher C:\X.DAT, noch nicht geleert.
; Erwartet: nur das Programm endet, X.DAT ist da. GPL v2 oder spaeter.
org 100h
    mov dx,n2
    call schr
    mov dx,h1a
    mov ax,251Ah
    int 21h
    mov si,t1
    call s
    mov dx,n3
    call schr
    mov si,t0
    call s
    jmp $
h1a: push dx
    push ds
    push cs
    pop ds
    mov dx,n3
    sti
    call schr
    pop ds
    pop dx
    xor cx,cx
    iret
schr: mov ah,3Ch
    xor cx,cx
    int 21h
    mov bx,ax
    mov ah,40h
    mov cx,3000
    mov dx,100h
    int 21h
    mov ah,3Eh
    int 21h
    ret
%include "AUS.INC"
n2: db 'C:\X.DAT',0
n3: db 'C:\Y.DAT',0
t0: db 'TIEF zurueck',13,10,0
t1: db 'TIEF los',13,10,0
