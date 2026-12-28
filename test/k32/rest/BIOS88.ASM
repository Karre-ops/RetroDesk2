; BIOS88: Startsektor zu test/kernrest.py. Stellt das BIOS eines alten AT nach: INT 15h kennt E820h und E801h nicht (CF=1); AH=88h nennt den
; Speicher in AX und kehrt mit IRET zurueck, laesst CF also stehen. Byte 509 = 1: auch AH=88h fehlt. Ausgaben ueber INT 10h AH=0Eh gehen
; zusaetzlich auf COM1. Danach startet der echte Startsektor aus dem letzten Sektor der Diskette (1,44 MB). GPL v2 oder spaeter.
org 0
    jmp short los
    nop
    times 62-($-$$) db 0
los: cli
    xor ax,ax
    mov ds,ax
    mov ss,ax
    mov sp,7C00h
    sti
    cld
    mov ah,88h                  ; der echte Wert, solange das BIOS noch gefragt wird
    int 15h
    mov [7C00h+kb],ax
    dec word [413h]
    mov ax,[413h]
    mov cl,6
    shl ax,cl
    mov es,ax
    mov si,7C00h
    xor di,di
    mov cx,256
    rep movsw
    mov si,15h*4
    mov di,alt15
    movsw
    movsw
    mov si,10h*4
    mov di,alt10
    movsw
    movsw
    cli
    mov word [15h*4],i15
    mov [15h*4+2],es
    mov word [10h*4],i10
    mov [10h*4+2],es
    sti
    push es
    mov ax,weiter
    push ax
    retf
weiter: mov si,t
.t: cs lodsb
    or al,al
    jz .l
    mov ah,0Eh
    int 10h
    jmp .t
.l: xor ax,ax
    mov es,ax
    mov ax,0201h
    mov bx,7C00h
    mov cx,4F12h                ; Zylinder 79, Kopf 1, Sektor 18
    mov dx,0100h
    int 13h
    jc .l
    mov dl,0
    jmp 0:7C00h
i15: cmp ah,88h
    je .g
    cmp ah,0E8h
    jne .alt
.f: push bp
    mov bp,sp
    or byte [bp+6],1
    pop bp
    mov ah,86h
    iret
.g: cmp byte [cs:cf],0
    jne .f
    mov ax,[cs:kb]
    iret
.alt: jmp far [cs:alt15]
i10: cmp ah,0Eh
    jne .a
    push dx
    push ax
    mov dx,3FDh
.w: in al,dx
    test al,20h
    jz .w
    pop ax
    mov dx,3F8h
    out dx,al
    pop dx
.a: jmp far [cs:alt10]
alt15: dd 0
alt10: dd 0
kb: dw 0
t: db 'BIOS88',13,10,0
    times 509-($-$$) db 0
cf: db 0
    dw 0AA55h
