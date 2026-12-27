org 100h
%include "K.INC"
 mov sp,3F00h
 mov si,t1
 call s
 mov ax,3524h
 int 21h
 mov cx,es
 R 'INT24-Vektor BX,CX'
 mov si,t2
 call s
 mov ax,3D00h
 mov dl,[cs:82h]
 mov dx,dat
 cmp byte [cs:82h],'C'
 jne .b
 mov byte [dat],'C'
.b: I '3D nach Geraetefehler'
.e: mov si,t3
 call s
.h: hlt
 jmp .h
%include "REG.INC"
t1: db 'KRB gestartet',13,10,0
t2: db 'oeffne',13,10,0
t3: db 'KRB lebt noch',13,10,0
dat: db 'B:\X.X',0
