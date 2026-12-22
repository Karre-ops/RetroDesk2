; CDHDR.ASM - Kopf von RDCD.COM (CD-ROM-Treiber, docs/CDROM.md), 22.12.2026, GPL v2 oder spaeter.
; Alles in einem Segment (COM). INT-2Fh-Haken: AH = 11h (Netzlaufwerk-Schnittstelle von DOS), 15h (MSCDEX), D6h (eigene).
; haken_ bekommt einen Zeiger auf die gesicherten Register und laeuft auf eigenem Stapel; 0 = nicht fuer uns, weiter an den alten Haken.
.8086
DGROUP group _TEXT, CONST, CONST2, _DATA, _BSS, ENDE
_TEXT segment para public use16 'CODE'
assume cs:DGROUP, ds:DGROUP
extrn main_:near, haken_:near
public _alt2f, _ende, int2f_, _cstart_, _kopf
org 100h
_cstart_:
    mov  sp, offset DGROUP:stapel_ende
    mov  di, offset DGROUP:_edata   ; BSS loeschen (bis zum Stapel)
    mov  cx, offset DGROUP:stapel
    sub  cx, di
    xor  al, al
    cld
    rep  stosb
    call main_
    mov  ah, 4Ch
    int  21h
_alt2f  dd 0
aufss   dw 0
aufsp   dw 0
belegt  db 0

int2f_ proc far
    cmp  ah, 11h
    je   mein
    cmp  ah, 15h
    je   mein
    cmp  ah, 0D6h
    je   mein
fremd:
    jmp  dword ptr cs:_alt2f
mein:
    cmp  cs:belegt, 0
    jne  fremd
    push ax
    push cx
    push dx
    push bx
    push bp
    push si
    push di
    push ds
    push es
    mov  cs:belegt, 1
    mov  cs:aufss, ss
    mov  cs:aufsp, sp
    mov  ax, sp                     ; far-Zeiger auf die Register: DX:AX
    mov  dx, ss
    mov  bx, cs
    cli
    mov  ss, bx
    mov  sp, offset DGROUP:stapel_ende
    sti
    mov  ds, bx
    mov  es, bx
    cld
    call haken_
    cli
    mov  ss, cs:aufss
    mov  sp, cs:aufsp
    sti
    mov  cs:belegt, 0
    or   ax, ax
    pop  es
    pop  ds
    pop  di
    pop  si
    pop  bp
    pop  bx
    pop  dx
    pop  cx
    pop  ax
    jz   fremd
    iret
int2f_ endp
; Geraetekopf fuer Programme, die den Treiber direkt rufen (MSCDEX 1501h und IOCTL 0): laeuft ueber 1510h.
_kopf   db 4 dup (0FFh)
        dw 0C800h, strat, intr
        db 'MSCD001 '
        dw 0
        db 0                        ; Laufwerk (1 = A:), traegt main ein
        db 1
auftr   dd 0
strat proc far
    mov  word ptr cs:auftr, bx
    mov  word ptr cs:auftr+2, es
    ret
strat endp
intr proc far
    push ax
    push bx
    push cx
    push es
    mov  ax, 1510h
    mov  cl, cs:_kopf+20
    xor  ch, ch
    dec  cx
    les  bx, cs:auftr
    pushf
    push cs
    call near ptr int2f_
    pop  es
    pop  cx
    pop  bx
    pop  ax
    ret
intr endp
_TEXT ends
CONST segment word public 'DATA'
CONST ends
CONST2 segment word public 'DATA'
CONST2 ends
_DATA segment word public 'DATA'
_DATA ends
_BSS segment word public 'BSS'
public _edata
_edata label byte
_BSS ends
ENDE segment para public 'BSS'
stapel  dw 384 dup (?)
stapel_ende label word
_ende   label byte
ENDE ends
end _cstart_
