org 100h
%include "K.INC"
 mov sp,3F00h
 mov ax,40h
 mov es,ax
 cli
 mov word [es:1Ah],1Eh
 mov word [es:1Ch],20h
 mov word [es:1Eh],1C0Dh
 sti
 mov ah,0Ah
 mov dx,puf
 int 21h
 mov ax,[puf]
 mov bx,[puf+2]
 mov cx,0
 mov dx,0
 R '0A umgeleitet: Laenge in AH, erste Zeichen'
 mov ax,4C00h
 int 21h
puf: db 20
 times 30 db 0
%include "REG.INC"
