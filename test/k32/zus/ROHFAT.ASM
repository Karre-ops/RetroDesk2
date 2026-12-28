; ROHFAT.COM 7|4|2: Datei auf C: anlegen, 2 s warten, den ersten FAT-Sektor roh lesen und unveraendert zurueckschreiben, wie ein Plattenprogramm ohne AH=0Dh:
; 7 INT 21h AX=7305h, 4 INT 13h AH=42h/43h, 2 INT 13h AH=02h/03h (Partition ab 63, 16 Koepfe, 63 Sektoren). Meldet je Schritt AX des Fehlers. GPL v2 oder spaeter.
org 100h
    mov al,[82h]
    mov [art],al
    mov [pk+8],cs
    mov [dap+6],cs
    mov ah,3Ch
    xor cx,cx
    mov dx,n
    int 21h
    mov bx,ax
    mov ah,40h
    mov cx,100
    mov dx,n
    int 21h
    mov ah,3Eh
    int 21h
    call takte
    mov [t0],ax
.w: mov ah,0Bh
    int 21h
    call takte
    sub ax,[t0]
    cmp ax,36
    jb .w
    mov si,t
    call s
    xor si,si
    call ruf
    mov al,[puffer+3]
    mov ah,0
    call hx
    mov al,' '
    call c
    mov si,1
    call ruf
    mov si,e
    call s
    ret
ruf: cmp byte [art],'7'
    je .d
    cmp byte [art],'4'
    je .l
    mov ax,si
    add ah,2
    mov al,1
    cmp si,0
    je .r
    mov ah,3
.r: mov bx,puffer
    mov cx,2
    mov dx,0180h
    int 13h
    jmp .f
.l: mov ax,4200h
    cmp si,0
    je .g
    mov ah,43h
.g: mov si,dap
    mov dl,80h
    int 13h
    jmp .f
.d: mov ax,7305h
    mov cx,0FFFFh
    mov dl,3
    mov bx,pk
    int 21h
.f: jc .x
    xor ax,ax
.x: call hx
    mov al,' '
    jmp c
takte: push es
    xor ax,ax
    mov es,ax
    mov ax,[es:46Ch]
    pop es
    ret
%include "AUS.INC"
art: db 0
t0: dw 0
t: db 'ROHFAT ',0
e: db 13,10,0
n: db 'C:\NEU.DAT',0
pk: dw 1,0,1,puffer,0
align 4
dap: dw 16,1,puffer,0
    dd 64,0
puffer:
