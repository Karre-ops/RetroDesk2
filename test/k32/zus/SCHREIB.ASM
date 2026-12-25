; SCHREIB.COM x: legt 24 Dateien C:\F0A.DAT.. an und endet: 2 INT 20h, 4 AH=4Ch, L LGDT (Absturz). Vor dem Ende darf DAUER schreiben. GPL v2 oder spaeter.
cpu 386
org 100h
    mov si,82h
    lodsb
    mov [art],al
    mov bp,24
.n: mov ah,3Ch
    xor cx,cx
    mov dx,name
    int 21h
    jc .f
    mov bx,ax
    mov di,puffer
    mov al,[name+5]
    mov cx,3000
    push cs
    pop es
    rep stosb
    mov ah,40h
    mov cx,3000
    mov dx,puffer
    int 21h
    mov ah,3Eh
    int 21h
    inc byte [name+5]
    dec bp
    jnz .n
.f: xor ax,ax
    mov es,ax
    cmp byte [art],'0'
    je .z
    mov byte [es:4F0h],5Ah
.z: cmp byte [art],'2'
    je .zwei
    cmp byte [art],'L'
    je .l
    mov ax,4C00h
    int 21h
.zwei: int 20h
.l: db 0Fh,01h,16h,0,0
    jmp $
art: db 0
name: db 'C:\F0A.DAT',0
puffer:
