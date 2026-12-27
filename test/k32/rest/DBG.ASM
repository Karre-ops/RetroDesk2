; wie ein Debugger: Kind mit 4B01h laden, anspringen, sein 4Ch muss hinter 4B01h bzw. zu INT 22h (PSP:0Ah) zurueckkommen
org 100h
%include "K.INC"
 mov sp,3F00h
 mov ah,4Ah
 mov bx,400h
 int 21h
 push ds
 xor ax,ax
 mov ds,ax
 mov ax,[12h]
 mov bx,[14h]
 mov cx,[16h]
 mov dx,[10h]
 pop ds
 R 'IVT 12h,14h,16h,10h vorher'
 mov ah,62h
 int 21h
 mov es,bx
 mov ax,[es:2Eh]
 mov bx,[es:30h]
 mov cx,ss
 R 'PSP:2E PSP:30 SS'
 mov [pb+4],cs
 mov [pb+8],cs
 mov [pb+12],cs
 push cs
 pop es
 mov dx,kind
 mov bx,pb
 mov ax,4B01h
 I '4B01'
 jc aus
 mov ah,62h
 int 21h
 mov ds,bx
 mov es,bx
 mov word [0Ah],zurueck
 mov [0Ch],cs
 mov [cs:spr+2],bx
 mov ax,[cs:pb+16]
 mov dx,[cs:pb+14]
 cli
 mov ss,ax
 mov sp,dx
 sti
 jmp far [cs:spr]
zurueck: push cs
 pop ds
 mov ax,ss
 mov bx,sp
 cli
 mov cx,cs
 mov ss,cx
 mov sp,3F00h
 sti
 mov cx,0
 mov dx,cs
 R 'zurueck SS SP - CS'
 push ds
 xor ax,ax
 mov ds,ax
 mov ax,[12h]
 mov bx,[14h]
 mov cx,[16h]
 mov dx,[10h]
 pop ds
 R 'IVT nachher'
 mov ah,4Dh
 I '4D'
aus: mov ax,4C00h
 int 21h
%include "REG.INC"
kind: db 'A:\KIND.COM',0
spr: dw 100h,0
pb: dw 0,80h,0,5Ch,0,6Ch,0,0,0,0,0
