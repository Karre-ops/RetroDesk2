; RDLOG.COM - Protokoll auf der Festplatte, das einen Haenger und den Reset danach uebersteht (docs/PROTOKOLL.md). 8086, GPL v2 oder spaeter.
; INSTALL=C:\RD2\TREIBER\RDLOG.COM in CONFIG.SYS. Schreibt C:\RDLOG.TXT (64 KB, feste Laenge), die vorige Fassung wird C:\RDLOG.ALT.
;
; Weg: Beim Laden legt es die Datei ueber DOS an. Jeder Sektor traegt dabei "RDLOG frei nnn", ein Haken am INT 13h merkt sich, wohin er ging.
; Danach schreibt es diese Sektoren selbst ueber INT 13h, ohne DOS: das geht auch, wenn DOS oder ein Programm steht. Vor jedem Schreiben liest
; es den Sektor und vergleicht: gehoert er nicht mehr zur Datei (geloescht, verschoben), schreibt es nie wieder.
; Was hineinkommt: Zeilen von RD2 (INT 2Fh AX=DB01h, BL = Zeichen), Start und Ende von DOS-Programmen, Fehler von INT 13h, und der Zustand des
; Rechners, wenn laenger kein DOS-Aufruf kam oder der Zeitgeber steht.
; INT 2Fh AX=DB00h: AL = FFh, BX = 4C52h ("RL") geladen.
bits 16
cpu 8086
org 100h
section .text
NSEK    equ 128
FEST    equ 8                           ; so viele Sektoren am Anfang bleiben, wenn die Datei voll ist und von vorn beginnt
RING    equ 1024                        ; Zweierpotenz
anfang: jmp  einbau

alt8    dd 0
alt9    dd 0
alt13   dd 0
alt16   dd 0
alt21   dd 0
alt2f   dd 0
indos   dd 0
drv     db 0
lba     db 0
lern    db 0
aus     db 0                            ; 1 = schreibt nicht mehr
i13     db 0                            ; INT 13h laeuft
drin    db 0                            ; schreiben laeuft
zanf    db 1                            ; Zeilenanfang: Uhrzeit davor
nr      dw 0                            ; Sektor
pos     dw 0
kopf_   dw 0                            ; Ring
ende_   dw 0
irq1    dw 0
ruhe    dw 0                            ; Takte ohne DOS-Aufruf
naechst dw 182
stufe   dw 0
f21     db 0
f16     db 0
steht   dw 0, 0                         ; INT 16h/01h, waehrend der Zeitgeber steht
takt    dw 0
ssalt   dw 0
spalt   dw 0
rcs     dw 0
rip     dw 0
rfl     dw 0
rax_    dw 0
fehl13  dw 0
fkt13   dw 0
prog    times 14 db 0
dap     db 16, 0, 1, 0
dapo    dw 0
daps    dw 0
dapl    dd 0, 0

; ---- Ring ----
zeichen:                                ; AL
        push bx
        push ax
        pushf
        cli
        mov  bx, [cs:ende_]
        mov  [cs:ring + bx], al
        inc  bx
        and  bx, RING - 1
        cmp  bx, [cs:kopf_]
        je   .voll                      ; voll: Zeichen faellt weg
        mov  [cs:ende_], bx
.voll:  popf
        pop  ax
        pop  bx
        ret
text:                                   ; CS:SI, 0 am Ende
        push ax
.n:     mov  al, [cs:si]
        inc  si
        or   al, al
        jz   .e
        call zeichen
        jmp  .n
.e:     pop  ax
        ret
hexb:   push ax
        push cx
        mov  ch, al
        mov  cl, 4
        shr  al, cl
        call .z
        mov  al, ch
        and  al, 15
        call .z
        pop  cx
        pop  ax
        ret
.z:     add  al, '0'
        cmp  al, '9'
        jbe  .g
        add  al, 7
.g:     jmp  zeichen
hexw:   push ax
        mov  al, ah
        call hexb
        pop  ax
        jmp  hexb
zwei:   push ax                         ; AL dezimal, zweistellig
        aam
        add  ax, '00'
        xchg al, ah
        call zeichen
        mov  al, ah
        call zeichen
        pop  ax
        ret
uhr:    push ax
        push bx
        push cx
        push dx
        push ds
        mov  ax, 40h
        mov  ds, ax
        pushf
        cli
        mov  bx, [6Ch]
        mov  ax, [6Eh]
        popf
        call zwei
        mov  al, ':'
        call zeichen
        mov  ax, 10
        mul  bx
        mov  cx, 182
        div  cx                         ; Sekunden in der Stunde
        cmp  ax, 3599
        jbe  .g
        mov  ax, 3599
.g:     mov  cl, 60
        div  cl
        call zwei
        push ax
        mov  al, ':'
        call zeichen
        pop  ax
        mov  al, ah
        call zwei
        mov  al, ' '
        call zeichen
        pop  ds
        pop  dx
        pop  cx
        pop  bx
        pop  ax
        ret
neuz:   push ax
        mov  al, 13
        call zeichen
        mov  al, 10
        call zeichen
        pop  ax
        ret

; ---- Ring auf die Platte ---- alle Register bleiben
leeren: pushf
        cli
        cmp  byte [cs:drin], 0
        jne  .raus
        cmp  byte [cs:i13], 0
        jne  .raus
        cmp  byte [cs:aus], 0
        jne  .raus
        push ax
        mov  ax, [cs:kopf_]
        cmp  ax, [cs:ende_]
        pop  ax
        je   .raus
        mov  byte [cs:drin], 1
        mov  [cs:ssalt], ss
        mov  [cs:spalt], sp
        push cs
        pop  ss
        mov  sp, stapel
        sti
        cld
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        push cs
        pop  ds
        les  bx, [indos]
        inc  byte [es:bx]               ; RD2 wechselt so lange nicht die Aufgabe
        push cs
        pop  es
.nz:    mov  si, [kopf_]
        cmp  si, [ende_]
        je   .fertig
        mov  al, [ring + si]
        inc  si
        and  si, RING - 1
        mov  [kopf_], si
        mov  di, [pos]
        mov  [puf + di], al
        inc  di
        mov  [pos], di
        cmp  di, 512
        jb   .nz
        call sektor
        jc   .tot
        mov  word [pos], 0
        mov  ax, [nr]
        inc  ax
        cmp  ax, NSEK
        jb   .nr
        mov  ax, FEST
.nr:    mov  [nr], ax
        jmp  .nz
.fertig:mov  di, [pos]                  ; Rest des Sektors: Endezeichen und Leerzeichen
        or   di, di
        jz   .gut
        add  di, puf
        mov  si, endtxt
        mov  dx, puf + 510
.et:    cmp  di, dx
        jae  .zl
        lodsb
        or   al, al
        jnz  .st
        dec  si
        mov  al, ' '
.st:    stosb
        jmp  .et
.zl:    cmp  di, puf + 512
        jae  .sch
        mov  al, 10
        cmp  di, puf + 511
        je   .st2
        mov  al, 13
.st2:   stosb
        jmp  .zl
.sch:   call sektor
        jnc  .gut
.tot:   mov  byte [aus], 1
.gut:   les  bx, [indos]
        dec  byte [es:bx]
        pop  es
        pop  ds
        pop  bp
        pop  di
        pop  si
        pop  dx
        pop  cx
        pop  bx
        pop  ax
        cli
        mov  ss, [cs:ssalt]
        mov  sp, [cs:spalt]
        mov  byte [cs:drin], 0
.raus:  popf
        ret

summe:                                  ; SI = Sektorpuffer -> DX
        push cx
        mov  cx, 16
        xor  dx, dx
.s:     lodsw
        add  dx, ax
        rol  dx, 1
        loop .s
        pop  cx
        ret
sektor:                                 ; puf nach Sektor nr; CF = nicht mehr unserer oder Fehler
        mov  bx, prf
        mov  ah, 2
        call platte
        jc   .e
        mov  si, prf
        call summe
        mov  bx, [nr]
        shl  bx, 1
        cmp  dx, [sum + bx]
        jne  .f
        mov  bx, puf
        mov  ah, 3
        call platte
        jc   .e
        mov  si, puf
        call summe
        mov  bx, [nr]
        shl  bx, 1
        mov  [sum + bx], dx
        clc
.e:     ret
.f:     stc
        ret
platte:                                 ; AH = 2 lesen, 3 schreiben; BX = Puffer; drei Versuche
        mov  bp, 3
.v:     push ax
        push bx
        mov  di, [nr]
        shl  di, 1
        shl  di, 1
        mov  dl, [drv]
        cmp  byte [lba], 0
        jne  .l
        mov  cx, [tab + di]
        mov  dh, [tab + di + 2]
        mov  al, 1
        jmp  .r
.l:     mov  [dapo], bx
        mov  [daps], ds
        mov  cx, [tab + di]
        mov  [dapl], cx
        mov  cx, [tab + di + 2]
        mov  [dapl + 2], cx
        mov  word [dap + 2], 1
        add  ah, 40h
        xor  al, al
        mov  si, dap
.r:     push bp
        pushf
        cli
        call far [alt13]
        sti
        cld
        push cs
        pop  ds
        push cs
        pop  es
        pop  bp
        pop  bx
        pop  ax
        jnc  .ok
        dec  bp
        jnz  .v
        stc
.ok:    ret

; ---- Zustand ---- DS = CS, alle Register duerfen kaputtgehen
zustand:
        mov  si, t_cs
        call text
        mov  ax, [rcs]
        call hexw
        mov  al, ':'
        call zeichen
        mov  ax, [rip]
        call hexw
        mov  si, t_fl
        call text
        mov  ax, [rfl]
        call hexw
        mov  si, t_dos
        call text
        les  bx, [indos]
        mov  al, [es:bx]
        call hexb
        mov  si, t_i21
        call text
        mov  al, [f21]
        call hexb
        mov  si, t_i16
        call text
        mov  al, [f16]
        call hexb
        mov  si, t_i13
        call text
        mov  al, [i13]
        call hexb
        mov  al, '/'
        call zeichen
        mov  ax, [fkt13]
        call hexw
        mov  si, t_irq
        call text
        mov  ax, [irq1]
        call hexw
        mov  si, t_pic
        call text
        in   al, 21h
        call hexb
        mov  al, '/'
        call zeichen
        pushf
        cli
        mov  al, 0Bh
        out  20h, al
        jmp  short $+2
        in   al, 20h
        mov  ah, al
        mov  al, 0Ah
        out  20h, al
        jmp  short $+2
        in   al, 20h
        popf
        push ax
        mov  al, ah
        call hexb
        mov  al, '/'
        call zeichen
        pop  ax
        call hexb
        mov  si, t_kbd
        call text
        in   al, 64h
        call hexb
        mov  ax, 40h
        mov  es, ax
        mov  si, t_shi
        call text
        mov  al, [es:17h]
        call hexb
        mov  si, t_prg
        call text
        mov  si, prog
        call text
        call neuz
        ; letzte beschriebene Zeile des Textschirms
        mov  al, [es:49h]
        mov  bx, 0B800h
        cmp  al, 7
        je   .mono
        cmp  al, 2
        jb   .aus
        cmp  al, 3
        ja   .aus
        jmp  .da
.mono:  mov  bx, 0B000h
.da:    mov  di, [es:4Eh]
        add  di, 24 * 160
        mov  es, bx
        mov  dx, 25
.ze:    push di
        mov  cx, 80
        xor  bp, bp                     ; Laenge ohne Leerzeichen am Ende
        xor  bx, bx
.zz:    mov  al, [es:di]
        add  di, 2
        inc  bx
        cmp  al, ' '
        jbe  .lz
        mov  bp, bx
.lz:    loop .zz
        pop  di
        or   bp, bp
        jnz  .gef
        sub  di, 160
        dec  dx
        jnz  .ze
        ret
.gef:   mov  si, t_bild
        call text
.gz:    mov  al, [es:di]
        add  di, 2
        cmp  al, ' '
        jae  .gg
        mov  al, '.'
.gg:    call zeichen
        dec  bp
        jnz  .gz
        call neuz
.aus:   ret

; ---- Haken ----
int8:   pushf
        call far [cs:alt8]
        push ax
        inc  word [cs:ruhe]
        jz   .halt
        mov  ax, [cs:ruhe]
        cmp  ax, [cs:naechst]
        jae  .stand
        test al, 7
        jnz  .e
        cmp  byte [cs:drin], 0
        jne  .e
        push ds                         ; Reste (Fehler von INT 13h) wegschreiben, wenn DOS nichts tut
        push bx
        lds  bx, [cs:indos]
        cmp  word [bx - 1], 0
        pop  bx
        pop  ds
        jne  .e
        call leeren
.e:     pop  ax
        iret
.halt:  dec  word [cs:ruhe]
        pop  ax
        iret
.stand: cmp  byte [cs:drin], 0
        jne  .e
        push bp
        mov  bp, sp
        mov  ax, [bp + 4]
        mov  [cs:rip], ax
        mov  ax, [bp + 6]
        mov  [cs:rcs], ax
        mov  ax, [bp + 8]
        mov  [cs:rfl], ax
        pop  bp
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        push cs
        pop  ds
        push word [indos + 2]
        pop  es
        mov  bx, [indos]
        cmp  word [es:bx - 1], 0        ; DOS arbeitet: erst ab 30 s, eine langsame CD ist noch kein Haenger
        je   .los
        cmp  word [ruhe], 546
        jb   .sp
.los:   mov  bx, [stufe]
        mov  ax, [stufen + bx]
        mov  [naechst], ax
        cmp  word [stufen + bx + 2], 0
        je   .kt
        add  word [stufe], 2
.kt:    call uhr
        mov  si, t_ruhe
        call text
        mov  ax, [ruhe]
        xor  dx, dx
        mov  bx, 182
        mov  cx, 10
        push ax
        mul  cx
        div  bx
        call dez
        pop  ax
        mov  si, t_ohne
        call text
        call zustand
        sti
        call leeren
.sp:    pop  es
        pop  ds
        pop  bp
        pop  di
        pop  si
        pop  dx
        pop  cx
        pop  bx
        jmp  .e
dez:                                    ; AX dezimal
        xor  cx, cx
        mov  bx, 10
.t:     xor  dx, dx
        div  bx
        push dx
        inc  cx
        or   ax, ax
        jnz  .t
.a:     pop  ax
        add  al, '0'
        call zeichen
        loop .a
        ret

int9:   inc  word [cs:irq1]
        jmp  far [cs:alt9]

int13:  cmp  byte [cs:lern], 0
        je   .n
        call merken
.n:     mov  [cs:fkt13], ax
        inc  byte [cs:i13]
        pushf
        call far [cs:alt13]
        dec  byte [cs:i13]              ; laesst CF stehen
        push bp
        mov  bp, sp
        push ax
        pushf
        pop  ax
        and  ax, 0CD5h                  ; Ergebnisbits an den Aufrufer, IF und TF bleiben seine
        and  word [bp + 6], ~0CD5h
        or   [bp + 6], ax
        test al, 1
        pop  ax
        pop  bp
        jz   .e
        cmp  dl, 80h
        jb   .e                         ; Disketten: Wechsel und leeres Laufwerk sind Alltag
        cmp  ah, 1                      ; Platte gibt es nicht: RD2 probiert die Nummern durch
        je   .e
        push ax                         ; nur echte Lese- und Schreibfehler
        mov  al, [cs:fkt13 + 1]
        cmp  al, 2
        je   .f
        cmp  al, 3
        je   .f
        cmp  al, 42h
        je   .f
        cmp  al, 43h
        jne  .g
.f:     pop  ax
        push ax
        push si
        call uhr
        mov  si, t_f13
        call text
        push ax
        mov  ax, [cs:fkt13]
        call hexw
        mov  si, t_lw
        call text
        mov  al, dl
        call hexb
        mov  si, t_sta
        call text
        pop  ax
        mov  al, ah
        call hexb
        call neuz
        pop  si
.g:     pop  ax
.e:     iret
merken:                                 ; beim Anlegen: welcher Sektor traegt welche Nummer?
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        cmp  dl, 80h
        jb   .e
        cmp  ah, 3
        je   .chs
        cmp  ah, 43h
        jne  .e
        mov  al, [si + 2]               ; Anzahl
        les  bx, [si + 4]
        mov  cx, [si + 8]
        mov  bp, [si + 10]
        mov  ah, 1
        jmp  .los
.chs:   mov  dl, dh                     ; CX: Zylinder und Sektor wie vom Aufrufer, BP: Kopf
        xor  dh, dh
        mov  bp, dx
        xor  ah, ah
.los:   push cs                         ; ES:BX Daten, BP:CX Ort, AL Anzahl, AH Art
        pop  ds
        cld
.n:     or   al, al
        jz   .e
        push ax
        push cx
        mov  si, frei
        mov  di, bx
        mov  cx, 11
        repe cmpsb
        pop  cx
        pop  ax
        jne  .w
        push ax
        push bx
        mov  si, 0                      ; drei Ziffern
        push cx
        mov  cx, 3
.d:     mov  al, [es:di]
        inc  di
        sub  al, '0'
        cbw
        push ax
        mov  ax, si
        mov  dl, 10
        mul  dl
        pop  si
        add  si, ax
        loop .d
        pop  cx
        cmp  si, NSEK
        jae  .x
        shl  si, 1
        shl  si, 1
        mov  [tab + si], cx
        mov  [tab + si + 2], bp
        shr  si, 1
        shr  si, 1
        mov  byte [gesehen + si], 1
.x:     pop  bx
        pop  ax
        mov  [lba], ah
        mov  si, sp
        mov  dx, [ss:si + 10]           ; DX des Aufrufers
        mov  [drv], dl
.w:     add  bx, 512
        add  cx, 1
        jnc  .k
        inc  bp                         ; nur LBA: Zylinder und Sektor laufen nicht ueber
.k:     dec  al
        jmp  .n
.e:     pop  es
        pop  ds
        pop  bp
        pop  di
        pop  si
        pop  dx
        pop  cx
        pop  bx
        pop  ax
        ret

int16:  mov  [cs:f16], ah
        test ah, 0EFh
        jz   .w
        push ax
        and  ah, 0EFh
        cmp  ah, 1
        jne  .p
        push ds
        mov  ax, 40h
        mov  ds, ax
        mov  ax, [6Ch]
        pop  ds
        cmp  ax, [cs:takt]
        mov  [cs:takt], ax
        jne  .lauf
        add  word [cs:steht], 1
        adc  word [cs:steht + 2], 0
        cmp  word [cs:steht + 2], 4     ; 262144 Abfragen im selben Takt: auf keinem Rechner Alltag
        jne  .p
        cmp  word [cs:steht], 0
        jne  .p
        pop  ax
        push bp
        mov  bp, sp
        push ax
        mov  ax, [bp + 2]
        mov  [cs:rip], ax
        mov  ax, [bp + 4]
        mov  [cs:rcs], ax
        mov  ax, [bp + 6]
        mov  [cs:rfl], ax
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        push cs
        pop  ds
        call uhr
        mov  si, t_steht
        call text
        call zustand
        call leeren
        pop  es
        pop  ds
        pop  bp
        pop  di
        pop  si
        pop  dx
        pop  cx
        pop  bx
        pop  ax
        pop  bp
        jmp  .w
.lauf:  mov  word [cs:steht], 0
        mov  word [cs:steht + 2], 0
.p:     pop  ax
.w:     jmp  far [cs:alt16]

int21:  mov  [cs:f21], ah
        mov  word [cs:ruhe], 0
        mov  word [cs:naechst], 182
        mov  word [cs:stufe], 0
        cmp  ax, 4B00h
        je   .start
        cmp  ah, 4Ch
        je   .ende
        cmp  ah, 31h
        je   .ende
        or   ah, ah
        je   .ende
.w:     jmp  far [cs:alt21]
.start: push ax
        push bx
        push si
        push di
        call uhr
        mov  si, t_start
        call text
        mov  si, dx
        xor  di, di
        mov  bx, 70
.s1:    mov  al, [si]
        inc  si
        or   al, al
        jz   .s3
        call zeichen
        cmp  al, '\'
        je   .s2
        cmp  al, ':'
        je   .s2
        cmp  di, 12
        jae  .s4
        mov  [cs:prog + di], al
        inc  di
        jmp  .s4
.s2:    xor  di, di
.s4:    dec  bx
        jnz  .s1
.s3:    mov  byte [cs:prog + di], 0
        call neuz
        pop  di
        pop  si
        pop  bx
        pop  ax
        call leeren
        jmp  .w
.ende:  push ax
        push si
        call uhr
        mov  si, t_ende
        call text
        call hexw
        call neuz
        pop  si
        pop  ax
        call leeren
        jmp  .w

int2f:  cmp  ah, 0DBh
        jne  .w
        cmp  al, 1
        je   .z
        or   al, al
        jne  .w
        mov  ax, 0DBFFh
        mov  bx, 4C52h
        iret
.z:     push ax
        cmp  byte [cs:zanf], 0
        je   .m
        mov  byte [cs:zanf], 0
        call uhr
.m:     mov  al, bl
        call zeichen
        cmp  al, 10
        jne  .e
        mov  byte [cs:zanf], 1
        call leeren
.e:     pop  ax
        iret
.w:     jmp  far [cs:alt2f]

t_ruhe  db 'STAND: ', 0
t_ohne  db ' s ohne DOS-Aufruf.', 0
t_steht db 'STAND: Der Zeitgeber steht.', 0
t_cs    db ' CS:IP ', 0
t_fl    db ' Flags ', 0
t_dos   db ' InDOS ', 0
t_i21   db ' INT21 ', 0
t_i16   db ' INT16 ', 0
t_i13   db ' INT13 ', 0
t_irq   db ' IRQ1 ', 0
t_pic   db ' PIC ', 0
t_kbd   db ' KBC ', 0
t_shi   db ' Umsch ', 0
t_prg   db ' Programm ', 0
t_bild  db '         BILD: ', 0
t_f13   db 'FEHLER INT 13h AX ', 0
t_lw    db ' Laufwerk ', 0
t_sta   db ' Status ', 0
t_start db 'DOS: Start ', 0
t_ende  db 'DOS: Ende ', 0
endtxt  db 13, 10, '===== bis hier =====', 0
stufen  dw 546, 1092, 3276, 5460, 10920, 21840, 43680, 65535, 0   ; 30 s, 1, 3, 5, 10, 20, 40 min; danach hoechstens noch einmal
frei    db 'RDLOG frei '
sum     times NSEK dw 0
tab     equ sum + NSEK * 2
puf     equ tab + NSEK * 4
prf     equ puf + 512
ring    equ prf + 512
stapel  equ ring + RING + 512
FERTIG  equ 100h + (sum - anfang) + NSEK * 6 + 1024 + RING + 512

; ---- Einbau ---- Code liegt hinter sum, also in tab bis ring: tab und puf fuellt er erst, wenn er nach oben kopiert ist
gesehen equ 0E000h
OBEN    equ 0C000h
einbau: cld
        mov  ax, 0DB00h
        xor  bx, bx
        int  2Fh
        cmp  bx, 4C52h
        mov  dx, m_da
        je   raus0
        mov  si, section..oben.start
        mov  di, OBEN
        mov  cx, oben_ende - oben_
        rep  movsb
        mov  ax, OBEN
        jmp  ax
raus0:  mov  ah, 9
        int  21h
        mov  ax, 4C00h
        int  21h
m_da    db 'RDLOG l', 84h, 'uft schon: C:\RDLOG.TXT', 13, 10, '$'
section .oben vstart=OBEN follows=.text align=1
oben_:
%define O(x) x
        cmp  sp, 0F000h                 ; braucht beim Laden ein volles Segment
        mov  dx, O(m_sp)
        jae  .platz
        jmp  .weg_n
.platz:
        mov  ah, 34h
        int  21h
        mov  [indos], bx
        mov  [indos + 2], es
        push cs
        pop  es
        mov  di, gesehen
        mov  cx, NSEK
        xor  al, al
        rep  stosb
        mov  ax, 4300h                  ; alte Fassung aufheben; ohne RDLOG.TXT bleibt RDLOG.ALT, wie sie ist
        mov  dx, O(d_txt)
        int  21h
        jc   .neu
        mov  ax, 4301h
        xor  cx, cx
        mov  dx, O(d_alt)
        int  21h
        mov  dx, O(d_alt)
        mov  ah, 41h
        int  21h
        mov  ax, 4301h
        xor  cx, cx
        mov  dx, O(d_txt)
        int  21h
        mov  dx, O(d_txt)
        mov  di, O(d_alt)
        mov  ah, 56h
        int  21h
.neu:
        mov  ax, 3513h
        int  21h
        mov  [alt13], bx
        mov  [alt13 + 2], es
        push cs
        pop  es
        mov  byte [lern], 1
        mov  dx, int13
        mov  ax, 2513h
        int  21h
        mov  ah, 3Ch
        xor  cx, cx
        mov  dx, O(d_txt)
        int  21h
        mov  dx, O(m_an)
        jnc  .auf
        jmp  .weg
.auf:
        mov  bx, ax
        xor  bp, bp
.sek:   mov  di, puf                    ; Sektor bp: "RDLOG frei nnn", Leerzeichen, Zeilenende
        mov  si, frei
        mov  cx, 11
        rep  movsb
        mov  ax, bp
        mov  cl, 100
        div  cl
        add  al, '0'
        stosb
        mov  al, ah
        aam
        add  ax, '00'
        xchg al, ah
        stosw
        mov  cx, 496
        mov  al, ' '
        rep  stosb
        mov  ax, 0A0Dh
        stosw
        mov  si, puf
        call summe
        mov  si, bp
        shl  si, 1
        mov  [sum + si], dx
        mov  ah, 40h
        mov  cx, 512
        mov  dx, puf
        int  21h
        jc   .sf
        cmp  ax, 512
        jne  .sf
        inc  bp
        cmp  bp, NSEK
        jb   .sek
        mov  ah, 3Eh
        int  21h
        mov  ah, 0Dh
        int  21h
        mov  byte [lern], 0
        mov  si, gesehen
        mov  cx, NSEK
.pr:    lodsb
        or   al, al
        mov  dx, O(m_ort)
        jnz  .da
        jmp  .weg
.da:    loop .pr
        ; Haken
        push es
%macro HAK 3
        mov  ax, 3500h + %1
        int  21h
        mov  [%2], bx
        mov  [%2 + 2], es
        mov  dx, %3
        mov  ax, 2500h + %1
        int  21h
%endmacro
        HAK  2Fh, alt2f, int2f
        HAK  16h, alt16, int16
        HAK  09h, alt9, int9
        HAK  08h, alt8, int8
        HAK  21h, alt21, int21
        pop  es
        mov  ah, 2Ah
        int  21h
        push cx
        push dx
        mov  si, O(k_1)
        call text
        pop  dx
        push dx
        mov  al, dl
        call zwei
        mov  al, '.'
        call zeichen
        pop  dx
        mov  al, dh
        call zwei
        mov  al, '.'
        call zeichen
        pop  ax
        call dez
        mov  al, ' '
        call zeichen
        call uhr
        mov  si, O(k_2)
        call text
        mov  ah, 30h
        int  21h
        push ax
        call zwei
        mov  al, '.'
        call zeichen
        pop  ax
        mov  al, ah
        call zwei
        call neuz
        call leeren
        mov  dx, O(m_ok)
        cmp  byte [aus], 0
        je   .gut
        mov  dx, O(m_ort)
.gut:   mov  ah, 9
        int  21h
        mov  es, [2Ch]                  ; Umgebung frei
        mov  ah, 49h
        int  21h
        mov  dx, (FERTIG + 15) / 16
        mov  ax, 3100h
        int  21h
.sf:    mov  ah, 3Eh
        int  21h
        mov  dx, O(m_an)
.weg:   push dx
        push ds
        lds  dx, [alt13]
        mov  ax, 2513h
        int  21h
        pop  ds
        mov  dx, O(d_txt)
        mov  ah, 41h
        int  21h
        pop  dx
.weg_n: mov  ah, 9
        int  21h
        mov  ax, 4C01h
        int  21h
d_txt   db 'C:\RDLOG.TXT', 0
d_alt   db 'C:\RDLOG.ALT', 0
k_1     db '===== RDLOG ', 0
k_2     db ' DOS ', 0
m_sp    db 'RDLOG: zu wenig Speicher.', 13, 10, '$'
m_an    db 'RDLOG: C:\RDLOG.TXT l', 84h, 0E1h, 't sich nicht anlegen (64 KB).', 13, 10, '$'
m_ort   db 'RDLOG: geht auf diesem Laufwerk C: nicht (kein Zugriff ', 81h, 'ber das BIOS).', 13, 10, '$'
m_ok    db 'RDLOG: Protokoll in C:\RDLOG.TXT, voriges in C:\RDLOG.ALT', 13, 10, '$'
oben_ende:
