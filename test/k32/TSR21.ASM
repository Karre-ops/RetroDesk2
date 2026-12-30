; TSR21.COM: residentes Programm fuer test/tsr21.sh. Es ruft aus INT 8 INT 21h, ohne auf InDOS zu achten: oeffnen, anhaengen, schliessen, Ordner anlegen,
; suchen. Vektor 61h zeigt auf den Datenblock (TSRFS.EXE schaltet und liest ihn). GPL v2 oder spaeter.
cpu 386
org 100h
    jmp  start
align 16
block:
an_:    dw 0                     ; 1 = arbeiten
rufe:   dw 0                     ; Durchlaeufe
gut:    dw 0                     ; ganz gelungen: je 3 Bytes mehr in C:\TSR.DAT
abgew:  dw 0                     ; beim Oeffnen abgewiesen
andere: dw 0                     ; anderer Fehler beim Oeffnen
mitten: dw 0                     ; offen, aber anhaengen oder schliessen ging nicht
letzt:  dw 0                     ; dessen Fehler
uhrweg: dw 0                     ; Datum oder Version scheiterte: duerfen immer gehen
sucht:  dw 0                     ; Suche gelungen
altx:   dd 0
sp_:    dw 0, 0
drin:   db 0
name1:  db 'C:\TSR.DAT', 0
such:   db 'C:\*.DAT', 0
drei:   db 'xyz'
dta:    times 64 db 0
adta:   dw 0, 0

h8: pushf
    call far [cs:altx]
    cmp  word [cs:an_], 0
    je   .aus
    cmp  byte [cs:drin], 0
    jne  .aus
    mov  byte [cs:drin], 1
    mov  [cs:sp_], sp
    mov  [cs:sp_ + 2], ss
    cli
    push cs
    pop  ss
    mov  sp, stapel
    sti
    pushad
    push ds
    push es
    push cs
    pop  ds
    inc  word [rufe]
    mov  ah, 30h
    int  21h
    cmp  al, 5
    jb   .u
    mov  ah, 2Ah
    int  21h
    cmp  cx, 1980
    jae  .o
.u: inc  word [uhrweg]
.o: mov  ax, 3D02h
    mov  dx, name1
    int  21h
    jnc  .offen
    cmp  ax, 32
    je   .ab
    cmp  ax, 21
    je   .ab
    inc  word [andere]
    mov  [letzt], ax
    jmp  .such
.ab: inc word [abgew]
    jmp  .such
.offen:
    mov  bx, ax
    mov  ax, 4202h
    xor  cx, cx
    xor  dx, dx
    int  21h
    jc   .m
    mov  ah, 40h
    mov  cx, 3
    mov  dx, drei
    int  21h
    jc   .m
    cmp  ax, 3
    jne  .m
    mov  ah, 3Eh
    int  21h
    jc   .m2
    inc  word [gut]
    jmp  .such
.m: mov  [letzt], ax
    mov  ah, 3Eh
    int  21h
.m2: inc word [mitten]
.such:
    mov  ah, 2Fh
    int  21h
    mov  [adta], bx
    mov  [adta + 2], es
    mov  ah, 1Ah
    mov  dx, dta
    int  21h
    mov  ah, 4Eh
    xor  cx, cx
    mov  dx, such
    int  21h
    jc   .s
    inc  word [sucht]
.s: push ds
    lds  dx, [adta]
    mov  ah, 1Ah
    int  21h
    pop  ds
    pop  es
    pop  ds
    popad
    cli
    mov  ss, [cs:sp_ + 2]
    mov  sp, [cs:sp_]
    mov  byte [cs:drin], 0
.aus: iret
align 4
    times 512 db 0
stapel:

start:
    mov  ax, 3508h
    int  21h
    mov  [altx], bx
    mov  [altx + 2], es
    mov  ax, 2561h
    mov  dx, block
    int  21h
    mov  ax, 2508h
    mov  dx, h8
    int  21h
    mov  dx, start
    int  27h
