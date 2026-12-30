; TIEF1A.COM: INT 1Ah ruft INT 21h/3Ch, das wieder INT 1Ah braucht. Vorher C:\X.DAT, noch nicht geleert. Erwartet: der innere Aufruf bekommt Fehler 32 (Sperre
; im Dateisystem), Y.DAT entsteht trotzdem. Dann dasselbe mit 2Ch (Uhr), das keine Sperre aufhaelt: Schachteln, bis der Kern abweist. Erwartet: nur das Programm
; endet, X.DAT und Y.DAT sind da. GPL v2 oder spaeter.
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
    cmp word [fehl],32
    je  .ab
    mov si,t2
.ab: call s
    mov dx,h1at
    mov ax,251Ah
    int 21h
    mov ah,2Ch
    int 21h
    mov si,t3
    call s
    jmp $
h1at: sti
    mov ah,2Ch
    int 21h
    xor cx,cx
    iret
h1a: push dx
    push ds
    push cs
    pop ds
    mov dx,n3
    sti
    mov ah,3Ch
    xor cx,cx
    int 21h
    mov [fehl],ax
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
fehl: dw 0
t2: db 'TIEF nicht abgewiesen',13,10,0
t3: db 'TIEF kein Ende',13,10,0
t0: db 'TIEF abgewiesen',13,10,0
t1: db 'TIEF los',13,10,0
