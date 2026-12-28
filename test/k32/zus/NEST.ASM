; NEST.COM: C: am BIOS, E: (82h) an ATA.K32. Der Takt schreibt genau einmal mit INT 13h auf 82h, waehrend das BIOS den ersten FAT-Sektor von C: schreibt, wie ein
; residentes Programm: beide Platten nehmen dann gerade ihren Vermerk "sauber beendet" weg oder setzen ihn. Meldet die Zahl der Treffer. GPL v2 oder spaeter.
cpu 386
org 100h
    mov ax,3513h
    int 21h
    mov [a13],bx
    mov [a13+2],es
    mov ax,3508h
    int 21h
    mov [a8],bx
    mov [a8+2],es
    mov dx,h13
    mov ax,2513h
    int 21h
    mov dx,h8
    mov ax,2508h
    int 21h
    ; C: aendern (nur ein Attribut), dann 88 Takte warten, dann D: aendern
    mov dx,cx1
    call attr
    call takte
    mov [t0],ax
    mov word [w],89
    call warte
    mov dx,dy1
    call attr
    mov byte [scharf],1
    mov word [w],120
    call warte
    mov si,h
.hs: lodsb
    cmp al,'$'
    je .he
    call aus
    jmp .hs
.he:
    mov al,[treff]
    add al,'0'
    call aus
    mov al,10
    call aus
    lds dx,[a8]
    mov ax,2508h
    int 21h
    push cs
    pop ds
    lds dx,[a13]
    mov ax,2513h
    int 21h
    mov ax,4C00h
    int 21h
aus: push dx
    push ax
    mov dx,3FDh
.a: in al,dx
    test al,20h
    jz .a
    pop ax
    push ax
    mov dx,3F8h
    out dx,al
    pop ax
    pop dx
    ret
takte: push es
    xor ax,ax
    mov es,ax
    mov ax,[es:46Ch]
    pop es
    ret
warte: mov ah,0Bh
    int 21h
    call takte
    sub ax,[t0]
    cmp ax,[w]
    jb warte
    ret
attr: mov ax,4301h
    mov cx,21h
    int 21h
    ret
h13: cmp dl,80h
    jne .w
    cmp ah,3                ; CHS, so schreibt der Kern, so weit es reicht: Sektor 64 bei 63 je Spur ist Kopf 1, Sektor 2
    jne .l
    cmp cx,2
    jne .w
    cmp dh,1
    je .j
    jmp .w
.l: cmp ah,43h
    jne .w
    push eax
    mov eax,[si+8]
    cmp eax,64
    pop eax
    jne .w
.j: mov byte [cs:drin],1
    push ax
    mov al,'w'
    call aus
    mov al,[cs:scharf]
    add al,'0'
    call aus
    pop ax
    pushf
    call far [cs:a13]
    mov byte [cs:drin],0
    retf 2
.w: jmp far [cs:a13]
h8: pushf
    call far [cs:a8]
    cmp byte [cs:scharf],1
    jne .e
    cmp byte [cs:drin],1
    jne .e
    mov byte [cs:scharf],0
    pushad
    push ds
    push cs
    pop ds
    inc byte [treff]
    mov ax,4300h
    mov dl,82h
    mov si,pk
    mov [pk+6],cs
    int 13h
    pop ds
    popad
.e: iret
a13 dd 0
a8 dd 0
t0 dw 0
w dw 0
scharf db 0
drin db 0
treff db 0
cx1 db 'C:\X.DAT',0
dy1 db 'E:\Y.DAT',0
h db 'NEST Treffer $'
align 4
pk dw 16,1,puf,0
 dd 7,0
puf times 512 db 0
