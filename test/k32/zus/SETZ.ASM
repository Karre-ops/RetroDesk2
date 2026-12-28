; SETZ.COM: legt NEU1.DAT an, wartet 8 s (der Vermerk "sauber beendet" kommt zurueck), dann NEU2.DAT und NEU3.DAT. Meldet je Aufruf (anlegen, schreiben,
; schliessen) g oder den Fehler. Mit R wird vor NEU2.DAT Sektor 15000 roh gelesen und zurueckgeschrieben (INT 25h, 26h). GPL v2 oder spaeter.
org 100h
    mov ax,2524h
    mov dx,i24
    int 21h
    mov [pk+8],cs
    mov byte [n+6],'1'
    call leg
    mov ax,150
    call wart
    cmp byte [82h],'R'                    ; R: erst einen anderen, heilen Sektor roh schreiben
    jne .o
    mov al,2
    mov cx,0FFFFh
    mov bx,pk
    push bp
    int 25h
    popf
    pop bp
    mov ax,2
    mov cx,0FFFFh
    mov bx,pk
    push bp
    int 26h
    pop cx
    pop bp
    call erg
.o: mov byte [n+6],'2'
    call leg
    mov ax,40
    call wart
    mov byte [n+6],'3'
    call leg
    mov ax,40
    call wart
    mov ah,0Dh
    int 21h
    mov si,e
    call s
    ret
i24: mov al,3                            ; kritischer Fehler: Aufruf scheitern lassen, nicht fragen
    iret
leg: mov si,t
    call s
    mov al,[n+6]
    call c
    mov al,' '
    call c
    mov ah,3Ch
    xor cx,cx
    mov dx,n
    int 21h
    call erg
    jc .z
    mov bx,ax
    mov ah,40h
    mov cx,3000
    mov dx,100h
    int 21h
    call erg
    mov ah,3Eh
    int 21h
    call erg
.z: mov si,e
    jmp s
erg: pushf
    push ax
    jc .f
    mov al,'g'
    jmp .a
.f: call hx
    mov al,'F'
.a: call c
    mov al,' '
    call c
    pop ax
    popf
    ret
wart: mov [d],ax
    call takte
    mov [t0],ax
.w: mov ah,0Bh
    int 21h
    call takte
    sub ax,[t0]
    cmp ax,[d]
    jb .w
    ret
takte: push es
    xor ax,ax
    mov es,ax
    mov ax,[es:46Ch]
    pop es
    ret
%include "AUS.INC"
pk: dd 15000
    dw 1,puf,0
t0: dw 0
d: dw 0
t: db 'SETZ ',0
e: db 13,10,0
n: db 'C:\NEU1.DAT',0
puf:
