; DAUER.COM: residentes Programm, haengt bei jedem Takt 512 Bytes an C:\LOG.DAT an, aber nur, wenn InDOS und das Fehlerbyte 0 sind. GPL v2 oder spaeter.
cpu 386
org 100h
    jmp start
alt8: dd 0
alt13: dd 0
alt24: dd 0
indos: dd 0
in13: dw 0
drin: db 0
nr:   dw 0
fehl: dw 0
mit13: dw 0
psp_: dw 0
altpsp: dw 0
ssp:  dw 0,0
datei: db 'C:\LOG.DAT',0
puffer: times 512 db 0
h13: inc word [cs:in13]
    pushf
    call far [cs:alt13]
    pushf
    dec word [cs:in13]
    popf
    retf 2
h24: mov al,3
    iret
h8: pushf
    call far [cs:alt8]
    cmp byte [cs:drin],0
    jne .aus
    push es
    push bx
    push ax
    xor ax,ax
    mov es,ax
    cmp byte [es:4F0h],5Ah
    jne .nein
    les bx,[cs:indos]
    cmp word [es:bx-1],0
    jne .nein
    mov byte [cs:drin],1
    pop ax
    pop bx
    pop es
    mov [cs:ssp],sp
    mov [cs:ssp+2],ss
    push cs
    pop ss
    mov sp,stapel
    pushad
    push ds
    push es
    push cs
    pop ds
    sti
    call tu
    cli
    pop es
    pop ds
    popad
    mov ss,[cs:ssp+2]
    mov sp,[cs:ssp]
    mov byte [cs:drin],0
.aus: iret
.nein: pop ax
    pop bx
    pop es
    iret
tu: mov ax,[in13]
    test ax,ax
    jz .a
    inc word [mit13]
.a: mov ah,51h
    int 21h
    mov [altpsp],bx
    mov bx,[psp_]
    mov ah,50h
    int 21h
    mov ax,3524h
    int 21h
    mov [alt24],bx
    mov [alt24+2],es
    mov dx,h24
    mov ax,2524h
    int 21h
    mov ax,[nr]
    mov di,puffer
    push cs
    pop es
    mov cx,256
    cld
    rep stosw
    mov ax,3D02h
    mov dx,datei
    int 21h
    jc .f
    mov bx,ax
    mov ax,4202h
    xor cx,cx
    xor dx,dx
    int 21h
    mov ah,40h
    mov cx,512
    mov dx,puffer
    int 21h
    jc .fz
    cmp ax,512
    jne .fz
    mov ah,3Eh
    int 21h
    jc .f
    inc word [nr]
    jmp .e
.fz: mov ah,3Eh
    int 21h
.f: inc word [fehl]
.e: push ds
    lds dx,[alt24]
    mov ax,2524h
    int 21h
    pop ds
    mov bx,[altpsp]
    mov ah,50h
    int 21h
    xor ax,ax                    ; Zaehler fuer den Bericht: 4F2h gut, 4F4h Fehler, 4F6h waehrend INT 13h
    mov es,ax
    mov ax,[nr]
    mov [es:4F2h],ax
    mov ax,[fehl]
    mov [es:4F4h],ax
    mov ax,[mit13]
    mov [es:4F6h],ax
    ret
    times 1000 db 0
stapel:
start: mov [psp_],cs
    mov ah,34h
    int 21h
    mov [indos],bx
    mov [indos+2],es
    mov ah,3Ch
    xor cx,cx
    mov dx,datei
    int 21h
    mov bx,ax
    mov ah,3Eh
    int 21h
%macro haken 3
    mov ax,3500h+%1
    int 21h
    mov [%2],bx
    mov [%2+2],es
    mov dx,%3
    mov ax,2500h+%1
    int 21h
%endmacro
    haken 13h,alt13,h13
    haken 8,alt8,h8
    mov dx,start
    int 27h
