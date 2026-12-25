; TSR13.COM: residentes Programm fuer test/tsr13.sh. Es haengt an INT 8, 13h und 1Ah und ruft dort selbst INT 13h auf Platte 80h, ohne auf InDOS
; zu achten. INT 13h reicht es mit CALL weiter. Vektor 61h zeigt auf den Datenblock, darueber steuert TSRPROBE.EXE. GPL v2 oder spaeter.
cpu 386
org 100h
    jmp  start
align 16
block:
b1a:    db 0                     ; 1 = beim naechsten Lesen der Uhr Sektor 5 schreiben
b8:     db 0                     ; 1 = je Takt versuchen, "neu" nach ziel zu schreiben, bis es gelingt, aber nur mitten in DOS; 3 = ebenso, jederzeit; 2 = je Takt lesen oder Sektor 7 schreiben
vers:   dw 0                     ; Versuche in INT 8, davon mit InDOS, abgewiesen, gelungen
indos_: dw 0
abgew:  dw 0
gelang: dw 0
n13:    dw 0                     ; durchgereichte INT 13h
n1a:    dw 0
        dw 0
ziel:   dd 0
neu:    times 512 db 0
puffer: times 512 db 0
pk:     dw 16, 1, 0, 0
lba:    dd 0, 0
alt8:   dd 0
alt13:  dd 0
alt1a:  dd 0
indos:  dd 0
spalt:  dw 0, 0
drin:   db 0

h13:    inc  word [cs:n13]
        pushf
        call far [cs:alt13]
        retf 2

h1a:    cmp  byte [cs:b1a], 0
        je   .aus
        mov  byte [cs:b1a], 0
        inc  word [cs:n1a]
        call eigen
        pusha
        mov  word [pk + 4], puffer
        mov  dword [lba], 5
        call schreib
        popa
        call zurueck
.aus:   jmp  far [cs:alt1a]

h8:     pushf
        call far [cs:alt8]
        cmp  byte [cs:b8], 0
        je   .aus
        cmp  byte [cs:drin], 0
        jne  .aus
        mov  byte [cs:drin], 1
        call eigen
        pusha
        les  bx, [indos]
        cmp  byte [es:bx], 0
        je   .frei
        inc  word [indos_]
        jmp  .los
.frei:  cmp  byte [b8], 1
        je   .fertig
.los:   inc  word [vers]
        cmp  byte [b8], 2
        je   .dauer
        mov  word [pk + 4], neu
        mov  eax, [ziel]
        mov  [lba], eax
        call schreib
        jc   .schlecht
        mov  byte [b8], 0
        jmp  .gut
.dauer: mov  word [pk + 4], puffer
        test word [vers], 1
        jz   .lies
        mov  dword [lba], 7
        call schreib
        jmp  .da
.lies:  movzx eax, word [vers]
        imul eax, 37
        add  eax, 63
        mov  [lba], eax
        mov  ah, 42h
        call ruf
.da:    jc   .schlecht
.gut:   inc  word [gelang]
        jmp  .fertig
.schlecht: inc word [abgew]
.fertig: popa
        call zurueck
        mov  byte [cs:drin], 0
.aus:   iret

schreib: mov ax, 4300h
ruf:    mov  dl, 80h
        mov  si, pk
        mov  [pk + 6], cs
        int  13h
        ret
eigen:  pop  word [cs:rueck]     ; eigener Stapel, DS = CS
        mov  [cs:sax], ax
        mov  ax, ds
        mov  [cs:sds], ax
        mov  ax, es
        mov  [cs:ses], ax
        mov  [cs:spalt], sp
        mov  [cs:spalt + 2], ss
        mov  ax, cs
        mov  ss, ax
        mov  sp, stapel
        mov  ds, ax
        mov  ax, [sax]
        jmp  [rueck]
zurueck: pop word [cs:rueck]
        mov  ss, [cs:spalt + 2]
        mov  sp, [cs:spalt]
        mov  [cs:sax], ax
        mov  ax, [cs:ses]
        mov  es, ax
        mov  ax, [cs:sds]
        mov  ds, ax
        mov  ax, [cs:sax]
        jmp  [cs:rueck]
rueck:  dw 0
sax:    dw 0
sds:    dw 0
ses:    dw 0
        times 600 db 0
stapel:

start:  mov  ah, 34h
        int  21h
        mov  [indos], bx
        mov  [indos + 2], es
%macro haken 3
        mov  ax, 3500h + %1
        int  21h
        mov  [%2], bx
        mov  [%2 + 2], es
        mov  dx, %3
        mov  ax, 2500h + %1
        int  21h
%endmacro
        haken 13h, alt13, h13
        haken 1Ah, alt1a, h1a
        haken 8, alt8, h8
        mov  dx, block
        mov  ax, 2561h
        int  21h
        mov  dx, start
        int  27h
