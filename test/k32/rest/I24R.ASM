; INT-24h-Behandler nach MS-Beschreibung: IP CS Flags wegwerfen, Register des Aufrufers holen, IRET ins Programm
org 100h
%include "K.INC"
 mov sp,3F00h
 mov ax,2524h
 mov dx,h24
 int 21h
 mov bx,1111h
 mov cx,2222h
 mov ax,3D00h
 mov dx,dat
 int 21h
 R 'nach INT 24h (erwartet BX 1111 CX 2222)'
 mov ax,4C00h
 int 21h
h24: push cs
 pop ds
 push bp
 mov bp,sp
 mov ax,[bp+18]
 mov bx,[bp+16]
 mov ax,[bp+8]
 mov bx,[bp+10]
 mov cx,[bp+12]
 mov dx,[bp+26]
 R 'Stapel: AX BX CX, CS'
 mov ah,59h
 push es
 push ds
 push di
 push si
 xor bx,bx
 int 21h
 pop si
 pop di
 pop ds
 pop es
 R '59 im Behandler'
 pop bp
 add sp,6
 pop ax
 pop bx
 pop cx
 pop dx
 pop si
 pop di
 pop bp
 pop ds
 pop es
 iret
%include "REG.INC"
dat: db 'B:\X.X',0
