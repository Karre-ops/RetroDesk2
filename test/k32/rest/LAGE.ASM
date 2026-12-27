; nennt den ersten freien Block mit 400h Absaetzen. GPL v2 oder spaeter.
org 100h
%include "K.INC"
 mov ah,4Ah
 mov bx,100h
 int 21h
 mov ah,48h
 mov bx,400h
 int 21h
 R 'Block'
 mov ax,4C00h
 int 21h
%include "REG.INC"
