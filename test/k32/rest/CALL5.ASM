org 100h
%include "K.INC"
 mov sp,3F00h
 mov ax,[5]
 mov bx,[7]
 mov cx,[9]
 mov dx,0
 R 'PSP:5'
 mov ax,0FFFFh
 mov es,ax
 mov ax,[es:0D0h]
 mov bx,[es:0D2h]
 mov cx,[es:0D4h]
 R 'HMA 1000C0h'
 xor ax,ax
 mov es,ax
 mov ax,[es:0C0h]
 mov bx,[es:0C2h]
 mov cx,[es:0C4h]
 R '0:C0'
 mov cl,19h
 call 5
 mov ah,0
 R 'CALL 5 Fkt 19h'
 mov ax,4C00h
 int 21h
%include "REG.INC"
