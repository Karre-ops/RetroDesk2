; STAPEL.COM: INT 13h auf Platte 80h; waehrenddessen wechselt der Takt auf einen eigenen Stapel im selben Segment oberhalb des Rahmens, lagert den
; Bereich mit dem Rahmen aus, ruft DOS und INT 13h und stellt alles wieder her. Von einem Sprung aus dem Aufruf heraus ist das bis dahin nicht zu
; unterscheiden; der unterbrochene Zugriff muss trotzdem heil zu Ende gehen. Meldung: Ergebnis aussen, innen, DOS-Version, falsche Worte, Treffer.
; GPL v2 oder spaeter.
org 100h
    cli
    mov sp,0A000h
    sti
    mov ax,3508h
    int 21h
    mov [alt8],bx
    mov [alt8+2],es
    mov dx,h8
    mov ax,2508h
    int 21h
    push cs
    pop es
.n: inc byte [zyl]
    mov bx,1000h
    call lies
    cmp byte [da],2             ; der Takt kam mitten im Zugriff
    je .t
    cmp byte [zyl],19
    jb .n
.t: mov [erg],ax
    mov al,[da]
    mov [treff],al
    mov byte [da],9
    mov bx,5000h
    call lies
    mov si,1000h
    mov di,5000h
    mov cx,2000h
    xor dx,dx
.v: cmpsw
    je .g
    inc dx
.g: loop .v
    mov [fal],dx
    push ds
    lds dx,[alt8]
    mov ax,2508h
    int 21h
    pop ds
    mov si,t
    call s
    mov si,erg
    mov di,5
.z: lodsw
    push si
    call hx
    mov al,' '
    call c
    pop si
    dec di
    jnz .z
    mov al,10
    call c
    mov ax,4C00h
    int 21h
lies: mov ax,0220h
    mov ch,[zyl]
    mov cl,1
    mov dx,0080h
    cmp byte [da],9
    je .i
    mov byte [da],1
.i: int 13h
    ret
h8: pushf
    call far [cs:alt8]
    cmp byte [cs:da],1
    jne .aus
    mov byte [cs:da],2
    mov [cs:altss],ss
    mov [cs:altsp],sp
    mov [cs:altax],ax
    mov ax,cs
    mov ss,ax
    mov sp,0F000h
    sti
    pusha
    push ds
    push es
    push cs
    pop ds
    push cs
    pop es
    cld
    mov si,9F00h                ; Rahmen des Aufrufs auslagern und ueberschreiben
    mov di,0B000h
    mov cx,128
    rep movsw
    mov di,9F00h
    mov cx,128
    mov ax,0CCCCh
    rep stosw
    mov ah,30h
    int 21h
    mov [dos],ax
    mov ax,0201h
    mov bx,0C000h
    mov cx,1
    mov dx,0080h
    int 13h
    mov [inn],ax
    mov si,0B000h
    mov di,9F00h
    mov cx,128
    rep movsw
    pop es
    pop ds
    popa
    cli
    mov ss,[cs:altss]
    mov sp,[cs:altsp]
    mov ax,[cs:altax]
.aus: iret
%include "AUS.INC"
alt8: dd 0
altss: dw 0
altsp: dw 0
altax: dw 0
erg: dw 0
inn: dw 0
dos: dw 0
fal: dw 0
treff: dw 0
da: db 0
zyl: db 0
t: db 'STAPEL ',0
