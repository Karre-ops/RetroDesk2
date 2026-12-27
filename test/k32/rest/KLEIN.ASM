org 100h
%include "K.INC"
 mov sp,3F00h
 mov ax,cs
 mov bx,0
 mov cx,0
 mov dx,0
 R 'Ladesegment'
; Tabulator
 mov ax,3
 int 10h
 mov ah,9
 mov dx,tab
 int 21h
 push es
 mov ax,0B800h
 mov es,ax
 mov ax,[es:2]
 mov bx,[es:4]
 mov cx,[es:16]
 pop es
 mov dx,0
 R 'Tab: Zelle 1, 2, 8'
; Geraete
 mov ah,3Ch
 mov cx,0
 mov dx,lpt2
 I '3C LPT2'
 mov bx,ax
 mov ax,4400h
 I '4400'
 mov ah,3Eh
 int 21h
 mov ah,4Eh
 mov cx,0
 mov dx,lptx
 I '4E LPT2.* (12 = keine Datei)'
; Strg+C bei der Ausgabe
 mov ax,2523h
 mov dx,h23
 int 21h
 mov ax,40h
 mov es,ax
 cli
 mov word [es:1Ah],1Eh
 mov word [es:1Ch],20h
 mov word [es:1Eh],2E03h
 sti
 mov cx,100
.a: mov ah,2
 mov dl,'.'
 int 21h
 loop .a
 mov ax,[n]
 R 'INT 23h bei Ausgabe (AX = Zahl)'
 mov ax,40h
 mov es,ax
 cli
 mov word [es:1Ah],1Eh
 mov word [es:1Ch],1Eh
 sti
; Zeit 23:59:59.99
 mov ah,2Dh
 mov cx,173Bh
 mov dx,3B63h
 int 21h
 mov ax,[es:6Ch]
 mov bx,[es:6Eh]
 mov cx,0
 mov dx,0
 R 'Takte nach 23:59:59.99 (Ueberlauf bei 0018 00B0)'
 mov ah,86h
 mov cx,1Eh
 mov dx,0
 int 15h
 mov ax,[es:6Ch]
 mov bx,[es:6Eh]
 R '2 s spaeter'
 mov ah,2Dh
 mov cx,0C00h
 mov dx,0
 int 21h
 mov ax,4C00h
 int 21h
h23: inc word [cs:n]
 iret
n: dw 0
tab: db 'a',9,'b$'
lpt2: db 'LPT2',0
lptx: db 'LPT2.*',0
%include "REG.INC"
