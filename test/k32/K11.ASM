; K11.COM: residentes Programm fuer test/treiber32.sh: berichtigte Lesefehler wie an alten Platten. Trifft ein Lesen (42h, Laufwerk 80h) einen Sektor, dessen
; Nummer durch 7 teilbar ist, sind die Daten bis einschliesslich diesem da, und das BIOS meldet CF=1, AH=11h. GPL v2 oder spaeter.
cpu 386
org 100h
    jmp  start
alt: dd 0
zahl: dw 0
h13: cmp ah, 42h
    jne  weiter
    cmp  dl, 80h
    jne  weiter
    push eax
    push ebx
    push edx
    mov  eax, [si+8]
    xor  edx, edx
    mov  ebx, 7
    div  ebx
    mov  eax, 7
    sub  eax, edx
    cmp  edx, 0
    jne  .n
    xor  eax, eax
.n: inc  ax                        ; so viele Sektoren bis zum fehlerhaften
    cmp  ax, [si+2]
    pop  edx
    pop  ebx
    jbe  fehl
    pop  eax
weiter: jmp far [cs:alt]
fehl: mov [cs:zahl], ax
    pop  eax
    push word [si+2]
    push ax
    mov  ax, [cs:zahl]
    mov  [si+2], ax
    pop  ax
    pushf
    call far [cs:alt]
    pop  word [si+2]
    jc   raus
    mov  ah, 11h
    stc
raus: retf 2
start: mov ax, 3513h
    int  21h
    mov  [alt], bx
    mov  [alt+2], es
    mov  dx, h13
    mov  ax, 2513h
    int  21h
    mov  dx, start
    int  27h
