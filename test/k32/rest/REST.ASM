; REST.COM Fall ... : Kern gegen DOS-Verhalten, prueft selbst. "ok   Text" oder "FEHLER Text" auf COM1. GPL v2 oder spaeter.
cpu 386
org 100h
%include "K.INC"
%macro PR 2                              ; Bedingung, Text
    j%1 %%g
    push si
    mov si,%%f
    jmp %%s
%%f: db 'FEHLER ',%2,13,10,0
%%t: db 'ok   ',%2,13,10,0
%%g: push si
    mov si,%%t
%%s: call sag
    pop si
%endmacro
%macro TASTE 1                           ; Wort in den Tastaturpuffer
    mov cx,%1
    call puffer
%endmacro
    mov sp,3F00h
    mov ah,4Ah
    mov bx,400h
    int 21h
    mov si,81h
nf: lodsb
    cmp al,13
    je fertig
    cmp al,' '
    je nf
    push si
    mov bl,al
    sub bl,'A'
    xor bh,bh
    shl bx,1
    push cs
    pop ds
    push cs
    pop es
    call [tab+bx]
    push cs
    pop ds
    pop si
    jmp nf
fertig: mov ax,4C00h
    int 21h
tab: dw brk, liste, druck, pic, psp, halt, ports, lauf, zusatz, zeile, echt

sag: pushf
    pusha
    push ds
    push cs
    pop ds
    call s
    pop ds
    popa
    popf
    ret
puffer: push ds                          ; CX ans Ende des Tastaturpuffers
    push bx
    push ax
    mov ax,40h
    mov ds,ax
    cli
    mov bx,[1Ch]
    mov [bx],cx
    add bx,2
    cmp bx,3Eh
    jb .g
    mov bx,1Eh
.g: mov [1Ch],bx
    sti
    pop ax
    pop bx
    pop ds
    ret
leer: push ds
    push ax
    mov ax,40h
    mov ds,ax
    cli
    mov ax,[1Ah]
    mov [1Ch],ax
    sti
    pop ax
    pop ds
    ret

; ---- A: BREAK, Strg+Pause, INT 23h mit CF = 1
brk: mov ax,2523h
    mov dx,h23
    int 21h
    mov ax,3301h
    mov dl,0
    int 21h
    call leer
    TASTE 2E03h
    mov word [n23],0
    mov ah,19h
    int 21h
    cmp word [n23],0
    PR e,'BREAK aus: 19h bemerkt Strg+C nicht'
    mov ah,6                             ; hier gehoert Strg+C dem Programm (bei WordStar ist es eine Taste); FreeDOS bricht ab, MS-DOS nicht
    mov dl,'.'
    int 21h
    cmp word [n23],0
    PR e,'06h gibt aus, ohne nach Strg+C zu sehen'
    mov ax,3301h
    mov dl,1
    int 21h
    mov ah,19h
    int 21h
    cmp word [n23],1
    PR e,'BREAK an: jeder Aufruf bemerkt Strg+C'
    mov ax,3300h
    int 21h
    cmp dl,1
    PR e,'3300h meldet BREAK an'
    mov ax,3301h
    mov dl,0
    int 21h
    call leer
    mov word [n23],0
    TASTE 0                              ; so legt es das BIOS bei Strg+Pause ab
    int 1Bh
    mov ah,2
    mov dl,'.'
    int 21h
    cmp word [n23],1
    PR e,'Strg+Pause: INT 23h bei der naechsten Ausgabe'
    TASTE 2D78h
    mov ah,7
    int 21h
    cmp al,'x'
    PR e,'Strg+Pause verschluckt die naechste Taste nicht'
    mov dx,h23a                          ; Behandler springt heraus: danach keine Reste
    mov ax,2523h
    int 21h
    mov cx,12
.l: push cx
    TASTE 2E03h
    mov [spa],sp
    mov ah,8
    int 21h
.z: pop cx
    loop .l
    mov ah,34h
    int 21h
    cmp byte [es:bx],0
    PR e,'zwoelfmal aus INT 23h herausgesprungen, InDOS 0'
    push cs
    pop es
    ret
h23: inc word [cs:n23]
    iret
h23a: mov ax,cs
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov sp,[spa]
    sti
    jmp brk.z
n23: dw 0
spa: dw 0

; ---- B: Liste der Listen, 52h: DPB- und SFT-Kette
liste: mov ah,3Ch
    xor cx,cx
    mov dx,lnam
    int 21h
    mov [lh],ax
    mov ah,52h
    int 21h
    push es
    push bx
    les di,[es:bx]
    xor cx,cx
    mov bp,0FFFFh
.d: cmp di,0FFFFh
    je .de
    inc cx
    cmp cx,40
    ja .de
    cmp byte [es:di],0
    jne .dn
    mov bp,[es:di+2]                     ; Bytes je Sektor von A:
.dn: les di,[es:di+19h]
    jmp .d
.de: cmp cx,1
    jb .df
    cmp cx,27
.df: PR b,'DPB-Kette hat 1 bis 26 Eintraege und ein Ende'
    cmp bp,512
    PR e,'DPB von A: mit 512 Bytes je Sektor'
    pop bx
    pop es
    les di,[es:bx+4]
    xor bp,bp
    xor dx,dx
.s: cmp di,0FFFFh
    je .se
    inc dx
    cmp dx,20
    ja .se
    mov cx,[es:di+4]
    lea bx,[di+6]
.e: cmp word [es:bx],0
    je .en
    push cx
    push di
    push si
    lea di,[bx+20h]
    mov si,lfcb
    mov cx,11
    repe cmpsb
    pop si
    pop di
    pop cx
    jne .en
    mov bp,[es:bx+31h]                   ; PSP des Besitzers
.en: add bx,3Bh
    loop .e
    les di,[es:di]
    jmp .s
.se: mov ax,cs
    cmp bp,ax
    PR e,'offene Datei steht mit Name und Besitzer in der SFT-Kette'
    push cs
    pop es
    mov ah,3Eh
    mov bx,[lh]
    int 21h
    mov ah,41h
    mov dx,lnam
    int 21h
    ret
lnam: db 'A:\RESTX.DAT',0
lfcb: db 'RESTX   DAT'
lh: dw 0

; ---- C: Drucker meldet Fehler mitten im Schreiben, INT 24h wiederholt: nichts doppelt, nichts verloren
druck: mov ax,3517h
    int 21h
    mov [alt17],bx
    mov [alt17+2],es
    push cs
    pop es
    mov ax,2517h
    mov dx,h17
    int 21h
    mov ax,2524h
    mov dx,h24
    int 21h
    mov ah,40h
    mov bx,4
    mov cx,8
    mov dx,dtext
    int 21h
    mov [lh],ax
    push ds
    lds dx,[alt17]
    mov ax,2517h
    int 21h
    pop ds
    cmp word [lh],8
    PR e,'40h auf PRN mit Wiederholung meldet 8 Zeichen'
    cmp word [n24],1
    PR e,'INT 24h einmal gerufen'
    test byte [ah24],80h
    PR nz,'INT 24h nennt ein Geraet (AH Bit 7)'
    mov si,dtext
    mov di,dpuf
    mov cx,8
    repe cmpsb
    jne .f
    cmp word [dn],8
.f: PR e,'jedes Zeichen genau einmal gedruckt'
    ret
h17: cmp ah,0
    jne .x
    cmp word [cs:dn],3
    jne .g
    cmp byte [cs:df],0
    jne .g
    mov byte [cs:df],1
    mov ah,9                             ; Fehler und Zeitueberschreitung
    iret
.g: push bx
    mov bx,[cs:dn]
    mov [cs:dpuf+bx],al
    inc word [cs:dn]
    pop bx
    mov ah,90h
    iret
.x: mov ah,90h
    iret
h24: inc word [cs:n24]
    mov [cs:ah24],ah
    push dx                              ; wie COMMAND.COM: der Behandler schreibt selbst mit DOS
    mov ah,2
    mov dl,'?'
    int 21h
    pop dx
    mov al,1
    iret
alt17: dd 0
n24: dw 0
ah24: db 0
dn: dw 0
df: db 0
dtext: db 'DRUCKEN!'
dpuf: times 16 db 0

; ---- D: Interruptcontroller auf 08h und auf andere Vektoren
pic: mov bx,7008h
    call umst
    mov cx,10
    call warte
    cmp cx,0
    PR e,'PIC auf 08h/70h: Takt laeuft weiter'
    mov si,tast
    call sag
    call holen
    cmp al,'a'
    PR e,'PIC auf 08h/70h: Taste kommt an'
    mov bx,7008h                         ; erste Unterbrechung ist diesmal vielleicht die Platte
    call umst
    mov ax,3D00h
    mov dx,selbst
    int 21h
    jc .f
    mov bx,ax
    mov ah,3Fh
    mov cx,4000
    mov dx,0A000h
    int 21h
    mov ah,3Eh
    int 21h
    mov ax,1
    cmp ax,1
.f: PR e,'PIC auf 08h/70h: Diskette lesen'
    push es
    xor ax,ax
    mov es,ax
    mov eax,[es:68h*4]
    mov [v68],eax
    mov word [es:68h*4],h68
    mov [es:68h*4+2],cs
    pop es
    mov bx,7068h
    call umst
    mov dx,40
.w: hlt
    cmp word [n68],3
    jae .j
    dec dx
    jnz .w
.j: cmp word [n68],3
    PR ae,'PIC auf 68h: der eigene Behandler bekommt den Takt'
    mov bx,7008h
    call umst
    push es
    xor ax,ax
    mov es,ax
    mov eax,[v68]
    mov [es:68h*4],eax
    pop es
    mov cx,5
    call warte
    cmp cx,0
    PR e,'zurueck auf 08h: Takt laeuft weiter'
    ret
umst: cli                                ; BL = Basis 1, BH = Basis 2
    in al,21h
    mov ah,al
    in al,0A1h
    mov dl,al
    mov al,11h
    out 20h,al
    out 0A0h,al
    mov al,bl
    out 21h,al
    mov al,bh
    out 0A1h,al
    mov al,4
    out 21h,al
    mov al,2
    out 0A1h,al
    mov al,1
    out 21h,al
    out 0A1h,al
    mov al,ah
    out 21h,al
    mov al,dl
    out 0A1h,al
    sti
    ret
warte: push es                           ; CX Takte; CX = 0: alle gekommen, sonst blieb einer lange aus
    push 40h
    pop es
.a: mov ebx,100000000
    mov ax,[es:6Ch]
.b: cmp ax,[es:6Ch]
    jne .n
    dec ebx
    jnz .b
    pop es
    ret
.n: loop .a
    pop es
    ret
holen: mov cx,100                        ; Taste, hoechstens rund 5 s
.a: mov ah,1
    int 16h
    jnz .d
    hlt
    loop .a
    xor al,al
    ret
.d: mov ah,0
    int 16h
    ret
h68: inc word [cs:n68]
    push ax
    mov al,20h
    out 20h,al
    pop ax
    iret
v68: dd 0
n68: dw 0
tast: db 'TASTE a',13,10,0
selbst: db 'A:\COMMAND.COM',0

; ---- E: PSP:2Eh haelt den Stapel jedes INT 21h
psp: mov ah,51h
    int 21h
    mov ah,30h
    int 21h
    mov ax,[2Eh]
    mov bx,[30h]
    mov cx,sp
    sub cx,ax
    cmp cx,18h                           ; IP CS Flags und neun Register
    jne .f
    mov ax,ss
    cmp ax,bx
.f: PR e,'PSP:2Eh zeigt 18h Bytes unter SP'
    ret

; ---- F: CLI, HLT: der Rechner steht, Geschriebenes ist auf der Diskette
halt: mov ah,3Ch
    xor cx,cx
    mov dx,hnam
    int 21h
    mov bx,ax
    mov ah,40h
    mov cx,5
    mov dx,dtext
    int 21h
    mov ah,3Eh
    int 21h
    mov si,hvor
    call sag
    cli
    hlt
    PR nc,'nach CLI und HLT darf nichts mehr kommen'
    ret
hnam: db 'A:\HALT.DAT',0
hvor: db 'VOR HLT',13,10,0

; ---- G: Ports 64h/92h ueber INS und OUTS, Vorsaetze vor INT
ports: mov di,dpuf
    mov dx,64h
    insb
    mov si,di
    mov dx,92h
    mov cx,2
    rep insb
    PR nc,'INS auf 64h und 92h'
    mov ax,3000h
    db 26h,0CDh,21h
    cmp al,3
    PR ae,'INT 21h hinter ES:'
    ret

; ---- H: gepacktes Programm und Ueberlagerung hinter dem Speicherende
lauf: mov [pb+4],cs
    mov [pb+8],cs
    mov [pb+12],cs
    mov ax,4B00h
    mov dx,epack
    mov bx,pb
    int 21h
    jc .f
    mov ah,4Dh
    int 21h
    cmp ax,42h
.f: PR e,'Programm mit EXEPACK-Vorspann laeuft trotz A20'
    mov ah,48h                           ; danach ist der untere Speicher wieder frei
    mov bx,0FFFFh
    int 21h
    mov dx,bx
    mov ah,48h
    int 21h
    jc .g
    mov es,ax
    mov cx,ds
    add cx,1000h
    push ax
    mov ah,49h
    int 21h
    push cs
    pop es
    pop ax
    cmp ax,cx
.g: PR b,'Speicher darunter danach wieder frei'
    mov ax,4B00h
    mov dx,kmax
    mov bx,pb
    int 21h
    jc .h
    mov ah,4Dh
    int 21h
    cmp ax,43h
.h: PR e,'EXE mit maxalloc unter minalloc startet'
    mov word [pb],0FFFFh
    mov ax,4B03h
    mov dx,gross
    mov bx,pb
    int 21h
    jnc .i
    cmp ax,8
    jmp .j
.i: or ax,-1
.j: PR e,'Ueberlagerung hinter das Speicherende: Fehler 8'
    mov word [pb],0
    ret
pb: dw 0,80h,0,5Ch,0,6Ch,0,0,0,0,0
epack: db 'A:\EPACK.EXE',0
kmax: db 'A:\KMAX.EXE',0
gross: db 'A:\GROSS.EXE',0
; ---- I: LMSW, CLTS, INVD, Debugregister
zusatz: smsw ax
    lmsw ax
    db 0Fh,06h
    cpu 486
    invd
    wbinvd
    mov eax,12345678h
    mov dr0,eax
    mov ebx,dr0
    cpu 386
    cmp eax,ebx
    PR e,'LMSW, CLTS, INVD, MOV DR0'
    ret
; ---- J: 0Ah: F3 holt die letzte Zeile, F1 ein Zeichen, Rueckschritt loescht
zeile: call leer
    mov cx,1E61h
    call puffer
    mov cx,3062h
    call puffer
    mov cx,2E63h
    call puffer
    mov cx,1C0Dh
    call puffer
    mov dx,zp1
    mov ah,0Ah
    int 21h
    mov cx,3B00h                         ; F1, x, Rueckschritt, F3
    call puffer
    mov cx,2D78h
    call puffer
    mov cx,0E08h
    call puffer
    mov cx,3D00h
    call puffer
    mov cx,1C0Dh
    call puffer
    mov dx,zp1
    mov ah,0Ah
    int 21h
    cmp byte [zp1+1],3
    jne .f
    cmp dword [zp1+2],0D636261h
.f: PR e,'0Ah: F1, Rueckschritt und F3 ergeben die alte Zeile'
    ret
zp1: db 20,0
    times 22 db 0
; ---- K: echte Tasten Strg+Pause waehrend der Ausgabe (der Test drueckt sie)
echt: mov ax,2523h
    mov dx,h23
    int 21h
    mov word [n23],0
    mov si,etext
    call sag
    mov bp,150
.a: mov ah,2
    mov dl,'.'
    int 21h
    hlt
    cmp word [n23],0
    jne .b
    dec bp
    jnz .a
.b: cmp word [n23],1
    PR e,'Strg+Pause auf der Tastatur bricht die Ausgabe ab'
    ret
etext: db 'STRG+PAUSE',13,10,0
%include "REG.INC"
