; KRIT.COM: springt aus INT 24h (A: ist schreibgeschuetzt) heraus wie longjmp, schreibt dann C:\X.DAT und rechnet nur noch. GPL v2 oder spaeter.
org 100h
    mov dx,h24
    mov ax,2524h
    int 21h
    mov ah,3Ch
    xor cx,cx
    mov dx,n1
    int 21h
    mov bx,ax
    mov ah,3Eh
    int 21h
    mov si,t0
    call s
    jmp $
h24: mov ax,cs                  ; heraus, ohne IRET
    mov ds,ax
    mov es,ax
    cli
    mov ss,ax
    mov sp,0FF00h
    sti
    mov ah,3Ch
    xor cx,cx
    mov dx,n2
    int 21h
    jc .f
    mov bx,ax
    mov ah,40h
    mov cx,3000
    mov dx,100h
    int 21h
    mov ah,3Eh
    int 21h
    mov si,t1
    call s
    mov ax,40h                  ; 6 s spaeter noch ein INT 21h: auch dort koennte geschrieben werden
    mov es,ax
    mov bx,[es:6Ch]
.w: mov ax,[es:6Ch]
    sub ax,bx
    cmp ax,110
    jb .w
    mov ah,30h
    int 21h
    mov si,t2
    call s
    jmp $
.f: mov si,t0
    call s
    jmp $
%include "AUS.INC"
n1: db 'A:\NEU.DAT',0
n2: db 'C:\X.DAT',0
t0: db 'KRIT nicht erreicht',13,10,0
t1: db 'KRIT geschrieben',13,10,0
t2: db 'KRIT 6 s um',13,10,0
