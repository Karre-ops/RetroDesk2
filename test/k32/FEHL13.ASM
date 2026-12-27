; FEHL13.COM: residentes Programm fuer test/fmtdefekt.py: QEMU meldet beim Lesen defekter Diskettensektoren keinen Fehler, deshalb tut
; es dieser Haken an INT 13h fuer Laufwerk B:. nasm -dSPT=9 -dSTUR=0 -dTAB="100,201": Sektoren je Spur, 1 = Spur formatieren meldet
; immer "Diskette gewechselt" (06h), defekte Sektoren (LBA, aufsteigend). GPL v2 oder spaeter.
cpu 8086
org 100h
    jmp  start
alt: dd 0
tab: dw TAB, 0FFFFh
h13: sti
    cmp  dl, 1
    jne  weiter
    cmp  ah, 5
    jne  .lesen
    cmp  byte [cs:stur], 0
    je   weiter
    mov  ax, 0600h
    jmp  short fehler
.lesen: cmp ah, 2
    je   .pruef
    cmp  ah, 4
    jne  weiter
.pruef: push ax
    push bx
    push cx
    push dx
    push si
    mov  si, ax
    and  si, 0FFh              ; Anzahl
    mov  al, ch                ; (Zylinder * 2 + Kopf) * SPT + Sektor - 1; hoechstens 80 Zylinder
    xor  ah, ah
    shl  ax, 1
    add  al, dh
    adc  ah, 0
    mov  bx, SPT
    mul  bx
    and  cx, 3Fh
    add  ax, cx
    dec  ax                    ; erster Sektor
    add  si, ax                ; hinter dem letzten
    mov  bx, tab
.such: cmp word [cs:bx], 0FFFFh
    je   .gut
    cmp  [cs:bx], ax
    jb   .nach
    cmp  [cs:bx], si
    jb   defekt
.nach: inc bx
    inc  bx
    jmp  .such
.gut: pop si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
weiter: jmp far [cs:alt]
defekt: pop si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    mov  ax, 0400h
fehler: stc
    retf 2
stur: db STUR
start: mov ax, 3513h
    int  21h
    mov  [alt], bx
    mov  [alt + 2], es
    mov  dx, h13
    mov  ax, 2513h
    int  21h
    mov  dx, start
    int  27h
