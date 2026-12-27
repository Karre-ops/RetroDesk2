; ZMESS.COM - Messprogramm fuer RDMAUS (test/rdmaus.sh, Faelle umstecken, seriellsuche, bios). Meldungen auf COM1 (9600 8N1).
;   ZMESS T   resident vor RDMAUS: Haken in INT 10h (Punkt lesen/setzen: Zahl, offener Interrupt am PIC, IF des Rufers; abfragbar
;             mit AX=5AA5h) und in INT 11h (keine PS/2-Maus, damit RDMAUS an COM sucht)
;   ZMESS B   Modus 12h, Zeiger an, 5 s lang Bewegungen abwarten, dann "BIOS n=<Zahl> isr=<PIC1><PIC2> if0=<Zahl ohne IF>",
;             davor "IF <0|1>": Interrupts nach INT 10h mit STI davor
;   ZMESS U   Maus zuruecksetzen wie beim Umstecken (Befehl FFh, Antwort abholen, AAh 00h kommen ueber IRQ 12), dann 1 s spaeter
;             "UM bereit rad=<n>", 4 s lang Bewegungen zaehlen: "UM x=<Weg> rad=<Raststufen>"
;   ZMESS S   COM2 bis COM4 einstellen: COM2 9600 8E1 in Ruhe, COM3 in Benutzung (Interrupt an, OUT2)
;   ZMESS R   Register von COM2 und COM3 melden: "COM<n> <IER> <LCR> <MCR> <Teiler>"
        org  100h
        jmp  haupt
alt10   dd 0
alt11   dd 0
n       dw 0
nif     dw 0
isr1    db 0
isr2    db 0
neu10:  cmp  ax, 5AA5h
        je   abfrage
        cmp  ah, 0Ch
        jb   w10
        cmp  ah, 0Dh
        ja   w10
        push ax
        inc  word [cs:n]
        mov  al, 0Bh
        out  20h, al
        in   al, 20h
        or   [cs:isr1], al
        mov  al, 0Bh
        out  0A0h, al
        in   al, 0A0h
        or   [cs:isr2], al
        mov  al, 0Ah
        out  20h, al
        out  0A0h, al
        push bp
        mov  bp, sp
        test byte [bp+9], 2     ; bp, ax, ip, cs, flags: IF des Rufers
        pop  bp
        jnz  w9
        inc  word [cs:nif]
w9:     pop  ax
w10:    jmp  far [cs:alt10]
abfrage: xor ax, ax
        xchg ax, [cs:n]
        xor  bx, bx
        xchg bx, [cs:nif]
        xor  cx, cx
        xchg cl, [cs:isr1]
        xchg ch, [cs:isr2]
        iret
neu11:  pushf
        call far [cs:alt11]
        and  al, 0FBh
        iret
resende:

haupt:  mov  ax, 00E3h
        xor  dx, dx
        int  14h
        mov  al, [82h]
        cmp  al, 'T'
        je   resident
        cmp  al, 'B'
        je   bios
        cmp  al, 'U'
        je   um
        cmp  al, 'S'
        jne  h1
        jmp  stell
h1:     jmp  regs

resident: mov ax, 3510h
        int  21h
        mov  [alt10], bx
        mov  [alt10+2], es
        mov  ax, 3511h
        int  21h
        mov  [alt11], bx
        mov  [alt11+2], es
        mov  dx, neu10
        mov  ax, 2510h
        int  21h
        cmp  byte [83h], '1'    ; T1: auch INT 11h
        jne  r1
        mov  dx, neu11
        mov  ax, 2511h
        int  21h
r1:     mov  dx, resende
        int  27h

bios:   mov  ax, 12h
        int  10h
        sti
        mov  ah, 0Fh
        int  10h
        pushf
        pop  ax
        sti
        mov  cl, 9
        shr  ax, cl
        and  ax, 1
        mov  si, t_if
        call mz
        xor  ax, ax
        int  33h
        mov  ax, 1
        int  33h
        mov  ax, 5AA5h
        int  10h
        mov  si, t_ber
        call text
        mov  cx, 91
        call warte
        mov  ax, 5AA5h
        int  10h
        push bx
        push cx
        mov  si, t_n
        call mz0
        pop  ax
        push ax
        xor  ah, ah
        mov  si, t_i1
        call mz0
        pop  ax
        mov  al, ah
        xor  ah, ah
        mov  si, t_i2
        call mz0
        pop  ax
        mov  si, t_nif
        call mz
        mov  ax, 3
        int  10h
        jmp  aus

um:     xor  ax, ax
        int  33h
        call taktw
        cli
        call frei
        mov  al, 0D4h
        out  64h, al
        call frei
        mov  al, 0FFh
        out  60h, al
u1:     in   al, 64h            ; Bestaetigung selbst holen
        test al, 1
        jz   u1
        in   al, 60h
        sti
        mov  cx, 18
        call warte
        mov  ax, 11h
        int  33h
        mov  ax, cx
        mov  si, t_um
        call mz
        mov  ax, 0Bh
        int  33h
        mov  ax, 3
        int  33h
        mov  cx, 73
        call warte
        mov  ax, 0Bh
        int  33h
        push cx
        mov  ax, 3
        int  33h
        mov  al, bh
        cbw
        mov  bx, ax
        pop  ax
        push bx
        mov  si, t_x
        call mz0
        pop  ax
        mov  si, t_r
        call mz
        jmp  aus

stell:  mov  dx, 2F8h
        mov  al, 1Bh            ; 8E1
        mov  cx, 0
        call setz
        mov  dx, 3E8h
        mov  al, 03h
        mov  cx, 0B01h          ; MCR 0Bh, IER 01h
        call setz
        push ds
        mov  ax, 40h
        mov  ds, ax
        mov  word [4], 3E8h
        pop  ds
        jmp  aus
setz:   push dx                 ; DX Basis, AL Rahmen, CL IER, CH MCR; Teiler 12
        push ax
        add  dx, 3
        mov  al, 80h
        out  dx, al
        sub  dx, 3
        mov  al, 12
        out  dx, al
        inc  dx
        xor  al, al
        out  dx, al
        inc  dx
        inc  dx
        pop  ax
        out  dx, al
        inc  dx
        mov  al, ch
        out  dx, al
        sub  dx, 3
        mov  al, cl
        out  dx, al
        pop  dx
        ret

regs:   mov  si, t_c2
        mov  bx, 2F8h
        call reg1
        mov  si, t_c3
        mov  bx, 3E8h
        call reg1
aus:    mov  ax, 4C00h
        int  21h
reg1:   call text
        mov  dx, bx
        inc  dx
        in   al, dx
        call z8
        lea  dx, [bx+3]
        in   al, dx
        push ax
        call z8
        lea  dx, [bx+4]
        in   al, dx
        call z8
        lea  dx, [bx+3]
        mov  al, 80h
        out  dx, al
        mov  dx, bx
        in   al, dx
        mov  cl, al
        lea  dx, [bx+3]
        pop  ax
        out  dx, al
        mov  al, cl
        call z8
        jmp  zeilenende
z8:     xor  ah, ah
        mov  si, t_leer
        jmp  mz0

frei:   in   al, 64h
        test al, 2
        jnz  frei
        ret
taktw:  mov  cx, 2
warte:  push es                 ; CX Takte
        mov  ax, 40h
        mov  es, ax
        mov  dx, [es:6Ch]
wa1:    sti
        mov  ax, [es:6Ch]
        sub  ax, dx
        cmp  ax, cx
        jb   wa1
        pop  es
        ret

mz:     call mz0                ; Text SI, Zahl AX, Zeilenende
zeilenende: mov si, t_nl
        jmp  text
mz0:    push ax
        call text
        pop  ax
        push bx
        push cx
        push dx
        xor  cx, cx
        mov  bx, 10
m1:     xor  dx, dx
        div  bx
        push dx
        inc  cx
        or   ax, ax
        jnz  m1
m2:     pop  ax
        add  al, '0'
        call zei
        loop m2
        pop  dx
        pop  cx
        pop  bx
        ret
text:   lodsb
        or   al, al
        jz   te
        call zei
        jmp  text
te:     ret
zei:    push dx
        push ax
        mov  dx, 3FDh
ze1:    in   al, dx
        test al, 20h
        jz   ze1
        pop  ax
        mov  dx, 3F8h
        out  dx, al
        pop  dx
        ret
t_if    db 'IF ',0
t_ber   db 'BIOS bereit',13,10,0
t_n     db 'BIOS n=',0
t_i1    db ' isr=',0
t_i2    db ',',0
t_nif   db ' if0=',0
t_um    db 'UM bereit rad=',0
t_x     db 'UM x=',0
t_r     db ' rad=',0
t_c2    db 'COM2',0
t_c3    db 'COM3',0
t_leer  db ' ',0
t_nl    db 13,10,0
