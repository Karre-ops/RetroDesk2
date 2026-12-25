; WECHS.COM: zwei Aufgaben, INT 8 schaltet um, wenn InDOS und das Fehlerbyte 0 sind. Vorher wird eine Datei auf C: geschrieben, das Leeren faellt
; also in die Rechenzeit. Jede Aufgabe prueft, ob sie laut Verwaltung auch laeuft. GPL v2 oder spaeter.
cpu 386
org 100h
    mov sp,stap1
    mov ah,34h
    int 21h
    mov [indos],bx
    mov [indos+2],es
    push cs
    pop es
    mov byte [runde],6
    mov ax,3508h
    int 21h
    mov [alt8],bx
    mov [alt8+2],es
    push cs
    pop es
    cli
    mov sp,stap2                ; Aufgabe 2: Rahmen, als haette der Takt sie unterbrochen
    pushf
    pop ax
    or ax,200h
    push ax
    push cs
    push aufg2
    pushad
    push ds
    push es
    mov [sps+2],sp
    mov [sss+2],ss
    mov sp,stap1
    sti
    mov dx,h8
    mov ax,2508h
    int 21h
.r: mov ah,3Ch
    xor cx,cx
    mov dx,n1
    int 21h
    mov bx,ax
    mov ah,40h
    mov cx,3000
    mov dx,100h
    int 21h
    mov ah,3Eh
    int 21h
    mov ax,40h
    mov es,ax
    mov bx,[es:6Ch]
.w: cmp word [cs:akt],0
    je .ok
    inc dword [cs:falsch]
.ok: inc dword [cs:zahl]
    mov ax,[es:6Ch]
    sub ax,bx
    cmp ax,40
    jb .w
    dec byte [runde]
    jnz .r
    cli
    push ds
    lds dx,[alt8]
    mov ax,2508h
    int 21h
    pop ds
    sti
    mov si,t
    call s
    mov ax,[falsch+2]
    call hx
    mov ax,[falsch]
    call hx
    mov al,'/'
    call c
    mov ax,[zahl+2]
    call hx
    mov ax,[zahl]
    call hx
    mov al,' '
    call c
    mov ax,[um]
    call hx
    mov si,e
    call s
    mov ax,4C00h
    int 21h
aufg2: cmp word [cs:akt],2
    je .ok
    inc dword [cs:falsch]
.ok: inc dword [cs:zahl]
    jmp aufg2
h8: pushf
    call far [cs:alt8]
    pushad
    push ds
    push es
    push cs
    pop ds
    les bx,[indos]
    cmp word [es:bx-1],0
    jne .aus
    mov bx,[akt]
    mov [sps+bx],sp
    mov [sss+bx],ss
    xor bx,2
    mov [akt],bx
    inc word [um]
    mov ss,[sss+bx]
    mov sp,[sps+bx]
.aus: pop es
    pop ds
    popad
    iret
%include "AUS.INC"
alt8: dd 0
indos: dd 0
akt: dw 0
sps: dw 0,0
sss: dw 0,0
um: dw 0
runde: db 0
falsch: dd 0
zahl: dd 0
n1: db 'C:\X.DAT',0
t: db 'WECHS falsch: ',0
e: db 13,10,0
    times 600 db 0
stap1: times 600 db 0
stap2:
