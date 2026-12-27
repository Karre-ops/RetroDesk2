; Strg+Pause, die ein Programm selbst mit INT 16h abholt, darf das naechste nicht abbrechen. Ohne Parameter: wartet auf die Taste und startet sich
; mit " K"; das Kind schreibt mit 02h (dort sieht DOS nach Strg+C) und endet mit 5. GPL v2 oder spaeter.
org 100h
%include "K.INC"
 cmp byte [82h],'K'
 je kind
 mov sp,stapel
 mov ah,4Ah
 mov bx,40h
 int 21h
 mov si,tw
 call s
.w: xor ax,ax
 int 16h
 or ax,ax
 jnz .w
 mov [pbe+4],cs
 mov [pbe+8],cs
 mov [pbe+12],cs
 mov dx,name
 mov bx,pbe
 mov ax,4B00h
 int 21h
 push cs
 pop ds
 mov ah,4Dh
 int 21h
 R 'Kind nach Strg+Pause'
 mov ax,4C00h
 int 21h
kind: mov ah,2
 mov dl,'x'
 int 21h
 mov ax,4C05h
 int 21h
tw: db 'STRG+PAUSE',13,10,0
name: db 'A:\PAUSE.COM',0
par: db 2,' K',13
pbe: dw 0,par,0,5Ch,0,6Ch,0
%include "REG.INC"
 times 256 db 0
stapel:
