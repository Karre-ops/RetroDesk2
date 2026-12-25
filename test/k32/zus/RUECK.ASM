; RUECK.COM: DPMI-Programm (16 Bit) mit eigenem INT 8. Ein Rueckruf (0303h) laeuft 3 s mit offenen Interrupts und prueft seinen Stapel,
; waehrend Gesammeltes faellig wird (C: ueber das BIOS). GPL v2 oder spaeter.
cpu 386
org 100h
    mov sp,stapel
    mov ah,4Ah
    mov bx,2000h
    int 21h
    mov ax,1687h
    int 2Fh
    mov [ein],di
    mov [ein+2],es
    mov bx,si
    or bx,bx
    jnz .g
    inc bx
.g: mov ah,48h
    int 21h
    mov es,ax
    push es
    mov ah,3Ch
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
    pop es
    xor ax,ax
    call far [ein]
    jc fehl
    mov [dsel],ds
    mov ax,0204h
    mov bl,8
    int 31h
    mov [alt8],dx
    mov [alt8+2],cx
    mov cx,cs
    mov dx,h8
    mov ax,0205h
    int 31h
    push ds
    push es
    push ds
    pop es
    push cs
    pop ds
    mov si,rueck
    mov di,bau
    mov ax,0303h
    int 31h
    pop es
    pop ds
    jc fehl
    mov [ruf+2Ah],dx
    mov [ruf+2Ch],cx
    push ds
    pop es
    mov di,ruf
    mov ax,0301h
    xor cx,cx
    xor bx,bx
    int 31h
    jc fehl
    mov ax,[takte]
    call hx
    mov si,t2
    call s
    mov ax,[schlecht]
    call hx
    mov si,e
    call s
    mov ax,4C00h
    int 21h
fehl: mov si,t1
    call s
    mov ax,4C01h
    int 21h
h8: push ax
    push bx
    push cx
    push ds
    mov ds,[cs:dsel]
    inc word [takte]
    mov ax,1111h
    pop ds
    pop cx
    pop bx
    pop ax
    jmp far [cs:alt8]
rueck:                          ; DS:SI Stapel des Realmodus, ES:DI Struktur
    cld
    lodsw
    mov [es:di+2Ah],ax
    lodsw
    mov [es:di+2Ch],ax
    add word [es:di+2Eh],4
    pusha
    push ds
    push es
    mov cx,300
.p: mov ax,5A00h
    add ax,cx
    push ax
    loop .p
    mov ax,40h
    mov ds,ax
    mov bx,[6Ch]
    sti
.w: mov ax,[6Ch]
    sub ax,bx
    cmp ax,60
    jb .w
    cli
    mov ds,[cs:dsel]
    mov cx,1
.q: pop ax
    sub ax,5A00h
    cmp ax,cx
    je .gut
    inc word [schlecht]
.gut: inc cx
    cmp cx,301
    jb .q
    pop es
    pop ds
    popa
    iret
%include "AUS.INC"
ein: dd 0
alt8: dd 0
dsel: dw 0
takte: dw 0
schlecht: dw 0
n1: db 'C:\X.DAT',0
t1: db 'RUECK FEHLER',13,10,0
t2: db ' Takte, RUECK falsche Worte auf dem Stapel: ',0
e: db 13,10,0
align 4
bau: times 50 db 0
ruf: times 50 db 0
    times 600 db 0
stapel:
